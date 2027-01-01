#pragma once
#include <stdint.h>
#include <string.h>

enum { DX32_SLOTS = 128 };
uint32_t guest32_dx_stop(unsigned slot);
const char *guest32_dx_interface(uint32_t address);

// hDeviceWindow grows from 4 to 8 bytes and requires 8-byte alignment.
// The four bytes before it are padding on x64.
static inline void present9_widen(uint32_t out[16], const uint32_t in[14])
{
    memcpy(out, in, 7 * 4);
    out[7] = 0;
    out[8] = in[7]; out[9] = 0;
    memcpy(out + 10, in + 8, 6 * 4);
}

static inline void present9_narrow(uint32_t out[14], const uint32_t in[16])
{
    memcpy(out, in, 7 * 4);
    out[7] = in[8];
    memcpy(out + 8, in + 10, 6 * 4);
}
