#define VK_USE_PLATFORM_WAYLAND_KHR
#include "direct_presentation_diagnostic.hpp"
#include "linux-dmabuf-v1-client.h"

#include <array>
#include <cerrno>
#include <cstdio>
#include <dlfcn.h>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <gbm.h>
#include <memory>
#include <mutex>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <unordered_map>

namespace {

struct NativeSurface {
  wl_display* display;
  wl_surface* surface;
};

std::mutex surfaces_mutex;
std::unordered_map<VkSurfaceKHR, NativeSurface> surfaces;

struct Slot {
  wl_buffer* buffer = nullptr;
  gbm_bo* allocation = nullptr;
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  bool busy = false;
};

struct Target {
  Target(VkDevice d, NativeSurface n, VkExtent2D size, uint64_t image_modifier)
      : device(d), native(n), extent(size), modifier(image_modifier) {}
  Target(const Target&) = delete;
  Target& operator=(const Target&) = delete;
  ~Target() {
    for (auto& slot : slots) {
      if (slot.buffer) wl_buffer_destroy(slot.buffer);
      if (slot.image) vkDestroyImage(device, slot.image, nullptr);
      if (slot.memory) vkFreeMemory(device, slot.memory, nullptr);
      if (slot.allocation) gbm_bo_destroy(slot.allocation);
    }
    if (surface) wl_proxy_wrapper_destroy(surface);
    if (dmabuf) zwp_linux_dmabuf_v1_destroy(dmabuf);
    if (registry) wl_registry_destroy(registry);
    if (queue) wl_event_queue_destroy(queue);
    if (gbm) gbm_device_destroy(gbm);
    if (render_fd >= 0) close(render_fd);
  }

  VkDevice device;
  NativeSurface native;
  VkExtent2D extent;
  wl_event_queue* queue = nullptr;
  wl_registry* registry = nullptr;
  wl_surface* surface = nullptr;
  zwp_linux_dmabuf_v1* dmabuf = nullptr;
  uint64_t modifier;
  bool advertised = false;
  int render_fd = -1;
  gbm_device* gbm = nullptr;
  std::array<Slot, direct_diagnostic_image_count> slots{};
  uint32_t cursor = 0;
};

bool vk_ok(VkResult result, const char* operation) {
  if (result == VK_SUCCESS) return true;
  std::fprintf(stderr, "direct diagnostic: %s failed (VkResult %d)\n",
               operation, static_cast<int>(result));
  return false;
}

void global_add(void* data, wl_registry* registry, uint32_t name,
                const char* interface, uint32_t version) {
  auto& target = *static_cast<Target*>(data);
  if (target.dmabuf || version < 3 ||
      std::strcmp(interface, zwp_linux_dmabuf_v1_interface.name) != 0)
    return;
  target.dmabuf = static_cast<zwp_linux_dmabuf_v1*>(
      wl_registry_bind(registry, name, &zwp_linux_dmabuf_v1_interface, 3));
  static const zwp_linux_dmabuf_v1_listener formats{
      .format = [](void*, zwp_linux_dmabuf_v1*, uint32_t) {},
      .modifier = [](void* data, zwp_linux_dmabuf_v1*, uint32_t format,
                     uint32_t high, uint32_t low) {
        auto& target = *static_cast<Target*>(data);
        const auto modifier = (static_cast<uint64_t>(high) << 32) | low;
        if (format == GBM_FORMAT_XRGB8888 && modifier == target.modifier)
          target.advertised = true;
      },
  };
  if (target.dmabuf) zwp_linux_dmabuf_v1_add_listener(target.dmabuf, &formats, data);
}

bool connect_wayland(Target& target) {
  target.queue = wl_display_create_queue_with_name(target.native.display, "direct-buffer-diagnostic");
  if (!target.queue) return false;
  auto* display_wrapper = static_cast<wl_display*>(
      wl_proxy_create_wrapper(target.native.display));
  if (!display_wrapper) return false;
  wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(display_wrapper), target.queue);
  target.registry = wl_display_get_registry(display_wrapper);
  wl_proxy_wrapper_destroy(display_wrapper);
  if (!target.registry) return false;
  static const wl_registry_listener events{
      .global = global_add, .global_remove = [](void*, wl_registry*, uint32_t) {},
  };
  if (wl_registry_add_listener(target.registry, &events, &target) != 0 ||
      wl_display_roundtrip_queue(target.native.display, target.queue) < 0 ||
      !target.dmabuf ||
      wl_display_roundtrip_queue(target.native.display, target.queue) < 0 ||
      !target.advertised)
    return false;
  target.surface = static_cast<wl_surface*>(wl_proxy_create_wrapper(target.native.surface));
  if (!target.surface) return false;
  wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(target.surface), target.queue);
  return wl_surface_get_version(target.surface) >= WL_SURFACE_DAMAGE_BUFFER_SINCE_VERSION;
}

bool open_render_node(Target& target, VkPhysicalDevice physical) {
  VkPhysicalDeviceDrmPropertiesEXT drm{};
  drm.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT;
  VkPhysicalDeviceProperties2 properties{};
  properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
  properties.pNext = &drm;
  vkGetPhysicalDeviceProperties2(physical, &properties);
  if (!drm.hasRender) return false;
  char path[80]{};
  if (std::snprintf(path, sizeof(path), "/dev/dri/renderD%lld",
                    static_cast<long long>(drm.renderMinor)) <= 0)
    return false;
  target.render_fd = open(path, O_RDWR | O_CLOEXEC);
  struct stat node{};
  if (target.render_fd < 0 || fstat(target.render_fd, &node) != 0 ||
      !S_ISCHR(node.st_mode) || major(node.st_rdev) != drm.renderMajor ||
      minor(node.st_rdev) != drm.renderMinor)
    return false;
  target.gbm = gbm_create_device(target.render_fd);
  return target.gbm != nullptr;
}

constexpr auto handle_type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
constexpr VkImageUsageFlags image_usage =
    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

bool check_format(VkPhysicalDevice physical, VkFormat format, VkExtent2D extent,
                  uint64_t modifier) {
  VkPhysicalDeviceImageDrmFormatModifierInfoEXT drm{};
  drm.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT;
  drm.drmFormatModifier = modifier;
  drm.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  VkPhysicalDeviceExternalImageFormatInfo external{};
  external.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
  external.pNext = &drm;
  external.handleType = handle_type;
  VkPhysicalDeviceImageFormatInfo2 query{};
  query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
  query.pNext = &external;
  query.format = format;
  query.type = VK_IMAGE_TYPE_2D;
  query.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
  query.usage = image_usage;
  VkExternalImageFormatProperties capabilities{};
  capabilities.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
  VkImageFormatProperties2 properties{};
  properties.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
  properties.pNext = &capabilities;
  return vk_ok(vkGetPhysicalDeviceImageFormatProperties2(physical, &query, &properties),
               "query DMA-BUF color attachment support") &&
         (capabilities.externalMemoryProperties.externalMemoryFeatures &
          VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) &&
         extent.width <= properties.imageFormatProperties.maxExtent.width &&
         extent.height <= properties.imageFormatProperties.maxExtent.height;
}

bool import_image(Target& target, Slot& slot, VkFormat format, int buffer_fd) {
  const VkSubresourceLayout plane{
      gbm_bo_get_offset(slot.allocation, 0), 0,
      gbm_bo_get_stride_for_plane(slot.allocation, 0), 0, 0,
  };
  VkImageDrmFormatModifierExplicitCreateInfoEXT modifier{};
  modifier.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT;
  modifier.drmFormatModifier = target.modifier;
  modifier.drmFormatModifierPlaneCount = 1;
  modifier.pPlaneLayouts = &plane;
  VkExternalMemoryImageCreateInfo external{};
  external.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
  external.pNext = &modifier;
  external.handleTypes = handle_type;
  VkImageCreateInfo image{};
  image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  image.pNext = &external;
  image.imageType = VK_IMAGE_TYPE_2D;
  image.format = format;
  image.extent = {target.extent.width, target.extent.height, 1};
  image.mipLevels = image.arrayLayers = 1;
  image.samples = VK_SAMPLE_COUNT_1_BIT;
  image.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
  image.usage = image_usage;
  image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (!vk_ok(vkCreateImage(target.device, &image, nullptr, &slot.image),
             "create imported attachment"))
    return false;
  auto properties = reinterpret_cast<PFN_vkGetMemoryFdPropertiesKHR>(
      vkGetDeviceProcAddr(target.device, "vkGetMemoryFdPropertiesKHR"));
  VkMemoryFdPropertiesKHR fd_properties{};
  fd_properties.sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR;
  if (!properties || !vk_ok(properties(target.device, handle_type, buffer_fd, &fd_properties),
                            "query imported memory properties"))
    return false;
  VkMemoryRequirements requirements{};
  vkGetImageMemoryRequirements(target.device, slot.image, &requirements);
  const uint32_t memory_types = requirements.memoryTypeBits & fd_properties.memoryTypeBits;
  if (!memory_types) return false;
  const int import_fd = fcntl(buffer_fd, F_DUPFD_CLOEXEC, 0);
  if (import_fd < 0) return false;
  uint32_t memory_index = 0;
  while ((memory_types & (uint32_t{1} << memory_index)) == 0) ++memory_index;
  VkMemoryDedicatedAllocateInfo dedicated{};
  dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
  dedicated.image = slot.image;
  VkImportMemoryFdInfoKHR import{};
  import.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR;
  import.pNext = &dedicated;
  import.handleType = handle_type;
  import.fd = import_fd;
  VkMemoryAllocateInfo memory{};
  memory.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
  memory.pNext = &import;
  memory.allocationSize = requirements.size;
  memory.memoryTypeIndex = memory_index;
  if (!vk_ok(vkAllocateMemory(target.device, &memory, nullptr, &slot.memory),
             "import DMA-BUF memory")) {
    close(import_fd);
    return false;
  }
  return vk_ok(vkBindImageMemory(target.device, slot.image, slot.memory, 0),
               "bind imported attachment memory");
}

bool create_buffer(Target& target, Slot& slot, VkFormat format) {
  slot.allocation = target.modifier == DRM_FORMAT_MOD_LINEAR
      ? gbm_bo_create(target.gbm, target.extent.width, target.extent.height,
                      GBM_FORMAT_XRGB8888, GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR)
      : gbm_bo_create_with_modifiers2(target.gbm, target.extent.width, target.extent.height,
                                      GBM_FORMAT_XRGB8888, &target.modifier, 1,
                                      GBM_BO_USE_RENDERING);
  if (!slot.allocation || gbm_bo_get_plane_count(slot.allocation) != 1 ||
      gbm_bo_get_modifier(slot.allocation) != target.modifier)
    return false;
  const int fd = gbm_bo_get_fd_for_plane(slot.allocation, 0);
  if (fd < 0) return false;
  if (!import_image(target, slot, format, fd)) {
    close(fd);
    return false;
  }
  auto* params = zwp_linux_dmabuf_v1_create_params(target.dmabuf);
  if (!params) {
    close(fd);
    return false;
  }
  static const zwp_linux_buffer_params_v1_listener result{
      .created = [](void* data, zwp_linux_buffer_params_v1*, wl_buffer* buffer) {
        static_cast<Slot*>(data)->buffer = buffer;
      },
      .failed = [](void*, zwp_linux_buffer_params_v1*) {},
  };
  zwp_linux_buffer_params_v1_add_listener(params, &result, &slot);
  zwp_linux_buffer_params_v1_add(params, fd, 0, gbm_bo_get_offset(slot.allocation, 0),
                                  gbm_bo_get_stride_for_plane(slot.allocation, 0),
                                  static_cast<uint32_t>(target.modifier >> 32),
                                  static_cast<uint32_t>(target.modifier));
  close(fd);
  zwp_linux_buffer_params_v1_create(params, target.extent.width, target.extent.height,
                                    GBM_FORMAT_XRGB8888, 0);
  const int response = wl_display_roundtrip_queue(target.native.display, target.queue);
  zwp_linux_buffer_params_v1_destroy(params);
  static const wl_buffer_listener listener{
      .release = [](void* data, wl_buffer*) { static_cast<Slot*>(data)->busy = false; },
  };
  return response >= 0 && slot.buffer &&
         wl_buffer_add_listener(slot.buffer, &listener, &slot) == 0;
}

void* create_target(VkPhysicalDevice physical, VkDevice device, VkSurfaceKHR surface,
                    VkFormat format, VkExtent2D extent) {
  if (format != VK_FORMAT_B8G8R8A8_UNORM && format != VK_FORMAT_B8G8R8A8_SRGB) {
    std::fprintf(stderr, "direct diagnostic: unsupported attachment format %d\n", format);
    return nullptr;
  }
  NativeSurface native{};
  {
    std::lock_guard lock(surfaces_mutex);
    const auto match = surfaces.find(surface);
    if (match == surfaces.end()) {
      std::fputs("direct diagnostic: no captured Wayland surface\n", stderr);
      return nullptr;
    }
    native = match->second;
  }
  uint64_t modifier = DRM_FORMAT_MOD_LINEAR;
  if (const char* name = std::getenv("PLAINROOT_DIAGNOSTIC_DIRECT_MODIFIER")) {
    if (std::strcmp(name, "intel-y") == 0)
      modifier = I915_FORMAT_MOD_Y_TILED;
    else if (std::strcmp(name, "intel-x") == 0)
      modifier = I915_FORMAT_MOD_X_TILED;
    else if (std::strcmp(name, "linear") != 0)
      return nullptr;
  }
  auto target = std::make_unique<Target>(device, native, extent, modifier);
  if (!connect_wayland(*target) || !open_render_node(*target, physical) ||
      !check_format(physical, format, extent, modifier)) {
    std::fputs("direct diagnostic: Wayland, render node, or requested image modifier unavailable\n", stderr);
    return nullptr;
  }
  for (auto& slot : target->slots) {
    if (!create_buffer(*target, slot, format)) {
      std::fputs("direct diagnostic: could not create a GPU-backed Wayland buffer\n", stderr);
      return nullptr;
    }
  }
  std::fprintf(stderr, "direct diagnostic: %zu buffers, dimensions=%ux%u format=%d modifier=0x%llx\n",
               target->slots.size(), extent.width, extent.height, format,
               static_cast<unsigned long long>(modifier));
  return target.release();
}

VkResult acquire(void* object, uint32_t* index) {
  auto& target = *static_cast<Target*>(object);
  if (wl_display_dispatch_queue_pending(target.native.display, target.queue) < 0)
    return VK_ERROR_SURFACE_LOST_KHR;
  for (uint32_t offset = 0; offset < target.slots.size(); ++offset) {
    const auto candidate = (target.cursor + offset) % target.slots.size();
    if (target.slots[candidate].busy) continue;
    *index = candidate;
    target.cursor = (candidate + 1) % target.slots.size();
    return VK_SUCCESS;
  }
  return VK_TIMEOUT;
}

VkResult present(void* object, uint32_t index) {
  auto& target = *static_cast<Target*>(object);
  auto& slot = target.slots[index];
  if (slot.busy) return VK_ERROR_SURFACE_LOST_KHR;
  slot.busy = true;
  wl_surface_attach(target.surface, slot.buffer, 0, 0);
  wl_surface_damage_buffer(target.surface, 0, 0, target.extent.width, target.extent.height);
  wl_surface_commit(target.surface);
  if (wl_display_flush(target.native.display) < 0 && errno != EAGAIN)
    return VK_ERROR_SURFACE_LOST_KHR;
  return VK_SUCCESS;
}
}  // namespace

extern "C" const DirectPresentationDiagnostic* plainroot_direct_presentation_diagnostic() {
  static const DirectPresentationDiagnostic api{
      .create = create_target,
      .destroy = [](void* p) { delete static_cast<Target*>(p); },
      .images = [](void* p, VkImage* output) {
        for (const auto& slot : static_cast<Target*>(p)->slots) *output++ = slot.image;
      },
      .acquire = acquire,
      .present = present,
  };
  return &api;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateWaylandSurfaceKHR(
    VkInstance instance, const VkWaylandSurfaceCreateInfoKHR* params,
    const VkAllocationCallbacks* allocators, VkSurfaceKHR* surface) {
  static const auto function = reinterpret_cast<PFN_vkCreateWaylandSurfaceKHR>(
      dlsym(RTLD_NEXT, "vkCreateWaylandSurfaceKHR"));
  if (!function) return VK_ERROR_EXTENSION_NOT_PRESENT;
  const auto result = function(instance, params, allocators, surface);
  if (result == VK_SUCCESS && use_direct_presentation_diagnostic()) {
    std::lock_guard lock(surfaces_mutex);
    surfaces[*surface] = {params->display, params->surface};
  }
  return result;
}

extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroySurfaceKHR(
    VkInstance instance, VkSurfaceKHR surface, const VkAllocationCallbacks* allocators) {
  static const auto function = reinterpret_cast<PFN_vkDestroySurfaceKHR>(
      dlsym(RTLD_NEXT, "vkDestroySurfaceKHR"));
  if (!function) return;
  if (use_direct_presentation_diagnostic()) {
    std::lock_guard lock(surfaces_mutex);
    surfaces.erase(surface);
  }
  function(instance, surface, allocators);
}
