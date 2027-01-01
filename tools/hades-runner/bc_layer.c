// See bc_layer.h. Unpacked pictures take up to eight times the memory, so past a share of the device's they are made
// as ETC2, which takes about what the PC format does and looks slightly worse.
#define VK_NO_PROTOTYPES
#include "bc_layer.h"
#include "textures.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>
#include <unistd.h>

typedef uint64_t u64;
typedef uint32_t u32;

#define CALLS(F) F(CreateImage) F(DestroyImage) F(GetImageMemoryRequirements) F(AllocateMemory) F(FreeMemory) F(MapMemory) F(UnmapMemory) \
    F(BindBufferMemory) F(CreateBuffer) F(DestroyBuffer) F(GetBufferMemoryRequirements) \
    F(AllocateCommandBuffers) F(FreeCommandBuffers) F(BeginCommandBuffer) F(ResetCommandBuffer) F(ResetCommandPool) \
    F(DestroyCommandPool) F(CmdCopyBufferToImage) F(CmdCopyImageToBuffer) F(CmdCopyImage)
static struct {
#define F(n) PFN_vk##n n;
    CALLS(F)
#undef F
    PFN_vkBindBufferMemory2 BindBufferMemory2;
} vk;
static VkDevice device;
static VkPhysicalDeviceMemoryProperties memory;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int etc2;
static u64 unpacked, share;
static int always_etc2;
void bc_always_etc2(void) { always_etc2 = 1; }

// ---- formats

typedef struct { VkFormat bc, pixels, etc; int kind, missing; } Format;
static Format formats[] = {
    {VK_FORMAT_BC1_RGB_UNORM_BLOCK, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK, BC1, 0},
    {VK_FORMAT_BC1_RGB_SRGB_BLOCK, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK, BC1, 0},
    {VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, BC1A, 0},
    {VK_FORMAT_BC1_RGBA_SRGB_BLOCK, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK, BC1A, 0},
    {VK_FORMAT_BC2_UNORM_BLOCK, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, BC2, 0},
    {VK_FORMAT_BC2_SRGB_BLOCK, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK, BC2, 0},
    {VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, BC3, 0},
    {VK_FORMAT_BC3_SRGB_BLOCK, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK, BC3, 0},
    {VK_FORMAT_BC4_UNORM_BLOCK, VK_FORMAT_R8_UNORM, VK_FORMAT_UNDEFINED, BC4, 0},
    {VK_FORMAT_BC4_SNORM_BLOCK, VK_FORMAT_R8_SNORM, VK_FORMAT_UNDEFINED, BC4S, 0},
    {VK_FORMAT_BC5_UNORM_BLOCK, VK_FORMAT_R8G8_UNORM, VK_FORMAT_UNDEFINED, BC5, 0},
    {VK_FORMAT_BC5_SNORM_BLOCK, VK_FORMAT_R8G8_SNORM, VK_FORMAT_UNDEFINED, BC5S, 0},
    {VK_FORMAT_BC6H_UFLOAT_BLOCK, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_UNDEFINED, BC6H, 0},
    {VK_FORMAT_BC6H_SFLOAT_BLOCK, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_UNDEFINED, BC6HS, 0},
    {VK_FORMAT_BC7_UNORM_BLOCK, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, BC7, 0},
    {VK_FORMAT_BC7_SRGB_BLOCK, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK, BC7, 0},
};
enum { FORMATS = sizeof formats / sizeof *formats };
static int active;

static Format *find(VkFormat f)
{
    for (int i = 0; i < FORMATS; ++i) if (formats[i].bc == f) return &formats[i];
    return NULL;
}
static Format *replaced(VkFormat f)
{
    Format *t = active ? find(f) : NULL;
    return t && t->missing ? t : NULL;
}

void bc_look(VkPhysicalDevice gpu, PFN_vkGetPhysicalDeviceFormatProperties get)
{
    // "adb shell setprop debug.porthub.bc 0" imitates a driver that can't read any of them, "1" one that can.
    char text[PROP_VALUE_MAX];
    int imitated = __system_property_get("debug.porthub.bc", text) > 0 ? atoi(text) : -1;
    active = 0;
    for (int i = 0; i < FORMATS; ++i) {
        VkFormatProperties p;
        get(gpu, formats[i].bc, &p);
        formats[i].missing = imitated >= 0 ? !imitated : !(p.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT);
        active |= formats[i].missing;
    }
    VkFormatProperties p;
    get(gpu, VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, &p);
    etc2 = (p.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0;
    u64 ram = (u64)sysconf(_SC_PHYS_PAGES) * (u64)sysconf(_SC_PAGESIZE);
    // ETC2 looks the same in a game; pixels are only a little better for small, sharp pictures, which load first.
    share = always_etc2 ? 0 : ram / 16;
    // "adb shell setprop debug.porthub.bc.share 0" makes them all ETC2.
    if (__system_property_get("debug.porthub.bc.share", text) > 0) share = strtoull(text, NULL, 10) << 20;
    static int said;
    if (active && !said++)
        fprintf(stderr, "[bc] the driver can't read PC textures. Unpacking them, up to %llu MB, then %s\n",
                (unsigned long long)(share >> 20), etc2 ? "ETC2" : "still pixels");
}
int bc_active(void) { return active; }
int bc_stands_in(VkFormat f) { return replaced(f) != NULL; }
VkFormat bc_asked(VkFormat f) { Format *t = replaced(f); return t ? t->pixels : f; }
void bc_format_properties(VkFormat f, VkFormatProperties *out)
{
    if (!replaced(f)) return;
    memset(out, 0, sizeof *out);
    out->optimalTilingFeatures = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
        VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
}

// ---- what belongs to each of the game's objects

typedef struct Entry {
    struct Entry *next;
    u64 key;
    union {
        struct { Format *format; int to; u64 bytes; } image;
        struct { char *at; u64 size; } memory;                      // host-visible memory, mapped once and for all
        struct { VkDeviceMemory memory; u64 offset; } buffer;
        struct { VkCommandPool pool; struct Chunk *used; } commands;
    };
} Entry;
typedef struct { Entry *slot[1024]; } Table;
static Table images, memories, buffers, commands;

static Entry **place(Table *t, u64 key)
{
    Entry **e = &t->slot[(key * 0x9E3779B97F4A7C15ull) >> 54];
    while (*e && (*e)->key != key) e = &(*e)->next;
    return e;
}
static Entry *get(Table *t, u64 key) { return *place(t, key); }
static Entry *add(Table *t, u64 key)
{
    Entry **at = place(t, key), *e = *at;
    if (e) return e;
    if (!(e = calloc(1, sizeof *e))) return NULL;
    e->key = key;
    return *at = e;
}
static void drop(Table *t, u64 key)
{
    Entry **at = place(t, key), *e = *at;
    if (!e) return;
    *at = e->next;
    free(e);
}
#define KEY(handle) ((u64)(handle))

// ---- images

VkResult bc_create_image(VkDevice d, const VkImageCreateInfo *in, VkImage *out)
{
    Format *f = d == device ? replaced(in->format) : NULL;
    if (!f) return vk.CreateImage(d, in, NULL, out);
    u64 size = 0;
    for (u32 l = 0; l < in->mipLevels; ++l) {
        u32 w = in->extent.width >> l, h = in->extent.height >> l, z = in->extent.depth >> l;
        size += (u64)textures_size(f->kind, TO_PIXELS, w ? w : 1, h ? h : 1) * (z ? z : 1);
    }
    size *= in->arrayLayers;
    // Drivers read ETC2 as flat pictures only, not as volumes.
    int small = f->etc && etc2 && in->imageType == VK_IMAGE_TYPE_2D;
    pthread_mutex_lock(&lock);
    int to = small && unpacked + size > share ? TO_ETC2 : TO_PIXELS;
    if (to == TO_PIXELS) unpacked += size;
    pthread_mutex_unlock(&lock);
    VkImageCreateInfo info = *in;
    info.format = to == TO_ETC2 ? f->etc : f->pixels;
    info.flags &= ~VK_IMAGE_CREATE_BLOCK_TEXEL_VIEW_COMPATIBLE_BIT;
    info.usage &= ~(VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    info.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    // The list of formats its views can have names the PC ones. It only helps the driver, so it goes.
    VkBaseOutStructure *kept = NULL, **end = &kept;
    char copies[4][64];
    int n = 0;
    for (const VkBaseInStructure *p = in->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO) continue;
        size_t bytes = p->sType == VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO ? sizeof(VkExternalMemoryImageCreateInfo) : 0;
        if (!bytes || n == 4) { fprintf(stderr, "[bc] image chain %u left out\n", p->sType); continue; }
        memcpy(copies[n], p, bytes);
        *end = (VkBaseOutStructure *)copies[n++];
        (*end)->pNext = NULL;
        end = &(*end)->pNext;
    }
    info.pNext = kept;
    VkResult r = vk.CreateImage(d, &info, NULL, out);
    pthread_mutex_lock(&lock);
    Entry *e = r ? NULL : add(&images, KEY(*out));
    if (e) { e->image.format = f; e->image.to = to; e->image.bytes = to == TO_PIXELS ? size : 0; }
    else if (to == TO_PIXELS) unpacked -= size;
    static u32 made;
    if (e && ++made % 256 == 1) fprintf(stderr, "[bc] %u textures made, %llu MB unpacked\n", made, (unsigned long long)(unpacked >> 20));
    pthread_mutex_unlock(&lock);
    if (r) fprintf(stderr, "[bc] a %ux%u texture couldn't be made: %d\n", in->extent.width, in->extent.height, r);
    return r;
}

void bc_destroy_image(VkDevice d, VkImage image)
{
    if (active && d == device && image) {
        pthread_mutex_lock(&lock);
        Entry *e = get(&images, KEY(image));
        if (e) { unpacked -= e->image.bytes; drop(&images, KEY(image)); }
        pthread_mutex_unlock(&lock);
    }
    vk.DestroyImage(d, image, NULL);
}

void bc_view(VkImageViewCreateInfo *info)
{
    if (!active) return;
    pthread_mutex_lock(&lock);
    Entry *e = get(&images, KEY(info->image));
    int to = e ? e->image.to : 0;
    pthread_mutex_unlock(&lock);
    Format *f = e ? find(info->format) : NULL;
    if (f) info->format = to == TO_ETC2 ? f->etc : f->pixels;
}

// ---- memory: what the game writes to upload has to be readable here

VkResult bc_allocate_memory(VkDevice d, const VkMemoryAllocateInfo *in, VkDeviceMemory *out)
{
    VkResult r = vk.AllocateMemory(d, in, NULL, out);
    if (r || !active || d != device || in->memoryTypeIndex >= memory.memoryTypeCount ||
        !(memory.memoryTypes[in->memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) return r;
    void *at = NULL;
    if (vk.MapMemory(d, *out, 0, VK_WHOLE_SIZE, 0, &at)) return r;   // the game's own mapping still works
    pthread_mutex_lock(&lock);
    Entry *e = add(&memories, KEY(*out));
    if (e) { e->memory.at = at; e->memory.size = in->allocationSize; }
    pthread_mutex_unlock(&lock);
    if (!e) vk.UnmapMemory(d, *out);
    return r;
}
void bc_free_memory(VkDevice d, VkDeviceMemory m)
{
    if (active && d == device && m) {
        pthread_mutex_lock(&lock);
        drop(&memories, KEY(m));
        pthread_mutex_unlock(&lock);
    }
    vk.FreeMemory(d, m, NULL);
}
static char *mapped(VkDeviceMemory m, u64 *size)
{
    pthread_mutex_lock(&lock);
    Entry *e = active ? get(&memories, KEY(m)) : NULL;
    char *at = e ? e->memory.at : NULL;
    if (e && size) *size = e->memory.size;
    pthread_mutex_unlock(&lock);
    return at;
}
VkResult bc_map_memory(VkDevice d, VkDeviceMemory m, VkDeviceSize offset, VkDeviceSize size, VkMemoryMapFlags flags, void **out)
{
    char *at = mapped(m, NULL);
    if (!at) return vk.MapMemory(d, m, offset, size, flags, out);
    *out = at + offset;
    return VK_SUCCESS;
}
void bc_unmap_memory(VkDevice d, VkDeviceMemory m) { if (!mapped(m, NULL)) vk.UnmapMemory(d, m); }

static void bound(VkBuffer b, VkDeviceMemory m, u64 offset)
{
    if (!mapped(m, NULL)) return;
    pthread_mutex_lock(&lock);
    Entry *e = add(&buffers, KEY(b));
    if (e) { e->buffer.memory = m; e->buffer.offset = offset; }
    pthread_mutex_unlock(&lock);
}
VkResult bc_bind_buffer(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize offset)
{
    VkResult r = vk.BindBufferMemory(d, b, m, offset);
    if (!r && active) bound(b, m, offset);
    return r;
}
VkResult bc_bind_buffers(VkDevice d, uint32_t n, const VkBindBufferMemoryInfo *info)
{
    VkResult r = vk.BindBufferMemory2 ? vk.BindBufferMemory2(d, n, info) : VK_ERROR_EXTENSION_NOT_PRESENT;
    if (!r && active) for (u32 i = 0; i < n; ++i) bound(info[i].buffer, info[i].memory, info[i].memoryOffset);
    return r;
}
void bc_destroy_buffer(VkDevice d, VkBuffer b)
{
    if (active && b) {
        pthread_mutex_lock(&lock);
        drop(&buffers, KEY(b));
        pthread_mutex_unlock(&lock);
    }
    vk.DestroyBuffer(d, b, NULL);
}

// ---- room for unpacked uploads. A chunk belongs to one command buffer until the game records that one again.

enum { CHUNK = 16 << 20, SPARE = 4 };
typedef struct Chunk { struct Chunk *next; VkBuffer buffer; VkDeviceMemory memory; char *at; u64 size, used; } Chunk;
static Chunk *spare;
static int spares;

static void destroy_chunk(Chunk *c)
{
    vk.DestroyBuffer(device, c->buffer, NULL);
    vk.FreeMemory(device, c->memory, NULL);
    free(c);
}
static Chunk *make_chunk(u64 size)
{
    Chunk *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
    if (vk.CreateBuffer(device, &bi, NULL, &c->buffer)) { free(c); return NULL; }
    VkMemoryRequirements need;
    vk.GetBufferMemoryRequirements(device, c->buffer, &need);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (u32 i = 0; i < memory.memoryTypeCount; ++i) {
        if (!(need.memoryTypeBits >> i & 1) || (memory.memoryTypes[i].propertyFlags & want) != want) continue;
        VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = need.size, .memoryTypeIndex = i};
        if (vk.AllocateMemory(device, &ai, NULL, &c->memory)) continue;
        void *at;
        if (!vk.BindBufferMemory(device, c->buffer, c->memory, 0) && !vk.MapMemory(device, c->memory, 0, VK_WHOLE_SIZE, 0, &at)) {
            c->at = at;
            c->size = size;
            return c;
        }
        break;
    }
    destroy_chunk(c);
    return NULL;
}
/** [size] bytes for [cb] to copy from. */
static char *room(VkCommandBuffer cb, u64 size, VkBuffer *buffer, u64 *offset)
{
    char *at = NULL;
    pthread_mutex_lock(&lock);
    Entry *e = add(&commands, KEY(cb));
    Chunk *c = e ? e->commands.used : NULL;
    if (e && (!c || c->size - c->used < size)) {
        c = NULL;
        if (size <= CHUNK && spare) { c = spare; spare = c->next; --spares; }
        if (!c) c = make_chunk(size > CHUNK ? size : CHUNK);
        if (c) { c->used = 0; c->next = e->commands.used; e->commands.used = c; }
    }
    if (c) {
        at = c->at + c->used;
        *buffer = c->buffer;
        *offset = c->used;
        c->used = (c->used + size + 255) & ~255ull;
        if (c->used > c->size) c->used = c->size;
    }
    pthread_mutex_unlock(&lock);
    return at;
}
// With the lock held. The game may only do what leads here once the GPU is finished with the command buffer.
static void give_back(Entry *e)
{
    for (Chunk *c = e->commands.used, *next; c; c = next) {
        next = c->next;
        if (c->size == CHUNK && spares < SPARE) { c->next = spare; spare = c; ++spares; }
        else destroy_chunk(c);
    }
    e->commands.used = NULL;
}
static void recorded_again(VkCommandBuffer cb)
{
    if (!active) return;
    pthread_mutex_lock(&lock);
    Entry *e = get(&commands, KEY(cb));
    if (e) give_back(e);
    pthread_mutex_unlock(&lock);
}
static void pool_done(VkCommandPool pool, int gone)
{
    if (!active) return;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < 1024; ++i)
        for (Entry **at = &commands.slot[i], *e; (e = *at);) {
            if (e->commands.pool == pool) {
                give_back(e);
                if (gone) { *at = e->next; free(e); continue; }
            }
            at = &e->next;
        }
    pthread_mutex_unlock(&lock);
}

VkResult bc_allocate_commands(VkDevice d, const VkCommandBufferAllocateInfo *info, VkCommandBuffer *out)
{
    VkResult r = vk.AllocateCommandBuffers(d, info, out);
    if (r || !active) return r;
    pthread_mutex_lock(&lock);
    for (u32 i = 0; i < info->commandBufferCount; ++i) {
        Entry *e = add(&commands, KEY(out[i]));
        if (e) e->commands.pool = info->commandPool;
    }
    pthread_mutex_unlock(&lock);
    return r;
}
void bc_free_commands(VkDevice d, VkCommandPool pool, uint32_t n, const VkCommandBuffer *list)
{
    if (active) {
        pthread_mutex_lock(&lock);
        for (u32 i = 0; i < n; ++i) {
            Entry *e = list[i] ? get(&commands, KEY(list[i])) : NULL;
            if (e) { give_back(e); drop(&commands, KEY(list[i])); }
        }
        pthread_mutex_unlock(&lock);
    }
    vk.FreeCommandBuffers(d, pool, n, list);
}
VkResult bc_begin(VkCommandBuffer cb, const VkCommandBufferBeginInfo *info) { recorded_again(cb); return vk.BeginCommandBuffer(cb, info); }
VkResult bc_reset(VkCommandBuffer cb, VkCommandBufferResetFlags flags) { recorded_again(cb); return vk.ResetCommandBuffer(cb, flags); }
VkResult bc_reset_pool(VkDevice d, VkCommandPool p, VkCommandPoolResetFlags flags) { pool_done(p, 0); return vk.ResetCommandPool(d, p, flags); }
void bc_destroy_pool(VkDevice d, VkCommandPool p) { pool_done(p, 1); vk.DestroyCommandPool(d, p, NULL); }

// ---- copies

static void once(int *said, const char *what) { if (!__atomic_exchange_n(said, 1, __ATOMIC_RELAXED)) fprintf(stderr, "[bc] not done: %s\n", what); }

void bc_upload(VkCommandBuffer cb, VkBuffer from, VkImage image, VkImageLayout layout, uint32_t n, const VkBufferImageCopy *list)
{
    Entry copy = {0}, *e = NULL;
    const char *src = NULL;
    u64 left = 0;
    if (active) {
        pthread_mutex_lock(&lock);
        if ((e = get(&images, KEY(image)))) {
            copy = *e;
            Entry *b = get(&buffers, KEY(from)), *m = b ? get(&memories, KEY(b->buffer.memory)) : NULL;
            if (m && b->buffer.offset < m->memory.size) { src = m->memory.at + b->buffer.offset; left = m->memory.size - b->buffer.offset; }
        }
        pthread_mutex_unlock(&lock);
    }
    if (!e) { vk.CmdCopyBufferToImage(cb, from, image, layout, n, list); return; }
    static int no_source, no_room;
    if (!src) { once(&no_source, "a texture came from memory only the GPU can read"); return; }
    int kind = copy.image.format->kind, to = copy.image.to;
    for (u32 i = 0; i < n; ++i) {
        VkBufferImageCopy r = list[i];
        u32 w = r.imageExtent.width, h = r.imageExtent.height;
        u32 across = ((r.bufferRowLength ? r.bufferRowLength : w) + 3) / 4, down = ((r.bufferImageHeight ? r.bufferImageHeight : h) + 3) / 4;
        u32 pictures = r.imageExtent.depth * r.imageSubresource.layerCount;
        u64 slice = (u64)across * down * textures_block(kind), each = textures_size(kind, to, w, h);
        u64 last = slice * (pictures - 1) + ((u64)((h + 3) / 4 - 1) * across + (w + 3) / 4) * textures_block(kind);
        VkBuffer mine;
        u64 at;
        char *dst = pictures && w && h && r.bufferOffset + last <= left ? room(cb, each * pictures, &mine, &at) : NULL;
        if (!dst) { once(&no_room, "no memory for an upload"); continue; }
        for (u32 p = 0; p < pictures; ++p) {
            TextureJob job = {kind, to, w, h, across, src + r.bufferOffset + p * slice, dst + p * each};
            textures_convert(&job);
        }
        r.bufferOffset = at;
        r.bufferRowLength = r.bufferImageHeight = 0;
        vk.CmdCopyBufferToImage(cb, mine, image, layout, 1, &r);
    }
}

void bc_download(VkCommandBuffer cb, VkImage image, VkImageLayout layout, VkBuffer to, uint32_t n, const VkBufferImageCopy *list)
{
    static int said;
    pthread_mutex_lock(&lock);
    Entry *e = active ? get(&images, KEY(image)) : NULL;
    pthread_mutex_unlock(&lock);
    if (e) once(&said, "reading a PC texture back");
    else vk.CmdCopyImageToBuffer(cb, image, layout, to, n, list);
}

void bc_copy(VkCommandBuffer cb, VkImage a, VkImageLayout al, VkImage b, VkImageLayout bl, uint32_t n, const VkImageCopy *list)
{
    static int said;
    pthread_mutex_lock(&lock);
    Entry *x = active ? get(&images, KEY(a)) : NULL, *y = active ? get(&images, KEY(b)) : NULL;
    int fits = (!x && !y) || (x && y && x->image.to == y->image.to && textures_pixel(x->image.format->kind) == textures_pixel(y->image.format->kind) &&
        (x->image.to == TO_PIXELS || textures_size(x->image.format->kind, TO_ETC2, 4, 4) == textures_size(y->image.format->kind, TO_ETC2, 4, 4)));
    pthread_mutex_unlock(&lock);
    if (fits) vk.CmdCopyImage(cb, a, al, b, bl, n, list);
    else once(&said, "copying between two textures of another kind");
}

// ---- device

void bc_device(VkPhysicalDevice gpu, VkDevice d, PFN_vkGetDeviceProcAddr proc, PFN_vkGetPhysicalDeviceMemoryProperties types)
{
#define F(n) vk.n = (PFN_vk##n)proc(d, "vk" #n);
    CALLS(F)
#undef F
    vk.BindBufferMemory2 = (PFN_vkBindBufferMemory2)proc(d, "vkBindBufferMemory2");
    if (!vk.BindBufferMemory2) vk.BindBufferMemory2 = (PFN_vkBindBufferMemory2)proc(d, "vkBindBufferMemory2KHR");
    types(gpu, &memory);
    device = d;
}
static void empty(Table *t)
{
    for (int i = 0; i < 1024; ++i)
        for (Entry *e = t->slot[i], *next; e; e = next) { next = e->next; free(e); }
    memset(t, 0, sizeof *t);
}
void bc_forget(void)
{
    pthread_mutex_lock(&lock);
    for (Chunk *c = spare, *next; c; c = next) { next = c->next; free(c); }
    spare = NULL;
    spares = 0;
    for (int i = 0; i < 1024; ++i)
        for (Entry *e = commands.slot[i]; e; e = e->next)
            for (Chunk *c = e->commands.used, *next; c; c = next) { next = c->next; free(c); }
    empty(&images); empty(&memories); empty(&buffers); empty(&commands);
    unpacked = 0;
    device = VK_NULL_HANDLE;
    pthread_mutex_unlock(&lock);
}
