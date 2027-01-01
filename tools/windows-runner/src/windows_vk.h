// Android's Vulkan loader, or the copy opened with the player's graphics driver.
// All calls, including the shared Android surface code, must use the same copy.
#pragma once
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <vulkan/vulkan_android.h>

int windows_vk_start(void);
void windows_vk_used(const char *gpu);
void windows_vk_lost(void);
void windows_vk_properties2(VkPhysicalDevice gpu, VkPhysicalDeviceProperties2 *properties);

#define WINDOWS_VK(F) \
    F(vkAcquireNextImageKHR) F(vkAllocateCommandBuffers) F(vkAllocateMemory) F(vkBeginCommandBuffer) \
    F(vkBindImageMemory) F(vkCmdBeginRenderPass) F(vkCmdClearAttachments) F(vkCmdCopyImage) \
    F(vkCmdDraw) F(vkCmdDrawIndexed) F(vkCmdPipelineBarrier) \
    F(vkCreateAndroidSurfaceKHR) F(vkCreateBuffer) F(vkCreateBufferView) F(vkCreateCommandPool) \
    F(vkCreateComputePipelines) F(vkCreateDescriptorPool) F(vkCreateDescriptorSetLayout) F(vkCreateDescriptorUpdateTemplate) \
    F(vkCreateDevice) F(vkCreateEvent) F(vkCreateFence) F(vkCreateFramebuffer) F(vkCreateGraphicsPipelines) \
    F(vkCreateImage) F(vkCreateImageView) F(vkCreateInstance) F(vkCreatePipelineCache) \
    F(vkCreatePipelineLayout) F(vkCreateQueryPool) F(vkCreateRenderPass) F(vkCreateSampler) \
    F(vkCreateSemaphore) F(vkCreateShaderModule) F(vkCreateSwapchainKHR) F(vkDestroyBuffer) \
    F(vkDestroyBufferView) F(vkDestroyCommandPool) F(vkDestroyDescriptorPool) \
    F(vkDestroyDescriptorSetLayout) F(vkDestroyDescriptorUpdateTemplate) F(vkDestroyDevice) \
    F(vkDestroyEvent) F(vkDestroyFence) F(vkDestroyFramebuffer) F(vkDestroyImage) F(vkDestroyImageView) \
    F(vkDestroyInstance) F(vkDestroyPipeline) F(vkDestroyPipelineCache) F(vkDestroyPipelineLayout) \
    F(vkDestroyQueryPool) F(vkDestroyRenderPass) F(vkDestroySampler) F(vkDestroySemaphore) \
    F(vkDestroyShaderModule) F(vkDestroySurfaceKHR) F(vkDestroySwapchainKHR) F(vkDeviceWaitIdle) \
    F(vkEndCommandBuffer) F(vkEnumerateInstanceExtensionProperties) F(vkEnumeratePhysicalDevices) \
    F(vkFreeMemory) F(vkGetDeviceProcAddr) F(vkGetDeviceQueue) F(vkGetImageMemoryRequirements) \
    F(vkGetInstanceProcAddr) F(vkGetPhysicalDeviceFeatures) F(vkGetPhysicalDeviceFeatures2) \
    F(vkGetPhysicalDeviceFormatProperties) F(vkGetPhysicalDeviceMemoryProperties) \
    F(vkGetPhysicalDeviceProperties) F(vkGetPhysicalDeviceProperties2) F(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    F(vkGetPhysicalDeviceSurfaceFormatsKHR) F(vkGetPhysicalDeviceSurfacePresentModesKHR) \
    F(vkGetPhysicalDeviceSurfaceSupportKHR) F(vkGetPipelineCacheData) F(vkGetSwapchainImagesKHR) \
    F(vkGetPhysicalDeviceFormatProperties2) F(vkGetPhysicalDeviceImageFormatProperties) \
    F(vkGetPhysicalDeviceImageFormatProperties2) F(vkCmdSetViewport) F(vkCmdSetScissor) F(vkCmdDrawIndirect) \
    F(vkCmdDrawIndexedIndirect) F(vkQueuePresentKHR) F(vkQueueSubmit) F(vkResetFences) F(vkWaitForFences)

// Keep these private: an exported variable named like a Vulkan function can
// shadow the function when the loader opens a driver.
#define DECLARE(n) extern __attribute__((visibility("hidden"))) PFN_##n n;
WINDOWS_VK(DECLARE)
#undef DECLARE

// bridge.c needs constant function addresses in its Box64 import table.
#ifdef WINDOWS_VK_BRIDGE
static inline VkResult surface_support(VkPhysicalDevice gpu, uint32_t queue, VkSurfaceKHR s, VkBool32 *out)
{ return vkGetPhysicalDeviceSurfaceSupportKHR(gpu, queue, s, out); }
static inline VkResult surface_caps(VkPhysicalDevice gpu, VkSurfaceKHR s, VkSurfaceCapabilitiesKHR *out)
{ return vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, s, out); }
static inline VkResult surface_formats(VkPhysicalDevice gpu, VkSurfaceKHR s, uint32_t *count, VkSurfaceFormatKHR *out)
{ return vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, s, count, out); }
static inline VkResult surface_modes(VkPhysicalDevice gpu, VkSurfaceKHR s, uint32_t *count, VkPresentModeKHR *out)
{ return vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, s, count, out); }
#define vkGetPhysicalDeviceSurfaceSupportKHR surface_support
#define vkGetPhysicalDeviceSurfaceCapabilitiesKHR surface_caps
#define vkGetPhysicalDeviceSurfaceFormatsKHR surface_formats
#define vkGetPhysicalDeviceSurfacePresentModesKHR surface_modes
#endif
