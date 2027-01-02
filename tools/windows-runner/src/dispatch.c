// Resolve only signatures supported by the integer/pointer Box64 bridge.
// The guest loader also queries optional commands, which must remain NULL
// when the driver doesn't expose them.
#include "shim.h"
#include "windows_vk.h"
#include "wsi.h"
#include "bc_layer.h"
#include "vk_gaps.h"
#include <unistd.h>
#include <limits.h>
#include <pthread.h>
#include <time.h>
#include <stdlib.h>
#include <sys/system_properties.h>
#include <sys/mman.h>
#include "win_memory.h"

static pthread_mutex_t frame_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t frame_ready = PTHREAD_COND_INITIALIZER;
static int paused;
static void save_cache(void);
static void finish_cache(void);
static VkDevice warm_device;
void render_pause(int pause)
{
    pthread_mutex_lock(&frame_lock);
    paused = pause;
    if (!pause) pthread_cond_signal(&frame_ready);
    pthread_mutex_unlock(&frame_lock);
    // Before the first device there's nothing to save, and Box64 may not have started.
    if (pause && __atomic_load_n(&warm_device, __ATOMIC_ACQUIRE)) {
        // Pause is the safe moment to persist caches: guest main thread blocks in acquire.
        void SerializeAllMapping(void);
        save_cache();
        SerializeAllMapping();
        // Android can stop the app at any time once pause returns.
        finish_cache();
        fprintf(stderr, "[kd] serialized translations and pipelines on pause\n");
    }
}

static double kd_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

// Box64: write any new JIT blocks to the DynaCache folder (normally done at shutdown).
void SerializeAllMapping(void);

static unsigned long long kd_draw_calls, kd_submit_calls, kd_pipeline_calls, kd_pipeline_count;
static _Atomic double kd_pipeline_ms;
static double kd_acquire_ms;

// The engine keeps its fences, command pools and framebuffers in tables of
// three and indexes them with the number vkAcquireNextImageKHR returns. Some
// drivers (Samsung's Xclipse) make more images than that. The engine then gets
// three images of our own, and present() copies them to the driver's.
enum { GUEST_IMAGES = 3, MAX_IMAGES = 16 };
static struct {
    VkPhysicalDevice gpu;
    VkSwapchainKHR swap;
    VkExtent2D size;
    unsigned real_count, next;
    VkImage real[MAX_IMAGES], image[GUEST_IMAGES];
    VkDeviceMemory memory[GUEST_IMAGES];
    u32 real_index[GUEST_IMAGES];
    // One of each per driver image.
    VkCommandPool pool;
    VkCommandBuffer commands[MAX_IMAGES];
    VkSemaphore copied[MAX_IMAGES];
    VkFence done[MAX_IMAGES];
} chain;

// "adb shell setprop debug.porthub.hades.images 4" and "...hades.bc7 0" imitate
// a driver that makes more images or can't read BC7 textures.
static int imitate(const char *name, int otherwise)
{
    char text[PROP_VALUE_MAX];
    return __system_property_get(name, text) > 0 ? atoi(text) : otherwise;
}
// The game asks about formats before it makes a device.
static void bc_look_once(VkPhysicalDevice gpu)
{
    static VkPhysicalDevice looked;
    if (__atomic_exchange_n(&looked, gpu, __ATOMIC_ACQ_REL) != gpu) bc_look(gpu, vkGetPhysicalDeviceFormatProperties);
}
static void format_properties(VkPhysicalDevice gpu, VkFormat format, VkFormatProperties *out)
{
    bc_look_once(gpu);
    vkGetPhysicalDeviceFormatProperties(gpu, format, out);
    bc_format_properties(format, out);
    if ((format == VK_FORMAT_BC7_UNORM_BLOCK || format == VK_FORMAT_BC7_SRGB_BLOCK) &&
        !imitate("debug.porthub.hades.bc7", 1)) memset(out, 0, sizeof *out);
}
static void format_properties2(VkPhysicalDevice gpu, VkFormat format, VkFormatProperties2 *out)
{
    bc_look_once(gpu);
    vkGetPhysicalDeviceFormatProperties2(gpu, format, out);
    if (out) bc_format_properties(format, &out->formatProperties);
}
static VkResult image_format_properties(VkPhysicalDevice gpu, VkFormat format, VkImageType type,
    VkImageTiling tiling, VkImageUsageFlags usage, VkImageCreateFlags flags, VkImageFormatProperties *out)
{
    bc_look_once(gpu);
    return vkGetPhysicalDeviceImageFormatProperties(gpu, bc_asked(format), type, tiling, usage, flags, out);
}
static VkResult image_format_properties2(VkPhysicalDevice gpu, const VkPhysicalDeviceImageFormatInfo2 *info,
    VkImageFormatProperties2 *out)
{
    bc_look_once(gpu);
    VkPhysicalDeviceImageFormatInfo2 asked = *info;
    asked.format = bc_asked(info->format);
    return vkGetPhysicalDeviceImageFormatProperties2(gpu, &asked, out);
}

static void missing(void *emu, void *data)
{
    (void)emu;
    fprintf(stderr, "[hades] renderer needs %s\n", (char *)data);
    _Exit(14);
}
static void *resolve(const char *name, PFN_vkVoidFunction fn);
static void *native_bridge(const char *name, void *fn);
static void *instance_proc(VkInstance instance, const char *name);
static void *device_proc(VkDevice device, const char *name);

static struct { char *name; bx_import_t im; void *bridge; } native_cmds[1024];
static int nnative;
static pthread_mutex_t native_lock = PTHREAD_MUTEX_INITIALIZER;
static void *native_bridge(const char *name, void *fn)
{
    if (!name || !fn) return NULL;
    pthread_mutex_lock(&native_lock);
    for (int i = 0; i < nnative; ++i)
        if (!strcmp(native_cmds[i].name, name)) {
            void *b = native_cmds[i].bridge;
            pthread_mutex_unlock(&native_lock);
            return b;
        }
    if (nnative >= (int)(sizeof native_cmds / sizeof native_cmds[0])) {
        pthread_mutex_unlock(&native_lock);
        return NULL;
    }
    int i = nnative++;
    native_cmds[i].name = strdup(name);
    native_cmds[i].im.dll = "vulkan-1.dll";
    native_cmds[i].im.name = native_cmds[i].name;
    native_cmds[i].im.fn = fn;
    native_cmds[i].im.calls = 0;
    native_cmds[i].bridge = bx_import_bridge(&native_cmds[i].im);
    void *b = native_cmds[i].bridge;
    pthread_mutex_unlock(&native_lock);
    return b;
}

// Keep a cache for callers that supply none. The game directory can be on
// slow removable storage. Only the writer touches the temporary file.
static VkPipelineCache warm_cache;
static char cache_path[PATH_MAX], cache_tmp[PATH_MAX];
static pthread_mutex_t cache_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cache_ready = PTHREAD_COND_INITIALIZER, cache_done = PTHREAD_COND_INITIALIZER;
static pthread_t writer;
static int writer_started, stopping, requested, writing, dirty;
static double startup_compile_ms;
enum { CACHE_LIMIT = 64 << 20 };

// These buffers can be tens of MiB. Don't leave them in the allocator's
// free lists while the game is allocating the next level.
static void *snapshot_buffer(size_t size)
{
    return mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
}
static void open_cache(VkDevice device, const VkPhysicalDeviceProperties *gpu)
{
    // The guest can change its working directory while the writer runs.
    char dir[PATH_MAX];
    const char *storage = getenv("KD_DXVK_DIR");
    if (!storage || !*storage || access(storage, W_OK)) storage = getcwd(dir, sizeof dir);
    if (!storage) return;
    int len = snprintf(cache_path, sizeof cache_path, "%s/pipelines-%x-%x-%x.bin",
                       storage, gpu->vendorID, gpu->deviceID, gpu->driverVersion);
    if (len < 0 || (size_t)len + sizeof ".tmp" > sizeof cache_tmp) return;
    snprintf(cache_tmp, sizeof cache_tmp, "%s.tmp", cache_path);
    VkPipelineCacheCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    FILE *file = fopen(cache_path, "rb");
    void *data = MAP_FAILED;
    long size = 0;
    if (file) {
        size = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
        rewind(file);
        if (size >= 32 && size <= CACHE_LIMIT && (data = snapshot_buffer(size)) != MAP_FAILED &&
            fread(data, 1, size, file) == (size_t)size &&
            !memcmp((char *)data + 16, gpu->pipelineCacheUUID, VK_UUID_SIZE)) {
            ci.initialDataSize = size;
            ci.pInitialData = data;
        }
        fclose(file);
    }
    if (vkCreatePipelineCache(device, &ci, NULL, &warm_cache) == VK_SUCCESS) {
        startup_compile_ms = 0;
        __atomic_store_n(&warm_device, device, __ATOMIC_RELEASE);
        fprintf(stderr, "[hades] reused %zu pipeline bytes\n", ci.initialDataSize);
    } else warm_cache = VK_NULL_HANDLE;
    if (data != MAP_FAILED) munmap(data, size);
}
// A successful create may have been a cache hit. Compare on the writer
// thread before committing another large file.
static int cache_matches(const unsigned char *data, size_t n)
{
    FILE *f = fopen(cache_path, "rb");
    if (!f) return 0;
    int same = !fseek(f, 0, SEEK_END) && ftell(f) == (long)n && !fseek(f, 0, SEEK_SET);
    unsigned char chunk[64 << 10];
    while (same && n) {
        size_t len = n < sizeof chunk ? n : sizeof chunk;
        same = fread(chunk, 1, len, f) == len && !memcmp(chunk, data, len);
        data += len;
        n -= len;
    }
    fclose(f);
    return same;
}

static int write_cache(void)
{
    double start = kd_now_ms();
    size_t n = 0;
    if (!warm_cache || vkGetPipelineCacheData(warm_device, warm_cache, &n, NULL) ||
        n <= 32 || n > CACHE_LIMIT) return 0;
    // Leave the cache dirty for the next checkpoint if a snapshot would
    // eat into Android's memory reserve. Existing cache files remain usable.
    if (win_memory_pressure(n)) {
        fprintf(stderr, "[kd] pipeline snapshot deferred for low memory (%zu bytes)\n", n);
        return 0;
    }
    size_t capacity = n;
    void *data = snapshot_buffer(capacity);
    if (data == MAP_FAILED) return 0;
    int saved = 0;
    if (vkGetPipelineCacheData(warm_device, warm_cache, &n, data) == VK_SUCCESS && n > 32) {
        double snapshot = kd_now_ms();
        if (cache_matches(data, n)) {
            fprintf(stderr, "[kd] pipeline cache unchanged %zu bytes, snapshot %.1fms, compare %.1fms\n",
                    n, snapshot - start, kd_now_ms() - snapshot);
            munmap(data, capacity);
            return 1;
        }
        FILE *f = fopen(cache_tmp, "wb");
        if (f) {
            int ok = fwrite(data, 1, n, f) == n;
            saved = !fclose(f) && ok && !rename(cache_tmp, cache_path);
            if (!saved) unlink(cache_tmp);
        }
        fprintf(stderr, "[kd] pipeline cache %s %zu bytes, snapshot %.1fms, write %.1fms\n",
                saved ? "saved" : "failed", n, snapshot - start, kd_now_ms() - snapshot);
    }
    munmap(data, capacity);
    return saved;
}

// The cache uses Vulkan's default internal synchronization. A concurrent
// compile can grow it between queries (VK_INCOMPLETE). Retry next checkpoint.
static void *cache_writer(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&cache_lock);
    for (;;) {
        while (!requested && !stopping) pthread_cond_wait(&cache_ready, &cache_lock);
        if (!requested) break;
        requested = 0;
        writing = 1;
        dirty = 0;
        pthread_mutex_unlock(&cache_lock);
        int saved = write_cache();
        pthread_mutex_lock(&cache_lock);
        writing = 0;
        if (!saved) dirty = 1;
        pthread_cond_broadcast(&cache_done);
    }
    pthread_mutex_unlock(&cache_lock);
    return NULL;
}

static void request_cache_locked(void)
{
    if (dirty && !stopping) {
        if (!writer_started) writer_started = !pthread_create(&writer, NULL, cache_writer, NULL);
        if (writer_started) {
            requested = 1;
            pthread_cond_signal(&cache_ready);
        }
    }
}

static void save_cache(void)
{
    pthread_mutex_lock(&cache_lock);
    request_cache_locked();
    pthread_mutex_unlock(&cache_lock);
}
// Waits for the write in progress. Pause runs on Android's main thread, so no longer than a second.
static void finish_cache(void)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    ++until.tv_sec;
    int late = 0;
    pthread_mutex_lock(&cache_lock);
    while ((requested || writing) && !late) late = pthread_cond_timedwait(&cache_done, &cache_lock, &until);
    pthread_mutex_unlock(&cache_lock);
    if (late) fprintf(stderr, "[kd] pipeline save still running after pause\n");
}
static pthread_mutex_t twin_lock = PTHREAD_MUTEX_INITIALIZER;
static VkDevice tile_device;
static VkSwapchainKHR tile_swap;
static uint64_t tile_extent;
static void drop_device(VkDevice d, const void *guest)
{
    (void)guest;
    pthread_mutex_lock(&twin_lock);
    if (d == tile_device) {
        tile_device = VK_NULL_HANDLE;
        tile_swap = VK_NULL_HANDLE;
        __atomic_store_n(&tile_extent, 0, __ATOMIC_RELAXED);
    }
    pthread_mutex_unlock(&twin_lock);
    if (d == __atomic_load_n(&warm_device, __ATOMIC_ACQUIRE)) {
        // Finish any pending write before releasing the Vulkan handles.
        pthread_mutex_lock(&cache_lock);
        stopping = 1;
        requested = dirty;
        pthread_cond_signal(&cache_ready);
        pthread_mutex_unlock(&cache_lock);
        if (writer_started) pthread_join(writer, NULL);
        else if (dirty) write_cache();
        pthread_mutex_lock(&cache_lock);
        vkDestroyPipelineCache(d, warm_cache, NULL);
        warm_cache = VK_NULL_HANDLE;
        writer_started = stopping = requested = dirty = 0;
        __atomic_store_n(&warm_device, VK_NULL_HANDLE, __ATOMIC_RELEASE);
        pthread_mutex_unlock(&cache_lock);
    }
    vkDestroyDevice(d, NULL);
    bc_forget();
}

static void kd_get_features(VkPhysicalDevice gpu, VkPhysicalDeviceFeatures *f)
{
    vkGetPhysicalDeviceFeatures(gpu, f);
    gaps_features(gpu, f);
}
static void kd_get_features2(VkPhysicalDevice gpu, VkPhysicalDeviceFeatures2 *f2)
{
    vkGetPhysicalDeviceFeatures2(gpu, f2);
    gaps_features(gpu, &f2->features);
}

static int adreno_layers; // See make_layers.
static uint64_t packed_extent(VkExtent2D size)
{ return ((uint64_t)size.width << 32) | size.height; }
static void add_twin(VkDevice d, const VkRenderPassCreateInfo *ci, VkRenderPass pass);
static void drop_twin(VkDevice d, VkRenderPass pass);
static VkResult create_device(VkPhysicalDevice gpu, const VkDeviceCreateInfo *info,
                              const VkAllocationCallbacks *guest, VkDevice *out)
{
    (void)guest;
    // The driver only gets asked for what it has. DXVK's own structures are changed for this.
    VkDeviceCreateInfo local = *info;
    VkPhysicalDeviceFeatures feats;
    if (info->pEnabledFeatures) {
        feats = *info->pEnabledFeatures;
        gaps_enable(&feats);
        local.pEnabledFeatures = &feats;
    }
    for (const VkBaseInStructure *p = info->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) gaps_enable(&((VkPhysicalDeviceFeatures2 *)p)->features);
    }
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu, &props);
    adreno_layers = props.vendorID == 0x5143;
    VkResult r = vkCreateDevice(gpu, &local, NULL, out);
    pthread_mutex_lock(&cache_lock);
    chain.gpu = gpu;
    if (r == VK_SUCCESS) bc_device(gpu, *out, vkGetDeviceProcAddr, vkGetPhysicalDeviceMemoryProperties);
    if (r == VK_SUCCESS && props.vendorID == 0x5143 && props.deviceID == 0x43050a01 &&
        props.driverVersion == VK_MAKE_VERSION(512, 676, 53)) {
        pthread_mutex_lock(&twin_lock);
        if (!tile_device) tile_device = *out;
        pthread_mutex_unlock(&twin_lock);
    }
    if (r == VK_SUCCESS && !warm_device) {
        windows_vk_used(props.deviceName);
        open_cache(*out, &props);
    }
    pthread_mutex_unlock(&cache_lock);
    fprintf(stderr, "[hades] engine vkCreateDevice on %s returned %d\n", props.deviceName, r);
    return r;
}

static VkResult create_instance(const VkInstanceCreateInfo *in, const VkAllocationCallbacks *a, VkInstance *out)
{
    VkInstanceCreateInfo info = *in;
    for (const VkBaseInStructure *p = info.pNext; p; p = p->pNext) {
        fprintf(stderr, "[hades] instance chain %u\n", p->sType);
        if (p->sType != VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT &&
            p->sType != VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT &&
            p->sType != VK_STRUCTURE_TYPE_DEBUG_REPORT_CALLBACK_CREATE_INFO_EXT) break;
        info.pNext = p->pNext;
    }
    VkResult result = hades_instance(&info, a, out);
    fprintf(stderr, "[hades] engine vkCreateInstance returned %d\n", result);
    if (result != VK_SUCCESS) _Exit(13);
    return result;
}

static VkBool32 report(VkDebugReportFlagsEXT flags, VkDebugReportObjectTypeEXT type,
                       uint64_t object, size_t location, int32_t code,
                       const char *layer, const char *message, void *user)
{
    (void)flags; (void)type; (void)object; (void)location; (void)code; (void)user;
    fprintf(stderr, "[vulkan] %s: %s\n", layer, message);
    return VK_FALSE;
}
static VkResult create_report(VkInstance instance, const VkDebugReportCallbackCreateInfoEXT *in,
                              const VkAllocationCallbacks *guest, VkDebugReportCallbackEXT *out)
{
    (void)guest;
    PFN_vkCreateDebugReportCallbackEXT fn = (PFN_vkCreateDebugReportCallbackEXT)
        vkGetInstanceProcAddr(instance, "vkCreateDebugReportCallbackEXT");
    VkDebugReportCallbackCreateInfoEXT info = {
        .sType = VK_STRUCTURE_TYPE_DEBUG_REPORT_CALLBACK_CREATE_INFO_EXT,
        .flags = in->flags, .pfnCallback = report
    };
    return fn ? fn(instance, &info, NULL, out) : VK_ERROR_EXTENSION_NOT_PRESENT;
}

// Allocation callbacks contain guest code. Always use matching native
// allocation and destruction, even when the game supplies a custom allocator.
#define OBJECTS(X) X(BufferView) X(DescriptorPool) \
    X(DescriptorSetLayout) X(DescriptorUpdateTemplate) X(Event) X(Fence) X(Framebuffer) \
    X(PipelineCache) X(PipelineLayout) X(QueryPool) X(Sampler) \
    X(Semaphore)
#define OBJECT(type) \
static VkResult make_##type(VkDevice d, const Vk##type##CreateInfo *ci, const void *a, Vk##type *out) \
{ (void)a; return vkCreate##type(d, ci, NULL, out); } \
static void drop_##type(VkDevice d, Vk##type obj, const void *a) \
{ (void)a; vkDestroy##type(d, obj, NULL); }
OBJECTS(OBJECT)
// These go through bc_layer.c, which stands in for PC texture formats the driver can't read.
static VkResult make_Image(VkDevice d, const VkImageCreateInfo *ci, const void *a, VkImage *out) { (void)a; return bc_create_image(d, ci, out); }
static void drop_Image(VkDevice d, VkImage i, const void *a) { (void)a; bc_destroy_image(d, i); }
static VkResult make_ShaderModule(VkDevice d, const VkShaderModuleCreateInfo *ci, const void *a, VkShaderModule *out)
{ (void)a; return gaps_shader(d, ci, out); }
static void drop_ShaderModule(VkDevice d, VkShaderModule m, const void *a) { (void)a; vkDestroyShaderModule(d, m, NULL); }
static VkResult make_Buffer(VkDevice d, const VkBufferCreateInfo *ci, const void *a, VkBuffer *out) { (void)a; return vkCreateBuffer(d, ci, NULL, out); }
static void drop_Buffer(VkDevice d, VkBuffer b, const void *a) { (void)a; bc_destroy_buffer(d, b); }
static VkResult make_CommandPool(VkDevice d, const VkCommandPoolCreateInfo *ci, const void *a, VkCommandPool *out) { (void)a; return vkCreateCommandPool(d, ci, NULL, out); }
static void drop_CommandPool(VkDevice d, VkCommandPool p, const void *a) { (void)a; bc_destroy_pool(d, p); }
// Desktop renderers may rely on color attachments surviving the end of
// the pass. Tile GPUs discard them when the store operation is DONT_CARE.
static VkResult make_pass(VkDevice d, const VkRenderPassCreateInfo *ci, const void *a, VkRenderPass *out)
{
    (void)a;
    static int force_store = -1;
    if (force_store < 0) {
        const char *v = getenv("KD_FORCE_STORE");
        force_store = v ? atoi(v) : 1;
        fprintf(stderr, "[kd] render pass store override: %s\n", force_store ? "on" : "off");
    }
    VkRenderPassCreateInfo copy = *ci;
    VkAttachmentDescription desc[16];
    if (ci->attachmentCount > 16) return VK_ERROR_TOO_MANY_OBJECTS;
    for (u32 i = 0; i < ci->attachmentCount; ++i) {
        desc[i] = ci->pAttachments[i];
        if (force_store && desc[i].format < VK_FORMAT_D16_UNORM)
            desc[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    copy.pAttachments = desc;
    VkResult r = vkCreateRenderPass(d, &copy, NULL, out);
    if (r == VK_SUCCESS) add_twin(d, &copy, *out);
    return r;
}
static void drop_pass(VkDevice d, VkRenderPass pass, const void *a)
{ (void)a; if (pass) drop_twin(d, pass); vkDestroyRenderPass(d, pass, NULL); }
// Qualcomm's Adreno driver (seen on Adreno 650, driver 512.746) crashes in
// vkCreateFramebuffer when a pass stores its attachments and the framebuffer has
// more than 30 layers and still fits in tile memory. Load and store operations
// don't count for render pass compatibility, so such a framebuffer can be made
// with a twin of the pass that stores nothing. Drawing still uses the real pass.
enum { SAFE_LAYERS = 30 };
static struct twin { VkRenderPass pass, twin; int overlay; } *twins;
static unsigned ntwins, twin_room;
// On the affected Adreno 740 driver a sparse UI pass can repeat a tile
// across the screen. Only match DXVK's single-color, read-back overlay.
static int overlay_pass(const VkRenderPassCreateInfo *ci)
{
    if (ci->pNext || ci->flags || ci->attachmentCount != 1 || ci->subpassCount != 1) return 0;
    const VkSubpassDescription *s = ci->pSubpasses;
    const VkAttachmentDescription *a = ci->pAttachments;
    if (!s->colorAttachmentCount || s->pColorAttachments->attachment != 0 ||
        s->pColorAttachments->layout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ||
        s->pDepthStencilAttachment || s->pResolveAttachments || s->inputAttachmentCount ||
        a->format != VK_FORMAT_B8G8R8A8_UNORM || a->samples != VK_SAMPLE_COUNT_1_BIT ||
        a->loadOp != VK_ATTACHMENT_LOAD_OP_LOAD || a->storeOp != VK_ATTACHMENT_STORE_OP_STORE ||
        a->initialLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ||
        a->finalLayout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) return 0;
    // DXVK can pad the subpass to the device's color target limit.
    for (u32 i = 1; i < s->colorAttachmentCount; ++i)
        if (s->pColorAttachments[i].attachment != VK_ATTACHMENT_UNUSED) return 0;
    for (u32 i = 0; i < ci->dependencyCount; ++i) {
        const VkSubpassDependency *dep = &ci->pDependencies[i];
        if (!dep->srcSubpass && !dep->dstSubpass &&
            (dep->dependencyFlags & VK_DEPENDENCY_BY_REGION_BIT) &&
            (dep->srcAccessMask & VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) &&
            (dep->dstAccessMask & VK_ACCESS_SHADER_READ_BIT)) return 1;
    }
    return 0;
}
static void add_twin(VkDevice d, const VkRenderPassCreateInfo *ci, VkRenderPass pass)
{
    if (!adreno_layers) return;
    VkRenderPassCreateInfo copy = *ci;
    VkAttachmentDescription desc[16];
    for (u32 i = 0; i < ci->attachmentCount; ++i) {
        desc[i] = ci->pAttachments[i];
        desc[i].storeOp = desc[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    copy.pAttachments = desc;
    VkRenderPass twin;
    if (vkCreateRenderPass(d, &copy, NULL, &twin) != VK_SUCCESS) return;
    pthread_mutex_lock(&twin_lock);
    int room = ntwins < twin_room;
    if (!room) {
        unsigned more = twin_room ? twin_room * 2 : 256;
        struct twin *bigger = realloc(twins, more * sizeof *twins);
        if (bigger) { twins = bigger; twin_room = more; room = 1; }
    }
    if (room) twins[ntwins++] = (struct twin){pass, twin, d == tile_device && overlay_pass(ci)};
    pthread_mutex_unlock(&twin_lock);
    if (!room) vkDestroyRenderPass(d, twin, NULL);
}
static void drop_twin(VkDevice d, VkRenderPass pass)
{
    VkRenderPass twin = VK_NULL_HANDLE;
    pthread_mutex_lock(&twin_lock);
    for (unsigned i = 0; i < ntwins; ++i)
        if (twins[i].pass == pass) {
            twin = twins[i].twin;
            twins[i] = twins[--ntwins];
            break;
        }
    pthread_mutex_unlock(&twin_lock);
    vkDestroyRenderPass(d, twin, NULL);
}
static void begin_pass(VkCommandBuffer cmd, const VkRenderPassBeginInfo *info, VkSubpassContents contents)
{
    vkCmdBeginRenderPass(cmd, info, contents);
    uint64_t size = __atomic_load_n(&tile_extent, __ATOMIC_RELAXED);
    if (!size || contents != VK_SUBPASS_CONTENTS_INLINE || info->pNext ||
        info->renderArea.offset.x || info->renderArea.offset.y ||
        packed_extent(info->renderArea.extent) != size) return;
    int overlay = 0;
    pthread_mutex_lock(&twin_lock);
    for (unsigned i = 0; i < ntwins; ++i)
        if (twins[i].pass == info->renderPass) { overlay = twins[i].overlay; break; }
    pthread_mutex_unlock(&twin_lock);
    if (!overlay) return;
    // Touch the first tile before guest draws without rebinding their
    // pipeline. This costs one black pixel if the UI doesn't cover it.
    VkClearAttachment clear = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                               .clearValue.color.float32 = {0, 0, 0, 1}};
    VkClearRect corner = {.rect.extent = {1, 1}, .layerCount = 1};
    vkCmdClearAttachments(cmd, 1, &clear, 1, &corner);
    static int logged;
    if (!__atomic_exchange_n(&logged, 1, __ATOMIC_RELAXED))
        fprintf(stderr, "[kd] Adreno overlay first-tile workaround active\n");
}
static VkResult make_layers(VkDevice d, const VkFramebufferCreateInfo *ci, const void *a, VkFramebuffer *out)
{
    (void)a;
    VkFramebufferCreateInfo copy = *ci;
    if (adreno_layers && ci->layers > SAFE_LAYERS) {
        pthread_mutex_lock(&twin_lock);
        for (unsigned i = 0; i < ntwins; ++i)
            if (twins[i].pass == ci->renderPass) { copy.renderPass = twins[i].twin; break; }
        pthread_mutex_unlock(&twin_lock);
        static int logged;
        if (!__atomic_exchange_n(&logged, 1, __ATOMIC_RELAXED))
            fprintf(stderr, "[kd] framebuffer with %u layers: %s\n", ci->layers,
                    copy.renderPass != ci->renderPass ? "using a pass without stores to create it" : "no other pass for it");
        // An error the game can report beats a crash inside the driver.
        if (copy.renderPass == ci->renderPass) return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    return vkCreateFramebuffer(d, &copy, NULL, out);
}
static VkResult allocate(VkDevice d, const VkMemoryAllocateInfo *i, const void *a, VkDeviceMemory *m)
{ (void)a; return bc_allocate_memory(d, i, m); }
static void deallocate(VkDevice d, VkDeviceMemory m, const void *a)
{ (void)a; bc_free_memory(d, m); }
static struct { VkQueue queue; VkDevice device; u32 family; } queues[8];
static void get_queue(VkDevice d, u32 family, u32 index, VkQueue *out)
{
    vkGetDeviceQueue(d, family, index, out);
    for (unsigned i = 0; i < 8; ++i)
        if (!queues[i].queue || queues[i].queue == *out) {
            queues[i].queue = *out;
            queues[i].device = d;
            queues[i].family = family;
            return;
        }
}
static unsigned find_queue(VkQueue q)
{
    for (unsigned i = 0; i < 8; ++i) if (queues[i].queue == q) return i;
    return 0;
}
static u32 queue_family(VkQueue q) { return queues[find_queue(q)].family; }
static void drop_chain(VkDevice d)
{
    if (!chain.swap) return;
    vkDeviceWaitIdle(d);
    for (unsigned i = 0; i < GUEST_IMAGES; ++i) {
        vkDestroyImage(d, chain.image[i], NULL);
        vkFreeMemory(d, chain.memory[i], NULL);
    }
    for (unsigned i = 0; i < chain.real_count; ++i) {
        vkDestroySemaphore(d, chain.copied[i], NULL);
        vkDestroyFence(d, chain.done[i], NULL);
    }
    vkDestroyCommandPool(d, chain.pool, NULL);
    VkPhysicalDevice gpu = chain.gpu;
    memset(&chain, 0, sizeof chain);
    chain.gpu = gpu;
}
static int memory_type(u32 allowed)
{
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(chain.gpu, &m);
    return hades_copy_memory(&m, allowed);
}
static VkResult make_chain(VkDevice d, VkSwapchainKHR swap, const VkSwapchainCreateInfoKHR *ci, unsigned count)
{
    chain.swap = swap;
    chain.size = ci->imageExtent;
    u32 n = MAX_IMAGES;
    VkResult r = vkGetSwapchainImagesKHR(d, swap, &n, chain.real);
    if (r || n != count) return VK_ERROR_INITIALIZATION_FAILED;
    chain.real_count = n;
    for (unsigned i = 0; i < GUEST_IMAGES; ++i) {
        VkImageCreateInfo info = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = ci->imageFormat,
            .extent = {ci->imageExtent.width, ci->imageExtent.height, 1}, .mipLevels = 1, .arrayLayers = 1,
            .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = ci->imageUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
        };
        if ((r = vkCreateImage(d, &info, NULL, &chain.image[i]))) return r;
        VkMemoryRequirements need;
        vkGetImageMemoryRequirements(d, chain.image[i], &need);
        int type = memory_type(need.memoryTypeBits);
        if (type < 0) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
        VkMemoryAllocateInfo mem = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = need.size, .memoryTypeIndex = type};
        if ((r = vkAllocateMemory(d, &mem, NULL, &chain.memory[i])) ||
            (r = vkBindImageMemory(d, chain.image[i], chain.memory[i], 0))) return r;
    }
    for (unsigned i = 0; i < n; ++i) {
        VkSemaphoreCreateInfo si = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
        if ((r = vkCreateSemaphore(d, &si, NULL, &chain.copied[i])) ||
            (r = vkCreateFence(d, &fi, NULL, &chain.done[i]))) return r;
    }
    return VK_SUCCESS;
}
static VkPresentModeKHR kd_choose_present_mode(VkSurfaceKHR surface, VkPresentModeKHR requested)
{
    // Keep FIFO unless explicitly asked to test another mode through kd_config.txt.
    VkPresentModeKHR chosen = VK_PRESENT_MODE_FIFO_KHR;
    const char *env = getenv("KD_PRESENT_MODE");
    if (env && *env) {
        if (!strcasecmp(env, "mailbox")) chosen = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (!strcasecmp(env, "immediate")) chosen = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (!strcasecmp(env, "requested")) chosen = requested;
    }
    uint32_t n = 0, supported = 0;
    VkPresentModeKHR modes[16];
    if (!vkGetPhysicalDeviceSurfacePresentModesKHR(chain.gpu, surface, &n, NULL) && n) {
        if (n > 16) n = 16;
        if (!vkGetPhysicalDeviceSurfacePresentModesKHR(chain.gpu, surface, &n, modes))
            for (uint32_t i = 0; i < n; ++i) if (modes[i] == chosen) supported = 1;
    }
    if (!supported) chosen = VK_PRESENT_MODE_FIFO_KHR;
    fprintf(stderr, "[kd] present mode requested %d, env '%s', chosen %d (supported %u)\n",
            (int)requested, env ? env : "", (int)chosen, n);
    return chosen;
}
static VkResult create_swap(VkDevice d, const VkSwapchainCreateInfoKHR *ci, const void *a, VkSwapchainKHR *out)
{
    (void)a;
    static int direct = -1;
    if (direct < 0) {
        const char *v = getenv("KD_DIRECT_SWAP");
        direct = v ? atoi(v) : 1;
        fprintf(stderr, "[hades] swap mode: %s\n", direct ? "direct" : "shadow-copy");
    }
    VkSwapchainCreateInfoKHR local = *ci;
    local.imageFormat = VK_FORMAT_R8G8B8A8_UNORM;
    local.presentMode = kd_choose_present_mode(ci->surface, ci->presentMode);
    local.minImageCount = imitate("debug.porthub.hades.images", ci->minImageCount);
    VkSurfaceCapabilitiesKHR caps;
    VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(chain.gpu, ci->surface, &caps);
    if (result != VK_SUCCESS) return result;
    result = hades_swap_options(&local, &caps);
    if (result != VK_SUCCESS) return result;
    fprintf(stderr, "[hades] swap format %u, transform %u alpha %u\n", local.imageFormat, local.preTransform, local.compositeAlpha);
    int copies = caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (copies && !direct) local.imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkResult r = vkCreateSwapchainKHR(d, &local, NULL, out);
    u32 count = 0;
    if (!r) {
        VkResult counted = vkGetSwapchainImagesKHR(d, *out, &count, NULL);
        if (counted != VK_SUCCESS || !count) {
            vkDestroySwapchainKHR(d, *out, NULL);
            *out = VK_NULL_HANDLE;
            return counted != VK_SUCCESS ? counted : VK_ERROR_INITIALIZATION_FAILED;
        }
    }
    fprintf(stderr, "[hades] swapchain %ux%u result %d, asked for %u images, got %u\n",
            ci->imageExtent.width, ci->imageExtent.height, r, local.minImageCount, count);
    if (r || count <= GUEST_IMAGES) return r;
    if (direct) {
        fprintf(stderr, "[hades] direct play: engine renders on %u real screen images\n", count);
        return r;
    }
    drop_chain(d);
    r = copies && count <= MAX_IMAGES ? make_chain(d, *out, &local, count) : VK_ERROR_INITIALIZATION_FAILED;
    fprintf(stderr, "[hades] copying %u game images to %u screen images: %d\n", GUEST_IMAGES, count, r);
    if (r) {
        drop_chain(d);
        vkDestroySwapchainKHR(d, *out, NULL);
        *out = VK_NULL_HANDLE;
    }
    return r;
}
static VkResult make_swap(VkDevice d, const VkSwapchainCreateInfoKHR *ci, const void *a, VkSwapchainKHR *out)
{
    VkResult r = create_swap(d, ci, a, out);
    if (r != VK_SUCCESS) return r;
    pthread_mutex_lock(&twin_lock);
    if (d == tile_device) {
        tile_swap = *out;
        __atomic_store_n(&tile_extent, packed_extent(ci->imageExtent), __ATOMIC_RELAXED);
    }
    pthread_mutex_unlock(&twin_lock);
    return r;
}
// Copies the engine's image to the driver's, after the work the engine told
// the presentation to wait for. Returns the semaphore to wait for instead.
static VkResult copy_frame(VkDevice d, VkQueue q, const VkPresentInfoKHR *info, unsigned mine, u32 real)
{
    VkResult r;
    if (!chain.pool) {
        VkCommandPoolCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = queue_family(q)};
        if ((r = vkCreateCommandPool(d, &pi, NULL, &chain.pool))) return r;
        VkCommandBufferAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = chain.pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = chain.real_count};
        if ((r = vkAllocateCommandBuffers(d, &ai, chain.commands))) return r;
    }
    if ((r = vkWaitForFences(d, 1, &chain.done[real], VK_TRUE, UINT64_MAX)) ||
        (r = vkResetFences(d, 1, &chain.done[real]))) return r;
    VkCommandBuffer c = chain.commands[real];
    VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    if ((r = vkBeginCommandBuffer(c, &bi))) return r;
    VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkImageMemoryBarrier before[2] = {{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = chain.image[mine], .subresourceRange = all
    }, {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = chain.real[real], .subresourceRange = all
    }};
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 2, before);
    VkImageSubresourceLayers layer = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    VkImageCopy region = {.srcSubresource = layer, .dstSubresource = layer, .extent = {chain.size.width, chain.size.height, 1}};
    vkCmdCopyImage(c, chain.image[mine], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   chain.real[real], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    // Back to the layout the engine left its image in. This also holds its
    // next frame in the same image until the copy has been made.
    VkImageMemoryBarrier after[2] = {before[0], before[1]};
    after[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    after[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    after[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    after[0].newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    after[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    after[1].dstAccessMask = 0;
    after[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    after[1].newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 2, after);
    if ((r = vkEndCommandBuffer(c))) return r;
    VkPipelineStageFlags stages[8];
    if (info->waitSemaphoreCount > 8) return VK_ERROR_TOO_MANY_OBJECTS;
    for (u32 i = 0; i < info->waitSemaphoreCount; ++i) stages[i] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = info->waitSemaphoreCount, .pWaitSemaphores = info->pWaitSemaphores, .pWaitDstStageMask = stages,
        .commandBufferCount = 1, .pCommandBuffers = &c, .signalSemaphoreCount = 1, .pSignalSemaphores = &chain.copied[real]};
    return vkQueueSubmit(q, 1, &si, chain.done[real]);
}
static VkImage back[16];
static unsigned back_count;
static VkResult make_view(VkDevice d, const VkImageViewCreateInfo *ci, const void *a, VkImageView *out)
{
    (void)a;
    // DXVK creates SRGB views on a UNORM swapchain image so GPU writes get
    // gamma-encoded. Keep the requested format or the image looks washed out.
    for (unsigned i=0; i<back_count; ++i)
        if (ci->image == back[i])
            fprintf(stderr,"[hades] backbuffer view %u format %d\n",i,ci->format);
    VkImageViewCreateInfo copy = *ci;
    bc_view(&copy);
    return vkCreateImageView(d, &copy, NULL, out);
}
static void drop_view(VkDevice d, VkImageView v, const void *a)
{ (void)a; vkDestroyImageView(d,v,NULL); }
static VkResult swap_images(VkDevice d, VkSwapchainKHR swap, u32 *count, VkImage *images)
{
    uint32_t requested = images ? *count : 0;
    VkResult result = VK_SUCCESS;
    if (swap == chain.swap && chain.swap) {
        if (images && *count < GUEST_IMAGES) result = VK_INCOMPLETE;
        else *count = GUEST_IMAGES;
        if (images) memcpy(images, chain.image, *count * sizeof *images);
    } else result = vkGetSwapchainImagesKHR(d, swap, count, images);
    if (images && *count <= 16) {
        back_count = *count;
        memcpy(back, images, back_count * sizeof *back);
    }
    fprintf(stderr, "[hades] swap images request %u, got %u, result %d\n", requested, *count, result);
    return result;
}
static VkResult pipeline_result(VkResult r, int warming, u32 n, double start)
{
    if (warming && r == VK_SUCCESS) {
        double elapsed = kd_now_ms() - start;
        pthread_mutex_lock(&cache_lock);
        dirty = 1;
        // A cold burst can take tens of seconds before the next present.
        // Request one early snapshot so an interrupted launch can resume.
        if (!writer_started) {
            startup_compile_ms += elapsed;
            if (startup_compile_ms >= 15000) {
                startup_compile_ms = 0;
                request_cache_locked();
            }
        }
        pthread_mutex_unlock(&cache_lock);
    }
    __atomic_add_fetch(&kd_pipeline_calls, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&kd_pipeline_count, n, __ATOMIC_RELAXED);
    return r;
}
static VkResult pipelines(VkDevice d, VkPipelineCache cache, u32 n,
                          const VkGraphicsPipelineCreateInfo *infos, const void *a, VkPipeline *out)
{
    (void)a;
    int warming = !cache && d == __atomic_load_n(&warm_device, __ATOMIC_ACQUIRE);
    if (warming) cache = warm_cache;
    double t0 = kd_now_ms();
    VkResult r = gaps_pipelines(d, cache, n, infos, out);
    kd_pipeline_ms += kd_now_ms() - t0;
    return pipeline_result(r, warming, n, t0);
}
static VkResult compute_pipelines(VkDevice d, VkPipelineCache cache, u32 n,
                                  const VkComputePipelineCreateInfo *infos, const void *a, VkPipeline *out)
{
    (void)a;
    int warming = !cache && d == __atomic_load_n(&warm_device, __ATOMIC_ACQUIRE);
    if (warming) cache = warm_cache;
    double t0 = kd_now_ms();
    VkResult r = vkCreateComputePipelines(d, cache, n, infos, NULL, out);
    kd_pipeline_ms += kd_now_ms() - t0;
    return pipeline_result(r, warming, n, t0);
}
static VkResult queue_submit(VkQueue q, u32 submitCount, const VkSubmitInfo *submits, VkFence fence)
{
    __atomic_add_fetch(&kd_submit_calls, submitCount, __ATOMIC_RELAXED);
    VkResult r = vkQueueSubmit(q, submitCount, submits, fence);
    if (r == VK_ERROR_DEVICE_LOST) windows_vk_lost();
    return r;
}
// A landscape SurfaceView on a portrait-native display can remain
// suboptimal for its entire lifetime. Its images are still presentable.
static VkResult acquire(VkDevice d, VkSwapchainKHR swap, u64 delay,
                        VkSemaphore semaphore, VkFence fence, u32 *index)
{
    double t0 = kd_now_ms();
    pthread_mutex_lock(&frame_lock);
    while (paused) pthread_cond_wait(&frame_ready, &frame_lock);
    pthread_mutex_unlock(&frame_lock);
    VkResult r = vkAcquireNextImageKHR(d, swap, delay, semaphore, fence, index);
    kd_acquire_ms += kd_now_ms() - t0;
    if (swap == chain.swap && chain.swap && (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)) {
        unsigned mine = chain.next;
        chain.next = (mine + 1) % GUEST_IMAGES;
        chain.real_index[mine] = *index;
        *index = mine;
    }
    return r == VK_SUBOPTIMAL_KHR ? VK_SUCCESS : r;
}
static unsigned draws;
static void draw(VkCommandBuffer c, u32 n, u32 instances, u32 first, int offset, u32 first_instance)
{
    __atomic_add_fetch(&draws, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&kd_draw_calls, 1, __ATOMIC_RELAXED);
    vkCmdDrawIndexed(c, n, instances, first, offset, first_instance);
}
static void draw_plain(VkCommandBuffer c, u32 vertexCount, u32 instanceCount,
                       u32 firstVertex, u32 firstInstance)
{
    __atomic_add_fetch(&draws, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&kd_draw_calls, 1, __ATOMIC_RELAXED);
    vkCmdDraw(c, vertexCount, instanceCount, firstVertex, firstInstance);
}
void input_frame(void);
static VkResult present(VkQueue q, const VkPresentInfoKHR *info)
{
    static unsigned frames;
    static struct timespec start;
    static unsigned long long seen_draws, seen_submits, seen_pipeline_calls, seen_pipeline_count;
    static double seen_pipeline_ms, seen_acquire_ms;
    double present_t0 = kd_now_ms();
    double acquire_ms = kd_acquire_ms - seen_acquire_ms;
    unsigned long long draw_calls = __atomic_load_n(&kd_draw_calls, __ATOMIC_RELAXED) - seen_draws;
    unsigned long long submit_calls = __atomic_load_n(&kd_submit_calls, __ATOMIC_RELAXED) - seen_submits;
    unsigned long long pipeline_calls = __atomic_load_n(&kd_pipeline_calls, __ATOMIC_RELAXED) - seen_pipeline_calls;
    unsigned long long pipeline_count = __atomic_load_n(&kd_pipeline_count, __ATOMIC_RELAXED) - seen_pipeline_count;
    double compiled = kd_pipeline_ms;
    double pipeline_ms = compiled - seen_pipeline_ms;
    seen_pipeline_ms = compiled;
    VkResult r;
    if (chain.swap && info->swapchainCount == 1 && info->pSwapchains[0] == chain.swap) {
        unsigned mine = info->pImageIndices[0];
        u32 real = chain.real_index[mine];
        VkPresentInfoKHR local = *info;
        local.waitSemaphoreCount = 1;
        local.pWaitSemaphores = &chain.copied[real];
        local.pImageIndices = &real;
        r = copy_frame(queues[find_queue(q)].device, q, info, mine, real);
        if (r == VK_SUCCESS) r = vkQueuePresentKHR(q, &local);
    } else r = vkQueuePresentKHR(q, info);
    double present_ms = kd_now_ms() - present_t0;
    double total_ms = present_ms;
    static double last_present_end;
    if (last_present_end) total_ms += present_t0 - last_present_end;
#ifdef WINDOWS_PROFILE_JIT
    extern void jit_profile_frame(unsigned, double);
    jit_profile_frame(frames + 1, total_ms);
#endif
    if (total_ms >= 25.0)
        fprintf(stderr, "[kd] slow frame %u: total %.1fms presentcall %.1fms acquire %.1fms draws +%llu submits +%llu pipelines +%llu/%llu (%.1fms) result %d\n",
                frames + 1, total_ms, present_ms, acquire_ms, draw_calls, submit_calls,
                pipeline_calls, pipeline_count, pipeline_ms, (int)r);
    last_present_end = kd_now_ms();
    seen_draws = __atomic_load_n(&kd_draw_calls, __ATOMIC_RELAXED);
    seen_submits = __atomic_load_n(&kd_submit_calls, __ATOMIC_RELAXED);
    seen_pipeline_calls = __atomic_load_n(&kd_pipeline_calls, __ATOMIC_RELAXED);
    seen_pipeline_count = __atomic_load_n(&kd_pipeline_count, __ATOMIC_RELAXED);
    seen_acquire_ms = kd_acquire_ms;
    input_frame();
    // Persist after startup and periodically so later scene pipelines survive next start.
    // (JIT DynaCache is serialized on pause instead: doing it here cost ~0.9s hitches.)
    if (frames == 300 || frames == 1800 || (frames > 1800 && frames % 3600 == 0)) save_cache();
    if (frames % 300 == 0) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        double seconds = (now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) / 1e9;
        if (frames && seconds > 0) fprintf(stderr, "[hades] 300 frames at %.1f fps\n", 300 / seconds);
        start = now;
    }
    if (++frames <= 3 || !(frames % 300))
        fprintf(stderr, "[hades] presentation %u returned %d, %u indexed draws\n", frames, r,
                __atomic_load_n(&draws, __ATOMIC_RELAXED));
    return r == VK_SUBOPTIMAL_KHR ? VK_SUCCESS : r;
}
static void drop_pipeline(VkDevice d, VkPipeline p, const void *a)
{ (void)a; vkDestroyPipeline(d, p, NULL); }
static void drop_swap(VkDevice d, VkSwapchainKHR s, const void *a)
{
    (void)a;
    if (s == chain.swap) drop_chain(d);
    pthread_mutex_lock(&twin_lock);
    if (d == tile_device && s == tile_swap) {
        tile_swap = VK_NULL_HANDLE;
        __atomic_store_n(&tile_extent, 0, __ATOMIC_RELAXED);
    }
    pthread_mutex_unlock(&twin_lock);
    vkDestroySwapchainKHR(d, s, NULL);
}

#define ENTRY(n, f) {{"vulkan-1.dll", #n, (void *)(f), 0}, NULL}
// Direct commands use the address the selected loader returned for this name.
#define DIRECT(n) ENTRY(n, NULL)
static struct { bx_import_t im; void *bridge; } commands[] = {
    ENTRY(vkCreateDebugReportCallbackEXT, create_report),
    ENTRY(vkEnumerateInstanceExtensionProperties, hades_extensions),
    ENTRY(vkGetPhysicalDeviceFeatures2KHR, kd_get_features2),
    ENTRY(vkGetPhysicalDeviceFeatures2, kd_get_features2),
    DIRECT(vkGetPhysicalDeviceProperties2KHR),
    DIRECT(vkGetPhysicalDeviceMemoryProperties2KHR),
    ENTRY(vkGetPhysicalDeviceFormatProperties2KHR, format_properties2),
    DIRECT(vkGetPhysicalDeviceQueueFamilyProperties2KHR),
    ENTRY(vkCreateInstance, create_instance),
    ENTRY(vkGetInstanceProcAddr, instance_proc),
    ENTRY(vkGetDeviceProcAddr, device_proc),
    DIRECT(vkEnumerateInstanceVersion),
    DIRECT(vkEnumerateInstanceLayerProperties),
    DIRECT(vkEnumeratePhysicalDevices),
    DIRECT(vkEnumerateDeviceExtensionProperties),
    DIRECT(vkEnumerateDeviceLayerProperties),
    ENTRY(vkGetPhysicalDeviceFeatures, kd_get_features),
    ENTRY(vkCreateFramebuffer, make_layers), // Before the plain one: the first match counts.
    DIRECT(vkGetPhysicalDeviceProperties),
    ENTRY(vkGetPhysicalDeviceFormatProperties, format_properties),
    ENTRY(vkGetPhysicalDeviceImageFormatProperties, image_format_properties),
    DIRECT(vkGetPhysicalDeviceMemoryProperties),
    DIRECT(vkGetPhysicalDeviceQueueFamilyProperties),
    DIRECT(vkGetPhysicalDeviceSparseImageFormatProperties),
    DIRECT(vkEnumeratePhysicalDeviceGroups),
    DIRECT(vkGetPhysicalDeviceProperties2),
    ENTRY(vkGetPhysicalDeviceFormatProperties2, format_properties2),
    ENTRY(vkGetPhysicalDeviceImageFormatProperties2, image_format_properties2),
    ENTRY(vkGetPhysicalDeviceImageFormatProperties2KHR, image_format_properties2),
    DIRECT(vkGetPhysicalDeviceMemoryProperties2),
    DIRECT(vkGetPhysicalDeviceQueueFamilyProperties2),
    DIRECT(vkGetPhysicalDeviceSparseImageFormatProperties2),
    ENTRY(vkCreateDevice, create_device),
    ENTRY(vkDestroyDevice, drop_device),
#define PAIR(type) ENTRY(vkCreate##type, make_##type), ENTRY(vkDestroy##type, drop_##type),
    OBJECTS(PAIR) PAIR(Buffer) PAIR(CommandPool) PAIR(Image) PAIR(ShaderModule)
    ENTRY(vkCreateImageView, make_view), ENTRY(vkDestroyImageView, drop_view),
    ENTRY(vkCreateRenderPass, make_pass), ENTRY(vkDestroyRenderPass, drop_pass),
    ENTRY(vkCreateGraphicsPipelines, pipelines), ENTRY(vkCreateComputePipelines, compute_pipelines),
    ENTRY(vkDestroyPipeline, drop_pipeline),
    ENTRY(vkAllocateMemory, allocate), ENTRY(vkFreeMemory, deallocate),
    ENTRY(vkCreateSwapchainKHR, make_swap), ENTRY(vkDestroySwapchainKHR, drop_swap),
    ENTRY(vkAllocateCommandBuffers, bc_allocate_commands), ENTRY(vkFreeCommandBuffers, bc_free_commands),
    ENTRY(vkResetCommandPool, bc_reset_pool), ENTRY(vkBeginCommandBuffer, bc_begin), ENTRY(vkResetCommandBuffer, bc_reset),
    ENTRY(vkBindBufferMemory, bc_bind_buffer), ENTRY(vkMapMemory, bc_map_memory), ENTRY(vkUnmapMemory, bc_unmap_memory),
    ENTRY(vkBindBufferMemory2, bc_bind_buffers), ENTRY(vkBindBufferMemory2KHR, bc_bind_buffers),
    ENTRY(vkCmdCopyBufferToImage, bc_upload), ENTRY(vkCmdCopyImageToBuffer, bc_download), ENTRY(vkCmdCopyImage, bc_copy),
    ENTRY(vkGetSwapchainImagesKHR, swap_images), ENTRY(vkAcquireNextImageKHR, acquire), ENTRY(vkQueuePresentKHR, present),
    ENTRY(vkGetDeviceQueue, get_queue), DIRECT(vkDeviceWaitIdle), DIRECT(vkQueueWaitIdle), ENTRY(vkQueueSubmit, queue_submit),
    DIRECT(vkEndCommandBuffer),
    ENTRY(vkCreateDescriptorUpdateTemplateKHR, make_DescriptorUpdateTemplate),
    ENTRY(vkDestroyDescriptorUpdateTemplateKHR, drop_DescriptorUpdateTemplate),
    DIRECT(vkUpdateDescriptorSetWithTemplateKHR),
    DIRECT(vkUpdateDescriptorSetWithTemplate),
    DIRECT(vkAllocateDescriptorSets), DIRECT(vkUpdateDescriptorSets), DIRECT(vkFreeDescriptorSets),
    DIRECT(vkResetDescriptorPool), DIRECT(vkGetFenceStatus), DIRECT(vkWaitForFences), DIRECT(vkResetFences),
    DIRECT(vkGetBufferMemoryRequirements), DIRECT(vkGetImageMemoryRequirements),
    DIRECT(vkGetBufferMemoryRequirements2), DIRECT(vkGetImageMemoryRequirements2),
    DIRECT(vkGetBufferMemoryRequirements2KHR),
    DIRECT(vkGetImageMemoryRequirements2KHR),
    DIRECT(vkBindImageMemory),
    DIRECT(vkFlushMappedMemoryRanges), DIRECT(vkInvalidateMappedMemoryRanges),
    DIRECT(vkCmdPipelineBarrier), DIRECT(vkCmdClearColorImage), DIRECT(vkCmdClearDepthStencilImage),
    DIRECT(vkCmdCopyBuffer),
    DIRECT(vkCmdBlitImage), DIRECT(vkCmdFillBuffer), DIRECT(vkCmdUpdateBuffer),
    ENTRY(vkCmdBeginRenderPass, begin_pass), DIRECT(vkCmdEndRenderPass), DIRECT(vkCmdBindPipeline),
    DIRECT(vkCmdBindDescriptorSets), ENTRY(vkCmdSetViewport, gaps_viewport), ENTRY(vkCmdSetScissor, gaps_scissor),
    ENTRY(vkCmdDrawIndirect, gaps_draw_indirect), ENTRY(vkCmdDrawIndexedIndirect, gaps_draw_indexed_indirect),
    DIRECT(vkCmdBindVertexBuffers), DIRECT(vkCmdBindIndexBuffer), DIRECT(vkCmdPushConstants),
    ENTRY(vkCmdDraw, draw_plain), ENTRY(vkCmdDrawIndexed, draw), DIRECT(vkCmdDispatch),
};

static void *instance_proc(VkInstance instance, const char *name)
{
    if (!name) return NULL;
    void *wsi = hades_wsi_proc(name);
    if (wsi && strcmp(name, "vkCreateInstance")) return wsi;
    PFN_vkVoidFunction fn = vkGetInstanceProcAddr(instance, name);
    if (!fn) return NULL;
    // Apply the same driver limits to the core query and its optional KHR alias.
    if (!strcmp(name, "vkGetPhysicalDeviceProperties2") || !strcmp(name, "vkGetPhysicalDeviceProperties2KHR"))
        fn = (PFN_vkVoidFunction)windows_vk_properties2;
    void *r = resolve(name, fn);
    return r ? r : native_bridge(name, (void *)fn);
}

static void *resolve(const char *name, PFN_vkVoidFunction fn)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; ++i) {
        if (strcmp(commands[i].im.name, name)) continue;
        pthread_mutex_lock(&lock);
        if (!commands[i].im.fn) commands[i].im.fn = (void *)fn;
        if (!commands[i].bridge) commands[i].bridge = bx_import_bridge(&commands[i].im);
        void *p = commands[i].bridge;
        pthread_mutex_unlock(&lock);
        return p;
    }
    return NULL;
}

static void *device_proc(VkDevice device, const char *name)
{
    if (!name) return NULL;
    PFN_vkVoidFunction fn = vkGetDeviceProcAddr(device, name);
    if (!fn) return NULL;
    void *r = resolve(name, fn);
    return r ? r : native_bridge(name, (void *)fn);
}

void *hades_loader_proc(const char *name)
{
    return instance_proc(VK_NULL_HANDLE, name);
}
