// Resolve a few frequently called imports once, before the first PE load.
// Both direct imports and GetProcAddress use the same bridge wrapper.
#include "shim.h"
#include <sys/mman.h>
#include <unistd.h>

extern bx_import_t hades_crt[];
extern const unsigned char _binary_leaves_bin_start[], _binary_leaves_bin_end[];
void *__real_bx_import_bridge(bx_import_t *);

_Static_assert(offsetof(teb_t, tid) == 0x48 && offsetof(teb_t, last_error) == 0x68 &&
               offsetof(teb_t, tls_slots) == 0x1480 && sizeof(((teb_t *)0)->tls_slots) == 64 * 8,
               "Update leaf_imports.S for the new Windows thread layout");

static struct {
    bx_import_t *table;
    const char *name;
    bx_import_t *entry;
    void *guest;
} leaves[] = {
#define LEAF(table, name) {table, #name, NULL, NULL},
#include "leaf_imports.inc"
#undef LEAF
};
#define COUNT (sizeof leaves / sizeof leaves[0])

// The first two quadwords per import are its offset and native bridge slot.
struct leaf_header { uint64_t offset; void *slow; };
static int ready;

void win_init_leaf_imports(void)
{
    const unsigned char *start = _binary_leaves_bin_start;
    size_t size = (uintptr_t)_binary_leaves_bin_end - (uintptr_t)start;
    size_t page = getpagesize();
    if (size > page || size <= COUNT * sizeof(struct leaf_header)) return;
    unsigned char *code = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (code == MAP_FAILED) return;
    memcpy(code, start, size);
    struct leaf_header *header = (struct leaf_header *)code;
    for (size_t i = 0; i < COUNT; ++i) {
        bx_import_t *im = leaves[i].table;
        while (im->name && strcmp(im->name, leaves[i].name)) ++im;
        if (!im->name || !im->fn || header[i].offset < COUNT * sizeof *header ||
            header[i].offset >= size) goto fallback;
        header[i].slow = __real_bx_import_bridge(im);
        if (!header[i].slow) goto fallback;
        leaves[i].entry = im;
        leaves[i].guest = code + header[i].offset;
    }
    // Only Box64 executes these bytes. The host mapping remains read-only.
    if (mprotect(code, page, PROT_READ)) goto fallback;
    bx_register_code(code, page, PROT_READ | PROT_EXEC);
    ready = 1;
    fprintf(stderr, "[kd] Windows leaf imports active (%zu)\n", COUNT);
    return;

fallback:
    munmap(code, page);
}

void *__wrap_bx_import_bridge(bx_import_t *im)
{
    // Match the actual resolved entry, never an unrelated export of the same name.
    if (ready)
        for (size_t i = 0; i < COUNT; ++i)
            if (im == leaves[i].entry) return leaves[i].guest;
    return __real_bx_import_bridge(im);
}
