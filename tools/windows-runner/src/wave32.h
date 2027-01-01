#pragma once
#include <stdint.h>
#include <string.h>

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

// WinMM packs left and right gain into one DWORD. Only scale copies of
// this guest's PCM samples. A mono stream uses the low word.
static inline void wave_scale32(int16_t *dst,const uint8_t *src,unsigned frames,
                                unsigned block,uint32_t volume)
{
    for (unsigned i=0;i<frames*(block/2);i++) {
        int16_t sample;
        memcpy(&sample,src+2*i,2);
        int gain=block==4 && (i&1) ? volume>>16 : volume&65535;
        dst[i]=(int32_t)sample*gain/65535;
    }
}

// Entries stay owned by the stream until Android consumes their final
// frame. The first submitted headers can drain while later ones are fed.
enum { WAVE_LIMIT = 32 };
typedef struct {
    wave_header32 *headers[WAVE_LIMIT];
    int64_t end[WAVE_LIMIT];
    unsigned first, count, submitted;
} wave_queue32;

static inline void wave_append(wave_queue32 *q, wave_header32 *h)
{
    q->headers[(q->first + q->count++) % WAVE_LIMIT] = h;
}

static inline wave_header32 *wave_pending(wave_queue32 *q)
{
    return q->submitted < q->count ? q->headers[(q->first + q->submitted) % WAVE_LIMIT] : 0;
}

static inline void wave_submitted(wave_queue32 *q, int64_t end)
{
    q->end[(q->first + q->submitted++) % WAVE_LIMIT] = end;
}

static inline void wave_retire(wave_queue32 *q, int64_t played, int failed)
{
    while (q->count && (failed || (q->submitted && played >= q->end[q->first]))) {
        wave_finish(q->headers[q->first]);
        q->first = (q->first + 1) % WAVE_LIMIT;
        --q->count;
        if (q->submitted) --q->submitted;
    }
}
