#ifndef VULKAN_BUFFER_H
#define VULKAN_BUFFER_H

#include <stdint.h>
#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan.h>

struct gbm_bo;

struct vulkan_control {
  VkInstance instance;
  VkPhysicalDevice physical;
  VkSurfaceKHR surface;
  VkDevice device;
  VkQueue queue;
  uint32_t family;
  VkCommandPool pool;
  VkCommandBuffer commands;
  VkFence fence;
  VkRenderPass pass;
  PFN_vkGetMemoryFdPropertiesKHR fd_properties;
};

struct vulkan_buffer {
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view;
  VkFramebuffer framebuffer;
  int released_to_wayland;
};

struct vulkan_swapchain {
  VkSwapchainKHR handle;
  VkFence acquired;
  struct vulkan_buffer *buffers;
  uint32_t count;
};

void vulkan_control_create(struct vulkan_control *gpu, int render_fd,
                           struct wl_display *display, struct wl_surface *surface);
void vulkan_control_destroy(struct vulkan_control *gpu);
void vulkan_buffer_import(struct vulkan_control *gpu, struct vulkan_buffer *buffer,
                          struct gbm_bo *bo);
void vulkan_buffer_destroy(struct vulkan_control *gpu, struct vulkan_buffer *buffer);
void vulkan_buffer_draw(struct vulkan_control *gpu, struct vulkan_buffer *buffer,
                        struct gbm_bo *bo, unsigned frame, int verify_pixels);
void vulkan_swapchain_create(struct vulkan_control *gpu, struct vulkan_swapchain *chain,
                             uint32_t width, uint32_t height);
uint32_t vulkan_swapchain_draw(struct vulkan_control *gpu, struct vulkan_swapchain *chain,
                               uint32_t width, uint32_t height, unsigned frame);
void vulkan_swapchain_present(struct vulkan_control *gpu, struct vulkan_swapchain *chain,
                              uint32_t image);
void vulkan_swapchain_destroy(struct vulkan_control *gpu, struct vulkan_swapchain *chain);

#endif
