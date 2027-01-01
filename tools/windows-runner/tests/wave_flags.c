#include <assert.h>
#include "../src/wave32.h"

int main(void)
{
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
    return 0;
}
