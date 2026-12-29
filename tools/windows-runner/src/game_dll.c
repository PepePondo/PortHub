// Startup-only guest PE libraries. Pin the images for the process lifetime,
// like DXVK. No host dlopen, PATH search or current directory changes.
#include "game_dll.h"
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

void shim_add_image(uint8_t *base, size_t size, uint32_t tls_rva);

#define MAX_LIBRARIES 32
#define MAX_PATH_BYTES 512
typedef struct {
    char path[MAX_PATH_BYTES], windows_path[sizeof("C:\\Game\\") + MAX_PATH_BYTES];
    const char *name;
    pe_image_t image;
    int skip_threads;
    enum { DECLARED, MAPPING, MAPPED } state;
} library_t;

static library_t libraries[MAX_LIBRARIES], *order[MAX_LIBRARIES];
static int count, mapped, root_fd = -1;
static int attached;

// Serialize DllMain, TLS callbacks and late DXVK registration. Callbacks
// may re-enter the loader, including DisableThreadLibraryCalls.
static pthread_once_t lock_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t loader_lock;
static void init_lock(void)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&loader_lock, &attr);
    pthread_mutexattr_destroy(&attr);
}
void kd_loader_enter(void)
{
    pthread_once(&lock_once, init_lock);
    pthread_mutex_lock(&loader_lock);
}
void kd_loader_leave(void) { pthread_mutex_unlock(&loader_lock); }

static library_t *lookup(const char *name)
{
    if (!count || !name) return NULL;
    for (const char *p = name; *p; ++p)
        if (*p == '/' || *p == '\\') name = p + 1;
    size_t len = strlen(name);
    int has_suffix = len >= 4 && !strcasecmp(name + len - 4, ".dll");
    for (int i = 0; i < count; ++i) {
        const char *dll = libraries[i].name;
        if (!strcasecmp(dll, name) ||
            (!has_suffix && strlen(dll) == len + 4 && !strncasecmp(dll, name, len)))
            return &libraries[i];
    }
    return NULL;
}

static int declare_library(const char *path, size_t len)
{
    if (count == MAX_LIBRARIES || !len || len >= MAX_PATH_BYTES) return -1;
    library_t *lib = &libraries[count];
    memcpy(lib->path, path, len);
    lib->path[len] = 0;
    const char *part = lib->path;
    for (const char *p = part; ; ++p) {
        if (!*p || *p == '/') {
            if (p == part || *part == ' ' || p[-1] == '.' || p[-1] == ' ') return -1;
            if (!*p) break;
            part = p + 1;
        } else if (*p < ' ' || *p > '~' || strchr("\\:|\"<>?*", *p)) return -1;
    }
    size_t n = strlen(part);
    if (n <= 4 || strcasecmp(part + n - 4, ".dll") || lookup(part) || kd_reserved_library(part))
        return -1;
    lib->name = part;
    snprintf(lib->windows_path, sizeof lib->windows_path, "C:\\Game\\%.*s", (int)len, path);
    for (char *p = lib->windows_path; *p; ++p) if (*p == '/') *p = '\\';
    ++count;
    return 0;
}

// Each open is relative to the already opened parent, including the final
// file. A symlink inside the game folder cannot redirect a later component.
static int open_library(const char *path)
{
    char copy[MAX_PATH_BYTES];
    strcpy(copy, path);
    int dir = root_fd;
    char *part = copy;
    for (;;) {
        char *slash = strchr(part, '/');
        if (slash) *slash = 0;
        int fd = openat(dir, part, O_RDONLY | O_CLOEXEC | O_NOFOLLOW |
                                  (slash ? O_DIRECTORY : O_NONBLOCK));
        if (dir != root_fd) close(dir);
        if (fd < 0 || !slash) return fd;
        dir = fd;
        part = slash + 1;
    }
}

static int map_library(library_t *lib)
{
    if (lib->state == MAPPED) return 0;
    if (lib->state == MAPPING) {
        fprintf(stderr, "[pe] cyclic import of %s\n", lib->name);
        return -1;
    }
    lib->state = MAPPING;
    int fd = open_library(lib->path);
    if (fd < 0) { perror(lib->path); return -1; }
    // Binding imports may load dependencies recursively. Finish them first.
    int rc = pe_load_dll(fd, lib->path, &lib->image);
    close(fd);
    if (rc) return -1;
    lib->state = MAPPED;
    order[mapped++] = lib;
    return 0;
}

int kd_libraries_prepare(const char *root, const char *list)
{
    if (!list || !*list) return 0;
    if (count) return -1;
    for (;;) {
        size_t len = strcspn(list, "|");
        if (declare_library(list, len)) {
            fprintf(stderr, "[pe] invalid, reserved or duplicate game DLL path\n");
            return -1;
        }
        if (!list[len]) break;
        list += len + 1;
    }
    root_fd = open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (root_fd < 0) return -1;
    int rc = 0;
    for (int i = 0; !rc && i < count; ++i) rc = map_library(&libraries[i]);
    close(root_fd);
    root_fd = -1;
    return rc;
}

int kd_library_import(const char *dll, const char *name, void **target)
{
    library_t *lib = lookup(dll);
    if (!lib) return 0;
    if (map_library(lib)) return -1;
    *target = pe_export(&lib->image, name);
    if (*target) return 1;
    fprintf(stderr, "[pe] missing game export %s!%s\n", dll, name);
    return -1;
}

int kd_libraries_register(void)
{
    for (int i = 0; i < mapped; ++i) {
        pe_image_t *img = &order[i]->image;
        if (seh_add_image(img)) return -1;
        shim_add_image(img->base, img->size, img->tls_rva);
    }
    return 0;
}

static int notify_image(pe_image_t *img, uint32_t reason)
{
    shim_call_image_callbacks(img->base, reason);
    return !img->entry_rva || (uint32_t)bx_call(img->base + img->entry_rva, 3,
                (uint64_t)img->base, (uint64_t)reason, (uint64_t)0);
}

int kd_libraries_attach(void)
{
    for (int i = 0; i < mapped; ++i) {
        pe_image_t *img = &order[i]->image;
        if (!notify_image(img, 1)) {
            fprintf(stderr, "[pe] %s rejected DLL_PROCESS_ATTACH\n", order[i]->name);
            return -1;
        }
        ++attached;
    }
    return 0;
}

// Called under the loader lock. Unwind dependencies in reverse on detach.
void kd_libraries_thread(uint32_t reason)
{
    for (int i = 0; i < attached; ++i) {
        library_t *lib = order[reason == 2 ? i : attached - 1 - i];
        if (!lib->skip_threads) notify_image(&lib->image, reason);
    }
}

void *kd_library_handle(const char *name)
{
    library_t *lib = lookup(name);
    return lib ? lib->image.base : NULL;
}

void *kd_library_containing(uintptr_t address)
{
    for (int i = 0; i < mapped; ++i) {
        pe_image_t *img = &order[i]->image;
        if (address - (uintptr_t)img->base < img->size) return img->base;
    }
    return NULL;
}

static library_t *by_handle(void *handle)
{
    for (int i = 0; i < mapped; ++i)
        if (order[i]->image.base == handle) return order[i];
    return NULL;
}

int kd_disable_thread_calls(void *handle)
{
    library_t *lib = by_handle(handle);
    if (!lib || lib->image.tls_rva) return 0;
    kd_loader_enter();
    lib->skip_threads = 1;
    kd_loader_leave();
    return 1;
}

const char *kd_library_path(void *handle)
{
    library_t *lib = by_handle(handle);
    return lib ? lib->windows_path : NULL;
}

pe_image_t *kd_library_image(void *handle)
{
    library_t *lib = by_handle(handle);
    return lib ? &lib->image : NULL;
}
