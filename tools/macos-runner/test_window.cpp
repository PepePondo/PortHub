// Host test, Vulkan headers only: c++ -std=c++17 test_window.cpp -pthread -o test_window && ./test_window
#include <cassert>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <vulkan/vulkan_core.h>
#include <vulkan/vulkan_android.h>

struct ANativeWindow { int refs; };
static void ANativeWindow_acquire(ANativeWindow *w) { ++w->refs; }
static void ANativeWindow_release(ANativeWindow *w) { --w->refs; }
static int ANativeWindow_getWidth(ANativeWindow *) { return 1280; }
static int ANativeWindow_getHeight(ANativeWindow *) { return 720; }
static VkInstance g_inst;
static VkPhysicalDevice g_pd;
static VkDevice g_dev;
static uint32_t g_qfam;
#define LOG(...) ((void)0)
#define ONCE(...) ((void)0)
#include "src/swapchain.h"

static unsigned surfaces, chains, sems, serial;
enum Fault { OK, EMPTY, INCOMPLETE, ZERO_SIZE, NO_TRANSFER, NO_BLIT, NO_IMAGES, SECOND_SEM };
static Fault fault;

extern "C" {
VkResult vkDeviceWaitIdle(VkDevice) { return VK_SUCCESS; }
VkResult vkCreateAndroidSurfaceKHR(VkInstance, const VkAndroidSurfaceCreateInfoKHR *ci, const VkAllocationCallbacks *, VkSurfaceKHR *out) {
    assert(ci->window->refs == 1 && !surfaces);
    ++surfaces; *out = (VkSurfaceKHR)(uintptr_t)++serial;
    return VK_SUCCESS;
}
void vkDestroySurfaceKHR(VkInstance, VkSurfaceKHR, const VkAllocationCallbacks *) { assert(!chains); --surfaces; }
VkResult vkGetPhysicalDeviceSurfaceSupportKHR(VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32 *ok) {
    *ok = VK_TRUE; return VK_SUCCESS;
}
VkResult vkGetPhysicalDeviceSurfaceCapabilitiesKHR(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR *c) {
    *c = {};
    c->minImageCount = c->maxImageCount = 2;
    c->currentExtent = fault == ZERO_SIZE ? VkExtent2D{} : VkExtent2D{UINT32_MAX, UINT32_MAX};
    c->maxImageExtent = {1024, 1024};
    c->supportedUsageFlags = fault == NO_TRANSFER ? 0 : VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    c->supportedTransforms = c->currentTransform = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    c->supportedCompositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    return VK_SUCCESS;
}
VkResult vkGetPhysicalDeviceSurfaceFormatsKHR(VkPhysicalDevice, VkSurfaceKHR, uint32_t *count, VkSurfaceFormatKHR *out) {
    *count = fault == EMPTY ? 0 : 2;
    if (out) {
        if (fault == INCOMPLETE) return VK_INCOMPLETE;
        out[0] = {VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
        out[1] = {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    }
    return VK_SUCCESS;
}
void vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice, VkFormat f, VkFormatProperties *p) {
    *p = {};
    if (f == VK_FORMAT_B8G8R8A8_UNORM && fault != NO_BLIT) p->optimalTilingFeatures = VK_FORMAT_FEATURE_BLIT_DST_BIT;
}
VkResult vkGetPhysicalDeviceSurfacePresentModesKHR(VkPhysicalDevice, VkSurfaceKHR, uint32_t *count, VkPresentModeKHR *out) {
    *count = 1; if (out) *out = VK_PRESENT_MODE_FIFO_KHR;
    return VK_SUCCESS;
}
VkResult vkCreateSwapchainKHR(VkDevice, const VkSwapchainCreateInfoKHR *ci, const VkAllocationCallbacks *, VkSwapchainKHR *out) {
    assert(!chains && ci->minImageCount == 2 && ci->imageFormat == VK_FORMAT_B8G8R8A8_UNORM);
    assert(ci->imageExtent.width == 1024 && ci->imageExtent.height == 720);
    assert(ci->imageUsage == VK_IMAGE_USAGE_TRANSFER_DST_BIT && ci->presentMode == VK_PRESENT_MODE_FIFO_KHR);
    assert(ci->compositeAlpha == VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR && ci->preTransform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR);
    ++chains; *out = (VkSwapchainKHR)(uintptr_t)++serial;
    return VK_SUCCESS;
}
void vkDestroySwapchainKHR(VkDevice, VkSwapchainKHR, const VkAllocationCallbacks *) { --chains; }
VkResult vkGetSwapchainImagesKHR(VkDevice, VkSwapchainKHR, uint32_t *count, VkImage *out) {
    *count = fault == NO_IMAGES ? 0 : 2;
    if (out) { out[0] = (VkImage)1; out[1] = (VkImage)2; }
    return VK_SUCCESS;
}
VkResult vkCreateSemaphore(VkDevice, const VkSemaphoreCreateInfo *, const VkAllocationCallbacks *, VkSemaphore *out) {
    if (fault == SECOND_SEM && sems == 1) return VK_ERROR_OUT_OF_HOST_MEMORY;
    ++sems; *out = (VkSemaphore)(uintptr_t)++serial;
    return VK_SUCCESS;
}
void vkDestroySemaphore(VkDevice, VkSemaphore, const VkAllocationCallbacks *) { --sems; }
}

int main() {
    ANativeWindow w{};
    assert(!swap_ensure());
    m0_set_window(&w);
    setenv("H2_NOVSYNC", "1", 1);
    for (auto f : {EMPTY, INCOMPLETE, ZERO_SIZE, NO_TRANSFER, NO_BLIT, NO_IMAGES, SECOND_SEM}) {
        fault = f;
        assert(!swap_ensure() && !w.refs && !chains && !sems && !g_swap && g_present.empty());
    }
    fault = OK;
    assert(swap_ensure() && sems == 2 && g_present[0] != g_present[1]);
    auto chain = g_swap;
    auto surface = g_surf;
    assert(swap_ensure() && g_swap == chain);
    swap_failed(VK_ERROR_OUT_OF_DATE_KHR);
    assert(swap_ensure() && g_swap != chain && g_surf == surface);
    swap_failed(VK_ERROR_SURFACE_LOST_KHR);
    assert(swap_ensure() && g_surf != surface);
    surface = g_surf;
    m0_set_window(nullptr);
    m0_set_window(&w);
    assert(swap_ensure() && g_surf != surface);
    m0_set_window(nullptr);
    assert(!swap_ensure() && !w.refs && !surfaces && !chains && !sems);
    // Without a window the game waits, and goes on once it's back.
    assert(!m0_has_window());
    std::atomic<bool> on{false};
    std::thread game([&] { window_wait(); on = true; });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    assert(!on);
    m0_set_window(&w);
    game.join();
    assert(on && m0_has_window());
}
