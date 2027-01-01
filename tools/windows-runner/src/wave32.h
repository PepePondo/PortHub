#pragma once
#include <stdint.h>

// WAVEHDR contains four pointer-sized fields. Preserve the guest layout.
typedef struct {
    uint32_t data, length, recorded, user, flags, loops, next, reserved;
} wave_header32;
_Static_assert(sizeof(wave_header32) == 32, "i386 WAVEHDR");
enum { DONE32=1, PREPARED32=2, BEGIN32=4, END32=8, QUEUED32=16 };
enum { INVALID32=11, STILL_PLAYING32=33, UNPREPARED32=34 };

static inline int wave_accept(wave_header32 *h, unsigned block)
{
    if (!h || !block || !h->length || !h->data || h->length % block ||
        h->length > UINT32_MAX - h->data || h->flags & (BEGIN32 | END32))
        return INVALID32;
    if (!(h->flags & PREPARED32)) return UNPREPARED32;
    if (h->flags & QUEUED32) return STILL_PLAYING32;
    h->flags = (h->flags & ~DONE32) | QUEUED32;
    return 0;
}
static inline void wave_finish(wave_header32 *h)
{
    __atomic_store_n(&h->flags, (h->flags & ~QUEUED32) | DONE32, __ATOMIC_RELEASE);
}
