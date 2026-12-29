// Included by mtl.cpp and test_window.cpp with the Vulkan handles and dispatch in scope.
#pragma once
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <vector>

// ---- window present: the drawable is blitted into an Android swapchain image
static std::mutex g_window_lock;
static std::condition_variable g_window_cv;
static ANativeWindow *g_window;
static uint64_t g_window_id, g_surface_id;

extern "C" void m0_set_window(ANativeWindow *w) {
    std::lock_guard<std::mutex> l(g_window_lock);
    g_window = w;
    ++g_window_id;   // TERM followed by INIT can reuse the same address
    g_window_cv.notify_all();
}

// The game doesn't know it's in the background, and would play on unseen at full speed.
static void window_wait() {
    std::unique_lock<std::mutex> l(g_window_lock);
    g_window_cv.wait(l, [] { return g_window != nullptr; });
}

extern "C" int m0_has_window(void) {
    std::lock_guard<std::mutex> l(g_window_lock);
    return g_window != nullptr;
}

static VkSurfaceKHR g_surf;
static VkSwapchainKHR g_swap;
static VkExtent2D g_swap_ext;
static std::vector<VkImage> g_swap_imgs;
// A submit fence doesn't say when the display has finished waiting. Reuse
// the present semaphore only after acquiring the same image again.
static std::vector<VkSemaphore> g_present;
static VkResult g_swap_error;

static bool swap_failed(VkResult r) {
    if (r != VK_SUCCESS && r != g_swap_error) LOG("window setup or acquire failed: %d\n", r);
    g_swap_error = r;
    return false;
}

// Called with the queue idle, or before the new swapchain has been used.
static void swap_drop() {
    for (auto sem : g_present) if (sem) vkDestroySemaphore(g_dev, sem, nullptr);
    g_present.clear();
    g_swap_imgs.clear();
    if (g_swap) vkDestroySwapchainKHR(g_dev, g_swap, nullptr);
    g_swap = VK_NULL_HANDLE;
}

static bool swap_ensure() {
    uint64_t id;
    ANativeWindow *w;
    {
        std::lock_guard<std::mutex> l(g_window_lock);
        id = g_window_id;
        if (g_swap && id == g_surface_id && g_swap_error == VK_SUCCESS) return true;
        w = g_window;
        if (!w && !g_surf) return false;
        if (w) ANativeWindow_acquire(w);
    }
    // Keep the window alive across the Vulkan calls without blocking Android's callbacks.
    struct Release { ANativeWindow *w; ~Release() { if (w) ANativeWindow_release(w); } } release{w};
    if (g_swap && vkDeviceWaitIdle(g_dev) != VK_SUCCESS) return false;
    swap_drop();
    if (g_surf && (id != g_surface_id || g_swap_error == VK_ERROR_SURFACE_LOST_KHR)) {
        vkDestroySurfaceKHR(g_inst, g_surf, nullptr);
        g_surf = VK_NULL_HANDLE;
    }
    if (!w) return false;
    if (!g_surf) {
        VkAndroidSurfaceCreateInfoKHR si = { VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR }; si.window = w;
        VkSurfaceKHR surface;
        VkResult r = vkCreateAndroidSurfaceKHR(g_inst, &si, nullptr, &surface);
        if (r != VK_SUCCESS) return swap_failed(r);
        g_surf = surface;
        g_surface_id = id;
    }
    VkBool32 supported = VK_FALSE;
    VkResult r = vkGetPhysicalDeviceSurfaceSupportKHR(g_pd, g_qfam, g_surf, &supported);
    if (r != VK_SUCCESS) return swap_failed(r);
    if (!supported) { ONCE("queue family cannot present to the window\n"); return false; }
    VkSurfaceCapabilitiesKHR c;
    r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_pd, g_surf, &c);
    if (r != VK_SUCCESS) return swap_failed(r);
    if (!(c.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
        ONCE("window does not support blitting to the swapchain\n");
        return false;
    }
    VkExtent2D e = c.currentExtent;
    if (e.width == UINT32_MAX) {
        int width = ANativeWindow_getWidth(w), height = ANativeWindow_getHeight(w);
        if (width <= 0 || height <= 0) return false;
        e = { (uint32_t)width, (uint32_t)height };
    }
    if (!e.width || !e.height || !c.maxImageExtent.width || !c.maxImageExtent.height) return false;
    e.width = std::min(c.maxImageExtent.width, std::max(c.minImageExtent.width, e.width));
    e.height = std::min(c.maxImageExtent.height, std::max(c.minImageExtent.height, e.height));
    uint32_t nf = 0;
    r = vkGetPhysicalDeviceSurfaceFormatsKHR(g_pd, g_surf, &nf, nullptr);
    if (r != VK_SUCCESS) return swap_failed(r);
    if (!nf) return false;
    std::vector<VkSurfaceFormatKHR> fm(nf);
    r = vkGetPhysicalDeviceSurfaceFormatsKHR(g_pd, g_surf, &nf, fm.data());
    if (r != VK_SUCCESS) return swap_failed(r);
    if (!nf) return false;
    fm.resize(nf);
    VkSurfaceFormatKHR f = {};
    for (auto x : fm) {
        if (x.format == VK_FORMAT_UNDEFINED) x.format = VK_FORMAT_R8G8B8A8_UNORM;
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(g_pd, x.format, &props);
        if (!(props.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT)) continue;
        if (!f.format) f = x;
        if (x.format == VK_FORMAT_R8G8B8A8_UNORM || x.format == VK_FORMAT_B8G8R8A8_UNORM) { f = x; break; }
    }
    if (!f.format) { ONCE("no window format supports blitting\n"); return false; }
    VkSwapchainCreateInfoKHR ci = { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = g_surf; ci.minImageCount = c.minImageCount < 3 ? 3 : c.minImageCount;
    if (c.maxImageCount && ci.minImageCount > c.maxImageCount) ci.minImageCount = c.maxImageCount;
    ci.imageFormat = f.format; ci.imageColorSpace = f.colorSpace; ci.imageExtent = e; ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | (c.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;   // the compositor rotates if the panel is not landscape
    if (!(c.supportedTransforms & ci.preTransform)) ci.preTransform = c.currentTransform;
    for (auto mode : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
                       VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR })
        if (c.supportedCompositeAlpha & mode) { ci.compositeAlpha = mode; break; }
    if (!ci.compositeAlpha) return false;
    ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    if (getenv("H2_NOVSYNC")) {
        uint32_t n = 0;
        r = vkGetPhysicalDeviceSurfacePresentModesKHR(g_pd, g_surf, &n, nullptr);
        if (r != VK_SUCCESS || !n) return swap_failed(r);
        if (!n) return false;
        std::vector<VkPresentModeKHR> pm(n);
        r = vkGetPhysicalDeviceSurfacePresentModesKHR(g_pd, g_surf, &n, pm.data());
        if (r != VK_SUCCESS) return swap_failed(r);
        for (uint32_t i = 0; i < n; ++i) if (pm[i] == VK_PRESENT_MODE_MAILBOX_KHR) ci.presentMode = pm[i];
    }
    ci.clipped = VK_TRUE;
    VkSwapchainKHR ns;
    r = vkCreateSwapchainKHR(g_dev, &ci, nullptr, &ns);
    if (r != VK_SUCCESS) return swap_failed(r);
    g_swap = ns;
    uint32_t ni = 0;
    r = vkGetSwapchainImagesKHR(g_dev, g_swap, &ni, nullptr);
    if (r == VK_SUCCESS && ni) {
        g_swap_imgs.resize(ni);
        r = vkGetSwapchainImagesKHR(g_dev, g_swap, &ni, g_swap_imgs.data());
    }
    if (r != VK_SUCCESS) { swap_drop(); return swap_failed(r); }
    if (!ni) { swap_drop(); return false; }
    g_swap_imgs.resize(ni);
    g_present.resize(ni);
    VkSemaphoreCreateInfo sc = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (auto &sem : g_present) {
        VkSemaphore ready;
        r = vkCreateSemaphore(g_dev, &sc, nullptr, &ready);
        if (r != VK_SUCCESS) { swap_drop(); return swap_failed(r); }
        sem = ready;
    }
    g_swap_ext = e;
    g_swap_error = VK_SUCCESS;
    LOG("swapchain %ux%u format %d, %u images, transform %#x (current %#x), present mode %d\n", e.width, e.height, f.format, ni,
        ci.preTransform, c.currentTransform, ci.presentMode);
    return true;
}
