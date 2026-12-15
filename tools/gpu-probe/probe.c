// Prints what the graphics drivers say about themselves, as "key=value" lines. PortHub runs it as a process of its own
// with a time limit (device/GpuProbe.kt), because a broken driver can crash or hang whoever loads it.
// A line that's missing means "not known", never "not supported", except vulkan=none.
#define VK_NO_PROTOTYPES
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>

static void line(const char *key, const char *value) {
    if (!value) return;
    printf("%s=", key);
    for (; *value; value++) putchar(*value < ' ' ? ' ' : *value);
    putchar('\n');
    fflush(stdout);
}

static void vulkan(void) {
    void *lib = dlopen("libvulkan.so", RTLD_NOW);
    if (!lib) { line("vulkan", "none"); return; }
    PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
    if (!get) return;
#define LOAD(i, n) PFN_##n n = (PFN_##n)get(i, #n)
    LOAD(NULL, vkCreateInstance);
    LOAD(NULL, vkEnumerateInstanceVersion);
    if (!vkCreateInstance) return;
    uint32_t loader = VK_API_VERSION_1_0;
    if (vkEnumerateInstanceVersion) vkEnumerateInstanceVersion(&loader);
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = loader};
    VkInstanceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance instance;
    VkResult r = vkCreateInstance(&info, NULL, &instance);
    if (r == VK_ERROR_INCOMPATIBLE_DRIVER) { line("vulkan", "none"); return; }
    if (r != VK_SUCCESS) return;
    LOAD(instance, vkEnumeratePhysicalDevices);
    LOAD(instance, vkGetPhysicalDeviceProperties);
    LOAD(instance, vkGetPhysicalDeviceProperties2);
    LOAD(instance, vkEnumerateDeviceExtensionProperties);
    uint32_t count = 1;
    VkPhysicalDevice device;
    r = vkEnumeratePhysicalDevices(instance, &count, &device);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) return;
    if (count == 0) { line("vulkan", "none"); return; }

    uint32_t n = 0;
    int driver_properties = 0;
    vkEnumerateDeviceExtensionProperties(device, NULL, &n, NULL);
    VkExtensionProperties *ext = calloc(n + 1, sizeof *ext);
    if (ext) vkEnumerateDeviceExtensionProperties(device, NULL, &n, ext);

    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(device, &p);
    char text[64];
    snprintf(text, sizeof text, "%u.%u.%u", VK_API_VERSION_MAJOR(p.apiVersion), VK_API_VERSION_MINOR(p.apiVersion),
             VK_API_VERSION_PATCH(p.apiVersion));
    line("vulkan", text);
    line("vulkan.gpu", p.deviceName);
    snprintf(text, sizeof text, "0x%x", p.vendorID); line("vulkan.vendor", text);
    snprintf(text, sizeof text, "0x%x", p.driverVersion); line("vulkan.driver", text);
    snprintf(text, sizeof text, "%d", p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU); line("vulkan.software", text);
    for (uint32_t i = 0; ext && i < n; i++)
        if (!strcmp(ext[i].extensionName, VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME)) driver_properties = 1;
    if ((driver_properties || p.apiVersion >= VK_API_VERSION_1_2) && p.apiVersion >= VK_API_VERSION_1_1 && vkGetPhysicalDeviceProperties2) {
        VkPhysicalDeviceDriverProperties d = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceProperties2 p2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &d};
        vkGetPhysicalDeviceProperties2(device, &p2);
        line("vulkan.driverName", d.driverName);
        line("vulkan.driverInfo", d.driverInfo);
    }
    for (uint32_t i = 0; ext && i < n; i++) line("vulkan.extension", ext[i].extensionName);
}

static void gles(void) {
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(dpy, NULL, NULL)) return;
    const EGLint want[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE};
    const EGLint size[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(dpy, want, &cfg, 1, &n) || n == 0) return;
    EGLContext ctx = EGL_NO_CONTEXT;
    for (EGLint v = 3; v >= 2 && ctx == EGL_NO_CONTEXT; v--) {
        const EGLint attr[] = {EGL_CONTEXT_CLIENT_VERSION, v, EGL_NONE};
        ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, attr);
    }
    EGLSurface surface = eglCreatePbufferSurface(dpy, cfg, size);
    if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surface, surface, ctx)) return;
    line("gles", (const char *)glGetString(GL_VERSION));
    line("gles.gpu", (const char *)glGetString(GL_RENDERER));
    line("gles.vendor", (const char *)glGetString(GL_VENDOR));
}

int main(int argc, char **argv) {
    // One at a time, so a driver that crashes in one doesn't hide what the other would have said.
    if (argc > 1 && !strcmp(argv[1], "gles")) gles(); else vulkan();
    line("done", "1");
    _exit(0);  // skip the drivers' own exit handlers, which can crash
}
