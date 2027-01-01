// No Android, game files or host mappings required.
#include "src/reservations.h"
#include <assert.h>
#include <stdio.h>

enum { SLOTS = 32768 };
static unsigned char present[SLOTS];

static region span_for(size_t slot)
{
    uint64_t base = UINT64_C(0x100000000) + slot * 65536;
    return (region){base, base + (slot % 2 ? 4096 : 65536)};
}

static void verify(const reservations *map)
{
    size_t total = 0;
    for (size_t i = 0; i < map->count; ++i) {
        const region_block *b = map->blocks[i];
        assert(b->used && b->used <= BLOCK_SIZE_REGIONS);
        total += b->used;
    }
    for (size_t i = 0; i < SLOTS; ++i) {
        region r = span_for(i);
        const region *first = reservation_at(map, r.base);
        assert(!!first == present[i]);
        assert(reservation_at(map, r.end - 1) == first);
        if (first) {
            assert(first->base == r.base && first->end == r.end);
            --total;
        }
        if (i % 2) assert(!reservation_at(map, r.end));
    }
    assert(!total && !reservation_at(map, 0) && !reservation_at(map, UINT64_MAX));
}

int main(void)
{
    reservations map = {0};
    verify(&map);
    for (size_t i = SLOTS; i--;) {
        assert(insert_region(&map, span_for(i)));
        present[i] = 1;
    }
    verify(&map);
    // Odd strides visit every slot once. Punch holes, refill in a different
    // order, then release all reservations across block boundaries.
    for (size_t pass = 0; pass < 3; ++pass) {
        for (size_t n = 0; n < SLOTS; ++n) {
            size_t i = n * (997 + 2 * pass) % SLOTS;
            if (pass != 2 && i % 7 == 0) continue;
            if (pass == 1) assert(insert_region(&map, span_for(i)));
            else erase_region(&map, span_for(i).base);
            present[i] = pass == 1;
        }
        verify(&map);
    }
    assert(!map.count);
    free(map.blocks);
    puts("Windows reservation index OK");
}
