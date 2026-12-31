// Prints what the graphics drivers say about themselves, as "key=value" lines. PortHub runs it as a process of its own
// with a time limit (device/GpuProbe.kt), because a broken driver can crash or hang whoever loads it.
// A line that's missing means "not known", never "not supported", except vulkan=none.
//   libgpuprobe.so vulkan | gles            the device's own driver
//   libgpuprobe.so driver <dir> <lib> <hooks>  another Vulkan driver (device/DriverRegistry.kt): loads <dir>/<lib> the way
//                                           a game would, and has it fill a buffer on the GPU
#define VK_NO_PROTOTYPES
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#ifdef __aarch64__
#include <adrenotools/driver.h>
#endif

static void line(const char *key, const char *value) {
    if (!value) return;
    printf("%s=", key);
    for (; *value; value++) putchar(*value < ' ' ? ' ' : *value);
    putchar('\n');
    fflush(stdout);
}

#define LOAD(i, n) PFN_##n n = (PFN_##n)get(i, #n)

// Has the GPU fill a buffer, and reads it back. A driver for another GPU may well load and still fail here.
static int works(VkInstance instance, VkPhysicalDevice gpu, PFN_vkGetInstanceProcAddr get) {
    LOAD(instance, vkGetPhysicalDeviceQueueFamilyProperties);
    LOAD(instance, vkGetPhysicalDeviceMemoryProperties);
    LOAD(instance, vkCreateDevice);
    LOAD(instance, vkGetDeviceProcAddr);
    VkQueueFamilyProperties fam[16];
    uint32_t n = 16, q = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, fam);
    while (q < n && !(fam[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) q++;
    if (q == n) return 0;
    float one = 1;
    VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = q, .queueCount = 1, .pQueuePriorities = &one};
    VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
    VkDevice dev;
    if (vkCreateDevice(gpu, &di, NULL, &dev) != VK_SUCCESS) return 0;
#define DEV(n) PFN_##n n = (PFN_##n)vkGetDeviceProcAddr(dev, #n); if (!n) return 0
    DEV(vkGetDeviceQueue); DEV(vkCreateBuffer); DEV(vkGetBufferMemoryRequirements); DEV(vkAllocateMemory); DEV(vkBindBufferMemory);
    DEV(vkMapMemory); DEV(vkCreateCommandPool); DEV(vkAllocateCommandBuffers); DEV(vkBeginCommandBuffer); DEV(vkCmdFillBuffer);
    DEV(vkCmdPipelineBarrier); DEV(vkEndCommandBuffer); DEV(vkCreateFence); DEV(vkQueueSubmit); DEV(vkWaitForFences);
    VkQueue queue;
    vkGetDeviceQueue(dev, q, 0, &queue);
    const VkDeviceSize size = 65536;
    VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer buf;
    if (vkCreateBuffer(dev, &bi, NULL, &buf) != VK_SUCCESS) return 0;
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(dev, buf, &req);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(gpu, &mp);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t t = 0;
    while (t < mp.memoryTypeCount && !((req.memoryTypeBits >> t & 1) && (mp.memoryTypes[t].propertyFlags & want) == want)) t++;
    if (t == mp.memoryTypeCount) return 0;
    VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = t};
    VkDeviceMemory mem;
    uint32_t *data;
    if (vkAllocateMemory(dev, &ai, NULL, &mem) != VK_SUCCESS || vkBindBufferMemory(dev, buf, mem, 0) != VK_SUCCESS ||
        vkMapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, (void **)&data) != VK_SUCCESS) return 0;
    memset(data, 0, size);
    VkCommandPoolCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = q};
    VkCommandPool pool;
    if (vkCreateCommandPool(dev, &pi, NULL, &pool) != VK_SUCCESS) return 0;
    VkCommandBufferAllocateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = 1};
    VkCommandBuffer cmd;
    if (vkAllocateCommandBuffers(dev, &ci, &cmd) != VK_SUCCESS) return 0;
    VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &begin);
    vkCmdFillBuffer(cmd, buf, 0, size, 0x50485542);
    VkMemoryBarrier mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) return 0;
    VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence;
    if (vkCreateFence(dev, &fi, NULL, &fence) != VK_SUCCESS) return 0;
    VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
    if (vkQueueSubmit(queue, 1, &si, fence) != VK_SUCCESS || vkWaitForFences(dev, 1, &fence, VK_TRUE, 3000000000ull) != VK_SUCCESS) return 0;
    for (size_t i = 0; i < size / 4; i++) if (data[i] != 0x50485542) return 0;
    return 1;
}

// The loader quietly goes back to the device's own driver when it can't use the other one, so look at what's really loaded.
// The folder and file name are enough, and the list may have /data/data where the caller said /data/user/0.
static int mapped(const char *path) {
    const char *name = strrchr(path, '/');
    while (name && name > path && name[-1] != '/') name--;
    if (name && name > path) path = name - 1;
    FILE *f = fopen("/proc/self/maps", "r");
    char text[1024];
    int found = 0;
    while (f && !found && fgets(text, sizeof text, f)) found = strstr(text, path) != NULL;
    if (f) fclose(f);
    return found;
}

static void sampled(PFN_vkGetPhysicalDeviceFormatProperties properties, VkPhysicalDevice device, VkFormat format, const char *key) {
    VkFormatProperties p;
    properties(device, format, &p);
    line(key, p.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT ? "1" : "0");
}

// The core features a driver has, one line each. "vulkan.features=1" says that the list is complete.
#define FEATURES(X) \
    X(robustBufferAccess) X(fullDrawIndexUint32) X(imageCubeArray) X(independentBlend) X(geometryShader) \
    X(tessellationShader) X(sampleRateShading) X(dualSrcBlend) X(logicOp) X(multiDrawIndirect) \
    X(drawIndirectFirstInstance) X(depthClamp) X(depthBiasClamp) X(fillModeNonSolid) X(depthBounds) X(wideLines) \
    X(largePoints) X(alphaToOne) X(multiViewport) X(samplerAnisotropy) X(textureCompressionETC2) \
    X(textureCompressionASTC_LDR) X(textureCompressionBC) X(occlusionQueryPrecise) X(pipelineStatisticsQuery) \
    X(vertexPipelineStoresAndAtomics) X(fragmentStoresAndAtomics) X(shaderTessellationAndGeometryPointSize) \
    X(shaderImageGatherExtended) X(shaderStorageImageExtendedFormats) X(shaderStorageImageMultisample) \
    X(shaderStorageImageReadWithoutFormat) X(shaderStorageImageWriteWithoutFormat) \
    X(shaderUniformBufferArrayDynamicIndexing) X(shaderSampledImageArrayDynamicIndexing) \
    X(shaderStorageBufferArrayDynamicIndexing) X(shaderStorageImageArrayDynamicIndexing) X(shaderClipDistance) \
    X(shaderCullDistance) X(shaderFloat64) X(shaderInt64) X(shaderInt16)
static void features(PFN_vkGetPhysicalDeviceFeatures get, VkPhysicalDevice device) {
    if (!get) return;
    VkPhysicalDeviceFeatures f;
    get(device, &f);
#define X(name) if (f.name) line("vulkan.feature", #name);
    FEATURES(X)
#undef X
    line("vulkan.features", "1");
}

static void vulkan(void *lib, const char *driver) {
    if (!lib) { line("vulkan", "none"); return; }
    PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
    if (!get) return;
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
    LOAD(instance, vkGetPhysicalDeviceFormatProperties);
    LOAD(instance, vkGetPhysicalDeviceFeatures);
    uint32_t count = 1;
    VkPhysicalDevice device;
    r = vkEnumeratePhysicalDevices(instance, &count, &device);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) return;
    if (count == 0) { line("vulkan", "none"); return; }

    if (driver && !mapped(driver)) { line("driver.loaded", "0"); return; }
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
    features(vkGetPhysicalDeviceFeatures, device);
    if (driver && !vkGetPhysicalDeviceFormatProperties) return;
    if (vkGetPhysicalDeviceFormatProperties) {
        sampled(vkGetPhysicalDeviceFormatProperties, device, VK_FORMAT_BC7_UNORM_BLOCK, "vulkan.bc7");
        sampled(vkGetPhysicalDeviceFormatProperties, device, VK_FORMAT_BC3_UNORM_BLOCK, "vulkan.bc3");
        // Only the hardware report uses these.
        if (!driver) {
            sampled(vkGetPhysicalDeviceFormatProperties, device, VK_FORMAT_BC7_SRGB_BLOCK, "vulkan.bc7.srgb");
            sampled(vkGetPhysicalDeviceFormatProperties, device, VK_FORMAT_BC3_SRGB_BLOCK, "vulkan.bc3.srgb");
        }
    }
    if (driver) line("driver.works", works(instance, device, get) ? "1" : "0");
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
    if (argc > 1 && !strcmp(argv[1], "gles")) gles();
#ifdef __aarch64__
    else if (argc == 5 && !strcmp(argv[1], "driver")) {
        char dir[512], path[1024];
        snprintf(dir, sizeof dir, "%s/", argv[2]);   // the loader joins the two without a slash
        snprintf(path, sizeof path, "%s%s", dir, argv[3]);
        void *lib = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, NULL, argv[4], dir, argv[3], NULL, NULL);
        if (lib) vulkan(lib, path); else line("driver.loaded", "0");
    }
#endif
    else vulkan(dlopen("libvulkan.so", RTLD_NOW), NULL);
    line("done", "1");
    _exit(0);  // skip the drivers' own exit handlers, which can crash
}
