// Sorted, disjoint [base, end) reservations. The caller holds the VM mutex.
// A level load can have tens of thousands live. Keep ordinary inserts and
// releases local to a block instead of shifting the entire tail under lock.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint64_t base, end; } region;
enum { BLOCK_SIZE_REGIONS = 128 };
typedef struct {
    size_t used;
    region items[BLOCK_SIZE_REGIONS];
} region_block;
typedef struct {
    region_block **blocks;
    size_t count, capacity;
} reservations;

// First end above addr, or the slot just past the last region.
static size_t locate(const reservations *map, uint64_t addr, size_t *slot)
{
    size_t lo = 0, hi = map->count - 1;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const region_block *b = map->blocks[mid];
        if (b->items[b->used - 1].end <= addr) lo = mid + 1;
        else hi = mid;
    }
    size_t index = lo;
    const region_block *b = map->blocks[index];
    lo = 0;
    hi = b->used;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (b->items[mid].end <= addr) lo = mid + 1;
        else hi = mid;
    }
    *slot = lo;
    return index;
}

static const region *reservation_at(const reservations *map, uint64_t addr)
{
    if (!map->count) return NULL;
    size_t slot;
    const region_block *b = map->blocks[locate(map, addr, &slot)];
    if (slot == b->used || b->items[slot].base > addr) return NULL;
    return &b->items[slot];
}

static int insert_region(reservations *map, region r)
{
    size_t slot = 0;
    size_t i = map->count ? locate(map, r.base, &slot) : 0;
    region_block *b = map->count ? map->blocks[i] : NULL;
    if (!b || b->used == BLOCK_SIZE_REGIONS) {
        if (map->count == map->capacity) {
            size_t next = map->capacity ? map->capacity * 2 : 8;
            region_block **p = realloc(map->blocks, next * sizeof *p);
            if (!p) return 0;
            map->blocks = p;
            map->capacity = next;
        }
        region_block *fresh = malloc(sizeof *fresh);
        if (!fresh) return 0;
        size_t at = b ? i + 1 : 0;
        memmove(map->blocks + at + 1, map->blocks + at, (map->count - at) * sizeof *map->blocks);
        map->blocks[at] = fresh;
        ++map->count;
        if (b) {
            b->used = fresh->used = BLOCK_SIZE_REGIONS / 2;
            memcpy(fresh->items, b->items + b->used, fresh->used * sizeof r);
            if (slot >= b->used) { slot -= b->used; b = fresh; }
        } else {
            b = fresh;
            b->used = 0;
        }
    }
    memmove(b->items + slot + 1, b->items + slot, (b->used - slot) * sizeof r);
    b->items[slot] = r;
    ++b->used;
    return 1;
}

// Only called after a successful unmap of a known reservation.
static void erase_region(reservations *map, uint64_t base)
{
    size_t slot;
    size_t i = locate(map, base, &slot);
    region_block *b = map->blocks[i];
    --b->used;
    memmove(b->items + slot, b->items + slot + 1, (b->used - slot) * sizeof(region));
    if (b->used) {
        // Leave room for churn after merging two sparse neighbors.
        if (b->used >= BLOCK_SIZE_REGIONS / 4 || map->count == 1) return;
        if (i + 1 == map->count) --i;
        region_block *left = map->blocks[i];
        b = map->blocks[++i];
        if (left->used + b->used > BLOCK_SIZE_REGIONS * 3 / 4) return;
        memcpy(left->items + left->used, b->items, b->used * sizeof(region));
        left->used += b->used;
    }
    free(b);
    --map->count;
    memmove(map->blocks + i, map->blocks + i + 1, (map->count - i) * sizeof *map->blocks);
}
