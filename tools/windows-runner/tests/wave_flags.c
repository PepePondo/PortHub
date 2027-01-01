#include <assert.h>
#include "../src/wave32.h"

int main(void)
{
    int16_t pcm[]={INT16_MIN,INT16_MAX,1000,-1000},out[4];
    wave_scale32(out,(const uint8_t *)pcm,2,4,0x0000ffffu);
    assert(out[0]==INT16_MIN && !out[1] && out[2]==1000 && !out[3]);
    wave_scale32(out,(const uint8_t *)pcm,2,4,0xffff0000u);
    assert(!out[0] && out[1]==INT16_MAX && !out[2] && out[3]==-1000);
    wave_scale32(out,(const uint8_t *)pcm,4,2,0x8000);
    assert(out[0]==-16384 && out[1]==16383 && out[2]==500 && out[3]==-500);
    assert(pcm[0]==INT16_MIN && pcm[1]==INT16_MAX);
    wave_header32 h = {.data=0x10000, .length=24000, .user=42};
    assert(wave_accept(&h, 2) == UNPREPARED32);
    h.flags = PREPARED32;
    assert(!wave_accept(&h, 2));
    assert(wave_accept(&h, 2) == STILL_PLAYING32);
    wave_finish(&h);
    assert(h.user == 42 && h.flags == (PREPARED32 | DONE32));
    assert(!wave_accept(&h, 2) && !(h.flags & DONE32));
    wave_finish(&h);
    h.length = 3;
    assert(wave_accept(&h, 2) == INVALID32);
    h.length = UINT32_MAX - 1;
    assert(wave_accept(&h, 2) == INVALID32);
    wave_queue32 q = {.first=WAVE_LIMIT-1};
    wave_header32 buffers[3] = {0};
    for (unsigned i=0; i<3; ++i) {
        buffers[i].flags = PREPARED32 | QUEUED32;
        wave_append(&q,&buffers[i]);
    }
    assert(wave_pending(&q)==buffers);
    wave_submitted(&q,500);
    assert(wave_pending(&q)==buffers+1);
    wave_submitted(&q,1000);
    wave_retire(&q,499,0);
    assert(q.count==3 && q.submitted==2 && wave_pending(&q)==buffers+2);
    wave_retire(&q,500,0);
    assert(q.count==2 && (buffers[0].flags & DONE32) && (buffers[1].flags & QUEUED32));
    wave_retire(&q,2000,0);
    assert(q.count==1 && wave_pending(&q)==buffers+2 && (buffers[2].flags & QUEUED32));
    wave_retire(&q,0,1);
    assert(!q.count && !q.submitted && !wave_pending(&q) && (buffers[2].flags & DONE32));
    return 0;
}
