// dynamic_cast for MSVC x64 images. The class layout comes from the guest's
// own type information; Android's C++ runtime uses a different format.
#include "msvc_rtti.h"
#include <string.h>

uintptr_t seh_image_base(uintptr_t pc); // Zero outside every loaded guest image.

// All addresses below are relative to the image that holds the vftable.
typedef struct { uint32_t signature, offset, cd_offset, type, hierarchy, self; } locator;
typedef struct { uint32_t signature, attributes, count, bases; } hierarchy;
typedef struct {
    uint32_t type, contained;
    int32_t member, vbtable, vbase; // Where the base sits in the complete object.
    uint32_t attributes, hierarchy;
} base_class;
enum { NOT_VISIBLE = 1, HAS_HIERARCHY = 0x40, MAX_BASES = 1 << 16 };

static const void *at(uintptr_t image, uint32_t rva, size_t size)
{
    uintptr_t p = image + rva;
    return rva && size && seh_image_base(p) == image && seh_image_base(p + size - 1) == image
        ? (const void *)p : NULL;
}

static const uint32_t *base_list(uintptr_t image, uint32_t rva, uint32_t *count)
{
    const hierarchy *h = at(image, rva, sizeof *h);
    if (!h || !h->count || h->count > MAX_BASES) return NULL;
    *count = h->count;
    return at(image, h->bases, (size_t)h->count * sizeof(uint32_t));
}

static int same_type(const void *a, const void *b)
{
    // Each image has its own descriptor for a shared class. Names decide.
    return a == b || (a && b && !strcmp((const char *)a + 16, (const char *)b + 16));
}

static uintptr_t place(uintptr_t object, const base_class *b)
{
    intptr_t offset = 0;
    if (b->vbtable >= 0) {
        uintptr_t table;
        int32_t moved;
        memcpy(&table, (void *)(object + b->vbtable), sizeof table);
        memcpy(&moved, (void *)(table + b->vbase), sizeof moved);
        offset = (intptr_t)b->vbtable + moved;
    }
    return object + offset + b->member;
}

// The slot is where the object's vftable pointer is, as MSVC passes it.
static const locator *find_locator(const void *slot, uintptr_t *image, uintptr_t *object)
{
    uintptr_t table, p;
    memcpy(&table, slot, sizeof table);
    *image = seh_image_base(table);
    if (!*image || table - *image < sizeof p) return NULL;
    memcpy(&p, (void *)(table - sizeof p), sizeof p);
    if (p < *image || p - *image > UINT32_MAX) return NULL;
    const locator *l = at(*image, (uint32_t)(p - *image), sizeof *l);
    if (!l || l->signature != 1 || l->self != p - *image) return NULL;
    *object = (uintptr_t)slot - l->offset;
    if (l->cd_offset) { // Inside a constructor of a class with virtual bases.
        int32_t moved;
        memcpy(&moved, (void *)((uintptr_t)slot - l->cd_offset), sizeof moved);
        *object -= moved;
    }
    return l;
}

void *kd_cast_to_void(const void *slot)
{
    uintptr_t image, object;
    return slot && find_locator(slot, &image, &object) ? (void *)object : NULL;
}

void *kd_dynamic_cast(const void *slot, int32_t vfptr, const void *source, const void *target)
{
    uintptr_t image = 0, object = 0;
    const locator *l = slot ? find_locator(slot, &image, &object) : NULL;
    uint32_t count = 0;
    const uint32_t *list = l ? base_list(image, l->hierarchy, &count) : NULL;
    if (!list) return NULL;
    uintptr_t from = (uintptr_t)slot - vfptr;
    uintptr_t down = 0, side = 0;
    int many_down = 0, many_side = 0, source_visible = 0, side_visible = 0;
    // Bases are listed depth first: the entries right after a class are the
    // bases it contains.
    for (uint32_t i = 0; i < count; ++i) {
        const base_class *b = at(image, list[i], sizeof *b);
        if (!b || b->contained >= count - i) return NULL;
        const void *type = at(image, b->type, 17);
        int visible = !(b->attributes & NOT_VISIBLE);
        if (visible && same_type(type, source) && place(object, b) == from) source_visible = 1;
        if (!same_type(type, target)) continue;
        uintptr_t found = place(object, b);
        if (side && side != found) many_side = 1;
        side = found;
        side_visible |= visible;
        // A downcast: the source is a public base of this very target.
        uint32_t inner_count = 0;
        const uint32_t *inner = b->attributes & HAS_HIERARCHY
            ? base_list(image, b->hierarchy, &inner_count) : NULL;
        for (uint32_t j = 1; j <= b->contained; ++j) {
            const base_class *c = at(image, list[i + j], sizeof *c);
            if (!c) return NULL;
            if (!same_type(at(image, c->type, 17), source) || place(object, c) != from) continue;
            // Visibility from the target, not from the complete object.
            const base_class *own = inner && j < inner_count ? at(image, inner[j], sizeof *own) : c;
            if (!own || own->attributes & NOT_VISIBLE) continue;
            if (down && down != found) many_down = 1;
            down = found;
        }
    }
    if (down && !many_down) return (void *)down;
    // Otherwise both have to be public, and the target the only one.
    return source_visible && side_visible && !many_side ? (void *)side : NULL;
}
