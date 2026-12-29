#pragma once
#define VK_USE_PLATFORM_ANDROID_KHR 1
#include <vulkan/vulkan.h>

// Keep the same private loader table as the Windows runner. Exporting a variable
// with a Vulkan command's name can shadow the driver function.
#define HADES_VK(F) \
    F(vkAcquireNextImageKHR) F(vkAllocateCommandBuffers) F(vkAllocateDescriptorSets) F(vkAllocateMemory) \
    F(vkBeginCommandBuffer) F(vkBindBufferMemory) F(vkBindImageMemory) F(vkCmdBeginRenderPass) \
    F(vkCmdBindDescriptorSets) F(vkCmdBindIndexBuffer) F(vkCmdBindPipeline) F(vkCmdBindVertexBuffers) \
    F(vkCmdBlitImage) F(vkCmdClearColorImage) F(vkCmdClearDepthStencilImage) F(vkCmdCopyBuffer) \
    F(vkCmdCopyBufferToImage) F(vkCmdCopyImage) F(vkCmdCopyImageToBuffer) F(vkCmdDispatch) F(vkCmdDraw) \
    F(vkCmdDrawIndexed) F(vkCmdEndRenderPass) F(vkCmdFillBuffer) F(vkCmdPipelineBarrier) \
    F(vkCmdPushConstants) F(vkCmdSetScissor) F(vkCmdSetViewport) F(vkCmdUpdateBuffer) \
    F(vkCreateAndroidSurfaceKHR) F(vkCreateBuffer) F(vkCreateBufferView) F(vkCreateCommandPool) \
    F(vkCreateDescriptorPool) F(vkCreateDescriptorSetLayout) F(vkCreateDescriptorUpdateTemplate) \
    F(vkCreateDevice) F(vkCreateEvent) F(vkCreateFence) F(vkCreateFramebuffer) \
    F(vkCreateGraphicsPipelines) F(vkCreateImage) F(vkCreateImageView) F(vkCreateInstance) \
    F(vkCreatePipelineCache) F(vkCreatePipelineLayout) F(vkCreateQueryPool) F(vkCreateRenderPass) \
    F(vkCreateSampler) F(vkCreateSemaphore) F(vkCreateShaderModule) F(vkCreateSwapchainKHR) \
    F(vkDestroyBuffer) F(vkDestroyBufferView) F(vkDestroyCommandPool) F(vkDestroyDescriptorPool) \
    F(vkDestroyDescriptorSetLayout) F(vkDestroyDescriptorUpdateTemplate) F(vkDestroyDevice) \
    F(vkDestroyEvent) F(vkDestroyFence) F(vkDestroyFramebuffer) F(vkDestroyImage) F(vkDestroyImageView) \
    F(vkDestroyInstance) F(vkDestroyPipeline) F(vkDestroyPipelineCache) F(vkDestroyPipelineLayout) \
    F(vkDestroyQueryPool) F(vkDestroyRenderPass) F(vkDestroySampler) F(vkDestroySemaphore) \
    F(vkDestroyShaderModule) F(vkDestroySurfaceKHR) F(vkDestroySwapchainKHR) F(vkDeviceWaitIdle) \
    F(vkEndCommandBuffer) F(vkEnumerateDeviceExtensionProperties) F(vkEnumerateDeviceLayerProperties) \
    F(vkEnumerateInstanceExtensionProperties) F(vkEnumerateInstanceLayerProperties) \
    F(vkEnumerateInstanceVersion) F(vkEnumeratePhysicalDeviceGroups) F(vkEnumeratePhysicalDevices) \
    F(vkFlushMappedMemoryRanges) F(vkFreeCommandBuffers) F(vkFreeDescriptorSets) F(vkFreeMemory) \
    F(vkGetBufferMemoryRequirements) F(vkGetBufferMemoryRequirements2) F(vkGetDeviceProcAddr) \
    F(vkGetDeviceQueue) F(vkGetDeviceQueue2) F(vkGetFenceStatus) F(vkGetImageMemoryRequirements) \
    F(vkGetImageMemoryRequirements2) F(vkGetInstanceProcAddr) F(vkGetPhysicalDeviceFeatures) \
    F(vkGetPhysicalDeviceFeatures2) F(vkGetPhysicalDeviceFormatProperties) \
    F(vkGetPhysicalDeviceFormatProperties2) F(vkGetPhysicalDeviceImageFormatProperties) \
    F(vkGetPhysicalDeviceImageFormatProperties2) F(vkGetPhysicalDeviceMemoryProperties) \
    F(vkGetPhysicalDeviceMemoryProperties2) F(vkGetPhysicalDeviceProperties) \
    F(vkGetPhysicalDeviceProperties2) F(vkGetPhysicalDeviceQueueFamilyProperties) \
    F(vkGetPhysicalDeviceQueueFamilyProperties2) F(vkGetPhysicalDeviceSparseImageFormatProperties) \
    F(vkGetPhysicalDeviceSparseImageFormatProperties2) F(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    F(vkGetPhysicalDeviceSurfaceFormatsKHR) F(vkGetPhysicalDeviceSurfacePresentModesKHR) \
    F(vkGetPhysicalDeviceSurfaceSupportKHR) F(vkGetPipelineCacheData) F(vkGetSwapchainImagesKHR) \
    F(vkInvalidateMappedMemoryRanges) F(vkMapMemory) F(vkQueuePresentKHR) F(vkQueueSubmit) \
    F(vkQueueWaitIdle) F(vkResetCommandBuffer) F(vkResetCommandPool) F(vkResetDescriptorPool) \
    F(vkResetFences) F(vkUnmapMemory) F(vkUpdateDescriptorSets) F(vkUpdateDescriptorSetWithTemplate) \
    F(vkWaitForFences)

#define DECLARE(n) extern __attribute__((visibility("hidden"))) PFN_##n n;
HADES_VK(DECLARE)
#undef DECLARE

void hades_vk_ensure(void);
void *hades_vk_lookup(const char *name);
int hades_vk_using_custom(void);
int hades_vk_ready(void);
int hades_vk_selected_loaded(void);
int hades_vk_fallback(const char *error);
void hades_vk_write_used(const char *name);
