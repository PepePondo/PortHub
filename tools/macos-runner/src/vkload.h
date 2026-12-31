// Vulkan, loaded by hand instead of linked, so a game can use a graphics driver the player added in PortHub.
// Android's own libvulkan.so is used unless GameActivity named a driver (PORTHUB_DRIVER_DIR, _LIB, _HOOKS): then
// AdrenoTools opens a second copy of it that loads that driver, in this app only.
#pragma once
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include <adrenotools/driver.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#define VK_FUNCTIONS(F) \
    F(vkAcquireNextImageKHR) F(vkAllocateCommandBuffers) F(vkAllocateMemory) F(vkBeginCommandBuffer) F(vkBindBufferMemory) \
    F(vkBindImageMemory) F(vkCmdBeginRenderPass) F(vkCmdBindIndexBuffer) F(vkCmdBindPipeline) F(vkCmdBindVertexBuffers) \
    F(vkCmdBlitImage) F(vkCmdClearColorImage) F(vkCmdCopyBuffer) F(vkCmdCopyBufferToImage) F(vkCmdCopyImageToBuffer) F(vkCmdDraw) \
    F(vkCmdDrawIndexed) F(vkCmdEndRenderPass) F(vkCmdPipelineBarrier) F(vkCmdSetBlendConstants) F(vkCmdSetDepthBias) \
    F(vkCmdSetScissor) F(vkCmdSetStencilCompareMask) F(vkCmdSetStencilReference) F(vkCmdSetStencilWriteMask) F(vkCmdSetViewport) \
    F(vkCreateAndroidSurfaceKHR) F(vkCreateBuffer) F(vkCreateCommandPool) F(vkCreateDescriptorSetLayout) F(vkCreateDevice) \
    F(vkCreateFence) F(vkCreateFramebuffer) F(vkCreateGraphicsPipelines) F(vkCreateImage) F(vkCreateImageView) F(vkCreateInstance) \
    F(vkCreatePipelineLayout) F(vkCreateRenderPass) F(vkCreateSampler) F(vkCreateSemaphore) F(vkCreateShaderModule) \
    F(vkCreateSwapchainKHR) F(vkDestroyBuffer) F(vkDestroyImage) F(vkDestroySemaphore) F(vkDestroySurfaceKHR) F(vkDestroySwapchainKHR) F(vkDeviceWaitIdle) \
    F(vkEndCommandBuffer) F(vkEnumeratePhysicalDevices) F(vkFreeCommandBuffers) F(vkFreeMemory) F(vkGetBufferMemoryRequirements) \
    F(vkGetDeviceProcAddr) F(vkGetDeviceQueue) F(vkGetImageMemoryRequirements) F(vkGetPhysicalDeviceFeatures) F(vkGetPhysicalDeviceFormatProperties) \
    F(vkGetPhysicalDeviceMemoryProperties) F(vkGetPhysicalDeviceProperties) F(vkGetPhysicalDeviceQueueFamilyProperties) \
    F(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) F(vkGetPhysicalDeviceSurfaceFormatsKHR) F(vkGetPhysicalDeviceSurfacePresentModesKHR) \
    F(vkGetPhysicalDeviceSurfaceSupportKHR) F(vkGetSwapchainImagesKHR) F(vkMapMemory) F(vkQueuePresentKHR) F(vkQueueSubmit) \
    F(vkEnumerateDeviceExtensionProperties) F(vkCreateDescriptorPool) F(vkResetDescriptorPool) F(vkAllocateDescriptorSets) \
    F(vkUpdateDescriptorSets) F(vkCmdBindDescriptorSets) F(vkDestroyDevice) F(vkDestroyInstance) F(vkResetCommandPool) F(vkResetFences) F(vkWaitForFences)

#define F(n) static PFN_##n n;
VK_FUNCTIONS(F)
#undef F

static bool vk_functions(void *lib) {
#define F(n) n = (PFN_##n)dlsym(lib, #n); if (!n) { fprintf(stderr, "m0: mtl: libvulkan has no " #n "\n"); return false; }
    VK_FUNCTIONS(F)
#undef F
    return true;
}

// The driver the player chose, or empty.
static std::string vk_driver_path(void) {
    const char *dir = getenv("PORTHUB_DRIVER_DIR"), *lib = getenv("PORTHUB_DRIVER_LIB");
    return dir && lib ? std::string(dir) + lib : std::string();
}

static bool vk_load_driver(void) {
    void *lib = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, nullptr, getenv("PORTHUB_DRIVER_HOOKS"),
                                           getenv("PORTHUB_DRIVER_DIR"), getenv("PORTHUB_DRIVER_LIB"), nullptr, nullptr);
    return lib && vk_functions(lib);
}

static bool vk_load_system(void) {
    void *lib = dlopen("libvulkan.so", RTLD_NOW);
    return lib && vk_functions(lib);
}

// AdrenoTools goes back to Android's driver without saying so when it can't load the other one.
static bool vk_driver_loaded(const std::string &path) {
    FILE *f = fopen("/proc/self/maps", "r");
    char line[1024]; bool found = false;
    while (f && !found && fgets(line, sizeof line, f)) found = strstr(line, path.c_str()) != nullptr;
    if (f) fclose(f);
    return found;
}
