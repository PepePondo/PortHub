#pragma once
#include <stdint.h>
#include <string.h>

// USER32 and D3D9 share one opaque guest handle. The Win64 monitor
// used internally by DXVK is a native pointer and never crosses the ABI.
enum { PRIMARY_MONITOR32=0x1003 };

static inline int monitor_info32(uint32_t handle,void *dst,int wide,int width,int height)
{
    if (handle!=PRIMARY_MONITOR32 || !dst || width<=0 || height<=0) return 0;
    uint32_t size;
    memcpy(&size,dst,sizeof size);
    const uint32_t extra=wide ? 64 : 32;
    if (size!=40 && size!=40+extra) return 0;
    uint32_t info[]={size,0,0,width,height,0,0,width,height,1};
    memcpy(dst,info,sizeof info);
    if (size>40) {
        static const char device[]="\\\\.\\DISPLAY1";
        uint8_t *out=(uint8_t *)dst+40;
        memset(out,0,extra);
        for (unsigned i=0;i<sizeof device;i++) out[i*(wide ? 2 : 1)]=device[i];
    }
    return 1;
}
