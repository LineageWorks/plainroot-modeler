#include "vulkan-buffer.h"

#include <gbm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

static const VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
static const VkExternalMemoryHandleTypeFlagBits handle_type =
    VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
static const VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

static void require(int condition, const char *message) {
  if (condition) return;
  fprintf(stderr, "%s\n", message);
  exit(EXIT_FAILURE);
}

static void check(VkResult result, const char *operation) {
  if (result == VK_SUCCESS) return;
  fprintf(stderr, "%s failed (VkResult %d)\n", operation, result);
  exit(EXIT_FAILURE);
}

static VkPhysicalDevice find_device(VkInstance instance, int fd) {
  struct stat node;
  require(fstat(fd, &node) == 0, "could not identify the DRM render node");
  uint32_t count = 0;
  check(vkEnumeratePhysicalDevices(instance, &count, NULL), "enumerate Vulkan devices");
  require(count > 0, "Vulkan reports no devices");
  VkPhysicalDevice *devices = calloc(count, sizeof(*devices));
  require(devices != NULL, "could not allocate Vulkan device list");
  check(vkEnumeratePhysicalDevices(instance, &count, devices), "read Vulkan devices");
  VkPhysicalDevice found = VK_NULL_HANDLE;
  for (uint32_t i = 0; i < count; ++i) {
    VkPhysicalDeviceDrmPropertiesEXT drm = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT,
    };
    VkPhysicalDeviceProperties2 properties = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &drm,
    };
    vkGetPhysicalDeviceProperties2(devices[i], &properties);
    if (drm.hasRender && drm.renderMajor == major(node.st_rdev) &&
        drm.renderMinor == minor(node.st_rdev)) {
      found = devices[i];
      break;
    }
  }
  free(devices);
  require(found != VK_NULL_HANDLE, "Vulkan device does not match the selected DRM node");
  return found;
}

static uint32_t graphics_family(VkPhysicalDevice device, VkSurfaceKHR surface) {
  uint32_t count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, NULL);
  VkQueueFamilyProperties *families = calloc(count, sizeof(*families));
  require(families != NULL, "could not allocate Vulkan queue list");
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families);
  uint32_t index = 0;
  for (; index < count; ++index) {
    if (!(families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
    VkBool32 supported = VK_TRUE;
    if (surface)
      check(vkGetPhysicalDeviceSurfaceSupportKHR(device, index, surface, &supported),
            "check Vulkan Wayland queue support");
    if (supported) break;
  }
  free(families);
  require(index < count, "DRM device has no Vulkan graphics queue");
  return index;
}

void vulkan_control_create(struct vulkan_control *gpu, int render_fd,
                           struct wl_display *display, struct wl_surface *surface) {
  const VkApplicationInfo app = {
      .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "Plainroot Direct Buffer Control",
      .apiVersion = VK_API_VERSION_1_2,
  };
  const char *surface_extensions[] = {
      VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME,
  };
  const VkInstanceCreateInfo instance = {
      .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
      .enabledExtensionCount = surface ? 2u : 0u,
      .ppEnabledExtensionNames = surface ? surface_extensions : NULL,
  };
  check(vkCreateInstance(&instance, NULL, &gpu->instance), "create Vulkan instance");
  if (surface) {
    const VkWaylandSurfaceCreateInfoKHR wayland = {
        .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
        .display = display, .surface = surface,
    };
    check(vkCreateWaylandSurfaceKHR(gpu->instance, &wayland, NULL, &gpu->surface),
          "create Vulkan Wayland surface");
  }
  gpu->physical = find_device(gpu->instance, render_fd);
  gpu->family = graphics_family(gpu->physical, gpu->surface);
  const float priority = 1.0f;
  const VkDeviceQueueCreateInfo queue = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = gpu->family, .queueCount = 1, .pQueuePriorities = &priority,
  };
  const char *extensions[] = {
      VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME,
      VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
      VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME,
      VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME,
  };
  const char *swapchain_extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
  const VkDeviceCreateInfo device = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue,
      .enabledExtensionCount = surface ? 1u : sizeof(extensions) / sizeof(*extensions),
      .ppEnabledExtensionNames = surface ? swapchain_extensions : extensions,
  };
  check(vkCreateDevice(gpu->physical, &device, NULL, &gpu->device), "create Vulkan device");
  vkGetDeviceQueue(gpu->device, gpu->family, 0, &gpu->queue);
  gpu->fd_properties = (PFN_vkGetMemoryFdPropertiesKHR)
      vkGetDeviceProcAddr(gpu->device, "vkGetMemoryFdPropertiesKHR");
  if (!surface)
    require(gpu->fd_properties != NULL, "Vulkan DMA-BUF import entry point unavailable");
  const VkCommandPoolCreateInfo pool = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = gpu->family,
  };
  check(vkCreateCommandPool(gpu->device, &pool, NULL, &gpu->pool), "create command pool");
  const VkCommandBufferAllocateInfo commands = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = gpu->pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = 1,
  };
  check(vkAllocateCommandBuffers(gpu->device, &commands, &gpu->commands),
        "allocate draw commands");
  const VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  check(vkCreateFence(gpu->device, &fence, NULL, &gpu->fence), "create draw fence");
  const VkAttachmentDescription attachment = {
      .format = format, .samples = VK_SAMPLE_COUNT_1_BIT,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
      .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
      .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
  };
  const VkAttachmentReference color = {
      .attachment = 0, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
  };
  const VkSubpassDescription subpass = {
      .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
      .colorAttachmentCount = 1, .pColorAttachments = &color,
  };
  const VkRenderPassCreateInfo pass = {
      .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
      .attachmentCount = 1, .pAttachments = &attachment,
      .subpassCount = 1, .pSubpasses = &subpass,
  };
  check(vkCreateRenderPass(gpu->device, &pass, NULL, &gpu->pass), "create render pass");
}

static void check_format(VkPhysicalDevice device, uint64_t modifier,
                         uint32_t width, uint32_t height) {
  const VkPhysicalDeviceImageDrmFormatModifierInfoEXT drm = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT,
      .drmFormatModifier = modifier, .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
  };
  const VkPhysicalDeviceExternalImageFormatInfo external = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO,
      .pNext = &drm, .handleType = handle_type,
  };
  const VkPhysicalDeviceImageFormatInfo2 query = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2,
      .pNext = &external, .format = format, .type = VK_IMAGE_TYPE_2D,
      .tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT, .usage = usage,
  };
  VkExternalImageFormatProperties capabilities = {
      .sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES,
  };
  VkImageFormatProperties2 properties = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2, .pNext = &capabilities,
  };
  check(vkGetPhysicalDeviceImageFormatProperties2(device, &query, &properties),
        "query DMA-BUF color attachment support");
  require((capabilities.externalMemoryProperties.externalMemoryFeatures &
           VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) != 0,
          "DMA-BUF format cannot be imported");
  require(width <= properties.imageFormatProperties.maxExtent.width &&
          height <= properties.imageFormatProperties.maxExtent.height,
          "DMA-BUF dimensions exceed Vulkan format limits");
}

static void make_framebuffer(struct vulkan_control *gpu, struct vulkan_buffer *buffer,
                             uint32_t width, uint32_t height) {
  const VkImageViewCreateInfo view = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = buffer->image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format,
      .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
  };
  check(vkCreateImageView(gpu->device, &view, NULL, &buffer->view), "create image view");
  const VkFramebufferCreateInfo framebuffer = {
      .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = gpu->pass,
      .attachmentCount = 1, .pAttachments = &buffer->view,
      .width = width, .height = height, .layers = 1,
  };
  check(vkCreateFramebuffer(gpu->device, &framebuffer, NULL, &buffer->framebuffer),
        "create draw framebuffer");
}

void vulkan_buffer_import(struct vulkan_control *gpu, struct vulkan_buffer *buffer,
                          struct gbm_bo *bo) {
  const uint32_t width = gbm_bo_get_width(bo), height = gbm_bo_get_height(bo);
  const uint64_t modifier = gbm_bo_get_modifier(bo);
  check_format(gpu->physical, modifier, width, height);
  const VkSubresourceLayout plane = {
      .offset = gbm_bo_get_offset(bo, 0), .rowPitch = gbm_bo_get_stride_for_plane(bo, 0),
  };
  const VkImageDrmFormatModifierExplicitCreateInfoEXT drm = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT,
      .drmFormatModifier = modifier, .drmFormatModifierPlaneCount = 1,
      .pPlaneLayouts = &plane,
  };
  const VkExternalMemoryImageCreateInfo external = {
      .sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
      .pNext = &drm, .handleTypes = handle_type,
  };
  const VkImageCreateInfo image = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = &external,
      .imageType = VK_IMAGE_TYPE_2D, .format = format, .extent = {width, height, 1},
      .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT, .usage = usage,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
  };
  check(vkCreateImage(gpu->device, &image, NULL, &buffer->image), "create import image");
  const int fd = gbm_bo_get_fd_for_plane(bo, 0);
  require(fd >= 0, "could not export the buffer for Vulkan");
  VkMemoryFdPropertiesKHR fd_properties = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR,
  };
  check(gpu->fd_properties(gpu->device, handle_type, fd, &fd_properties),
        "query DMA-BUF memory types");
  VkMemoryRequirements requirements;
  vkGetImageMemoryRequirements(gpu->device, buffer->image, &requirements);
  const uint32_t bits = requirements.memoryTypeBits & fd_properties.memoryTypeBits;
  require(bits != 0, "no compatible DMA-BUF memory type");
  uint32_t type = 0;
  while (!(bits & (UINT32_C(1) << type))) ++type;
  const VkMemoryDedicatedAllocateInfo dedicated = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, .image = buffer->image,
  };
  const VkImportMemoryFdInfoKHR import = {
      .sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,
      .pNext = &dedicated, .handleType = handle_type, .fd = fd,
  };
  const VkMemoryAllocateInfo allocation = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &import,
      .allocationSize = requirements.size, .memoryTypeIndex = type,
  };
  const VkResult allocated = vkAllocateMemory(gpu->device, &allocation, NULL, &buffer->memory);
  if (allocated != VK_SUCCESS) close(fd);
  check(allocated, "import image backing memory");
  check(vkBindImageMemory(gpu->device, buffer->image, buffer->memory, 0), "bind imported image");

  make_framebuffer(gpu, buffer, width, height);
}

static VkClearValue clear_color(uint32_t xrgb) {
  return (VkClearValue){.color.float32 = {
      ((xrgb >> 16) & 0xff) / 255.0f, ((xrgb >> 8) & 0xff) / 255.0f,
      (xrgb & 0xff) / 255.0f, 1.0f,
  }};
}

static void check_pixels(struct gbm_bo *bo, uint32_t background, uint32_t marker,
                         uint32_t x, uint32_t y) {
  uint32_t stride = 0;
  void *mapping = NULL;
  const unsigned char *pixels = gbm_bo_map(bo, 0, 0, gbm_bo_get_width(bo),
      gbm_bo_get_height(bo), GBM_BO_TRANSFER_READ, &stride, &mapping);
  require(pixels != NULL, "could not map the draw result");
  uint32_t actual_background, actual_marker;
  memcpy(&actual_background, pixels, sizeof(actual_background));
  memcpy(&actual_marker, pixels + (size_t)y * stride + x * 4, sizeof(actual_marker));
  const uint32_t rgb = UINT32_C(0x00ffffff);
  require((actual_background & rgb) == background && (actual_marker & rgb) == marker,
          "the exported buffer did not contain the expected fresh colors");
  gbm_bo_unmap(bo, mapping);
}

static void draw(struct vulkan_control *gpu, struct vulkan_buffer *buffer,
                 uint32_t width, uint32_t height, unsigned frame,
                 struct gbm_bo *verify) {
  require(width >= 32 && height >= 32, "control surface is too small");
  const uint32_t background = frame % 2 ? UINT32_C(0x667995) : UINT32_C(0x33455f);
  const uint32_t marker = UINT32_C(0xc06030) + (13 * frame % 160);
  const uint32_t block = 16;
  const uint32_t x = ((uint64_t)(frame + 1) * 17) % (width - block);
  const uint32_t y = height / 2;
  check(vkResetCommandPool(gpu->device, gpu->pool, 0), "reset draw commands");
  check(vkResetFences(gpu->device, 1, &gpu->fence), "reset draw fence");
  const VkCommandBufferBeginInfo commands = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
  };
  check(vkBeginCommandBuffer(gpu->commands, &commands), "begin draw commands");
  const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  const VkImageMemoryBarrier acquire = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
      .oldLayout = buffer->released_to_wayland ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
      .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .srcQueueFamilyIndex = buffer->released_to_wayland ? VK_QUEUE_FAMILY_FOREIGN_EXT : VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = buffer->released_to_wayland ? gpu->family : VK_QUEUE_FAMILY_IGNORED,
      .image = buffer->image, .subresourceRange = range,
  };
  vkCmdPipelineBarrier(gpu->commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, NULL, 0, NULL, 1, &acquire);
  const VkClearValue color = clear_color(background);
  const VkRenderPassBeginInfo pass = {
      .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
      .renderPass = gpu->pass, .framebuffer = buffer->framebuffer,
      .renderArea.extent = {width, height}, .clearValueCount = 1, .pClearValues = &color,
  };
  vkCmdBeginRenderPass(gpu->commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
  const VkClearAttachment mark = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                                  .clearValue = clear_color(marker)};
  const VkClearRect rect = {.rect = {{(int32_t)x, (int32_t)y}, {block, block}},
                            .layerCount = 1};
  vkCmdClearAttachments(gpu->commands, 1, &mark, 1, &rect);
  vkCmdEndRenderPass(gpu->commands);
  const VkImageMemoryBarrier release = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
      .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .newLayout = gpu->surface ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_GENERAL,
      .srcQueueFamilyIndex = gpu->surface ? VK_QUEUE_FAMILY_IGNORED : gpu->family,
      .dstQueueFamilyIndex = gpu->surface ? VK_QUEUE_FAMILY_IGNORED : VK_QUEUE_FAMILY_FOREIGN_EXT,
      .image = buffer->image, .subresourceRange = range,
  };
  vkCmdPipelineBarrier(gpu->commands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
      VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &release);
  check(vkEndCommandBuffer(gpu->commands), "end draw commands");
  const VkSubmitInfo submit = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
      .commandBufferCount = 1, .pCommandBuffers = &gpu->commands,
  };
  check(vkQueueSubmit(gpu->queue, 1, &submit, gpu->fence), "submit buffer draw");
  check(vkWaitForFences(gpu->device, 1, &gpu->fence, VK_TRUE, UINT64_C(1000000000)),
        "wait for draw before surface commit");
  buffer->released_to_wayland = !gpu->surface;
  if (verify) check_pixels(verify, background, marker, x, y);
}

void vulkan_buffer_draw(struct vulkan_control *gpu, struct vulkan_buffer *buffer,
                        struct gbm_bo *bo, unsigned frame, int verify_pixels) {
  draw(gpu, buffer, gbm_bo_get_width(bo), gbm_bo_get_height(bo),
       frame, verify_pixels ? bo : NULL);
}

void vulkan_buffer_destroy(struct vulkan_control *gpu, struct vulkan_buffer *buffer) {
  vkDestroyFramebuffer(gpu->device, buffer->framebuffer, NULL);
  vkDestroyImageView(gpu->device, buffer->view, NULL);
  vkDestroyImage(gpu->device, buffer->image, NULL);
  vkFreeMemory(gpu->device, buffer->memory, NULL);
}

void vulkan_control_destroy(struct vulkan_control *gpu) {
  vkDestroyRenderPass(gpu->device, gpu->pass, NULL);
  vkDestroyFence(gpu->device, gpu->fence, NULL);
  vkDestroyCommandPool(gpu->device, gpu->pool, NULL);
  vkDestroyDevice(gpu->device, NULL);
  if (gpu->surface) vkDestroySurfaceKHR(gpu->instance, gpu->surface, NULL);
  vkDestroyInstance(gpu->instance, NULL);
}

static VkColorSpaceKHR surface_colorspace(struct vulkan_control *gpu) {
  uint32_t count = 0;
  check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu->physical, gpu->surface, &count, NULL),
        "query swapchain surface format count");
  VkSurfaceFormatKHR *formats = calloc(count, sizeof(*formats));
  require(count && formats, "no swapchain surface formats");
  check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu->physical, gpu->surface, &count, formats),
        "read swapchain surface formats");
  uint32_t i = 0;
  while (i < count && formats[i].format != format && formats[i].format != VK_FORMAT_UNDEFINED)
    ++i;
  require(i < count, "swapchain does not support the control's DMA-BUF image format");
  const VkColorSpaceKHR result = formats[i].colorSpace;
  free(formats);
  return result;
}

void vulkan_swapchain_create(struct vulkan_control *gpu, struct vulkan_swapchain *chain,
                             uint32_t width, uint32_t height) {
  VkSurfaceCapabilitiesKHR limits;
  check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu->physical, gpu->surface, &limits),
        "query swapchain capabilities");
  require((limits.supportedUsageFlags & usage) != 0,
          "swapchain cannot use color attachments");
  require(width >= limits.minImageExtent.width && width <= limits.maxImageExtent.width &&
          height >= limits.minImageExtent.height && height <= limits.maxImageExtent.height,
          "configured size is outside swapchain limits");
  require(limits.currentExtent.width == UINT32_MAX ||
          (limits.currentExtent.width == width && limits.currentExtent.height == height),
          "swapchain needs a different configured size");
  uint32_t buffers = limits.minImageCount > 3 ? limits.minImageCount : 3;
  if (limits.maxImageCount && buffers > limits.maxImageCount)
    buffers = limits.maxImageCount;
  const VkCompositeAlphaFlagBitsKHR alpha =
      (limits.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) ?
      VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
  require((limits.supportedCompositeAlpha & alpha) != 0,
          "swapchain cannot use opaque or inherited alpha");
  const VkSwapchainCreateInfoKHR info = {
      .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
      .surface = gpu->surface, .minImageCount = buffers, .imageFormat = format,
      .imageColorSpace = surface_colorspace(gpu), .imageExtent = {width, height},
      .imageArrayLayers = 1, .imageUsage = usage, .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .preTransform = limits.currentTransform, .compositeAlpha = alpha,
      .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE,
  };
  check(vkCreateSwapchainKHR(gpu->device, &info, NULL, &chain->handle), "create FIFO swapchain");
  check(vkGetSwapchainImagesKHR(gpu->device, chain->handle, &chain->count, NULL),
        "query FIFO swapchain image count");
  VkImage *images = calloc(chain->count, sizeof(*images));
  chain->buffers = calloc(chain->count, sizeof(*chain->buffers));
  require(chain->count && images && chain->buffers, "could not allocate swapchain image list");
  check(vkGetSwapchainImagesKHR(gpu->device, chain->handle, &chain->count, images),
        "read FIFO swapchain images");
  for (uint32_t i = 0; i < chain->count; ++i) {
    chain->buffers[i].image = images[i];
    make_framebuffer(gpu, &chain->buffers[i], width, height);
  }
  free(images);
  const VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  check(vkCreateFence(gpu->device, &fence, NULL, &chain->acquired), "create swapchain acquire fence");
  fprintf(stderr, "FIFO swapchain images=%u\n", chain->count);
}

uint32_t vulkan_swapchain_draw(struct vulkan_control *gpu, struct vulkan_swapchain *chain,
                               uint32_t width, uint32_t height, unsigned frame) {
  uint32_t image;
  const uint64_t timeout = UINT64_C(1000000000);
  check(vkResetFences(gpu->device, 1, &chain->acquired), "reset swapchain acquire fence");
  const VkResult result = vkAcquireNextImageKHR(gpu->device, chain->handle, timeout,
                                                VK_NULL_HANDLE, chain->acquired, &image);
  if (result != VK_SUBOPTIMAL_KHR) check(result, "acquire FIFO swapchain image");
  check(vkWaitForFences(gpu->device, 1, &chain->acquired, VK_TRUE, timeout),
        "wait for FIFO swapchain acquire");
  draw(gpu, &chain->buffers[image], width, height, frame, NULL);
  return image;
}

void vulkan_swapchain_present(struct vulkan_control *gpu, struct vulkan_swapchain *chain,
                              uint32_t image) {
  const VkPresentInfoKHR present = {
      .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .swapchainCount = 1,
      .pSwapchains = &chain->handle, .pImageIndices = &image,
  };
  const VkResult result = vkQueuePresentKHR(gpu->queue, &present);
  if (result != VK_SUBOPTIMAL_KHR) check(result, "present FIFO swapchain image");
}

void vulkan_swapchain_destroy(struct vulkan_control *gpu, struct vulkan_swapchain *chain) {
  check(vkDeviceWaitIdle(gpu->device), "wait for FIFO swapchain draws");
  for (uint32_t i = 0; i < chain->count; ++i) {
    vkDestroyFramebuffer(gpu->device, chain->buffers[i].framebuffer, NULL);
    vkDestroyImageView(gpu->device, chain->buffers[i].view, NULL);
  }
  free(chain->buffers);
  vkDestroyFence(gpu->device, chain->acquired, NULL);
  vkDestroySwapchainKHR(gpu->device, chain->handle, NULL);
}
