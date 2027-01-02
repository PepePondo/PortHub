// cdecl doubles occupy two stack words. Compiler _CI intrinsics instead
// consume ST(0), or ST(1) and ST(0) for the binary functions.
#include <math.h>
#ifndef HOST_TEST
#include "emu/x87emu_private.h"
#endif
static uint32_t fp_flags32(unsigned bits)
{
    static const uint32_t map[]={16,0x80000,8,4,2,1};
    unsigned result=0;
    for (unsigned i=0;i<6;i++) if (bits&(1<<i)) result|=map[i];
    return result;
}

static uint32_t control32(uint16_t *cw,uint32_t value,uint32_t mask)
{
    unsigned bits=*cw;
    for (unsigned i=0;i<6;i++) {
        unsigned flag=fp_flags32(1<<i);
        if (i!=1 && (mask&flag)) bits=(bits&~(1<<i))|((value&flag) ? 1<<i : 0);
    }
    if (mask&0x300) bits=(bits&~0xc00)|((value&0x300)<<2);
    if (mask&0x30000) {
        unsigned p=value&0x30000;
        bits=(bits&~0x300)|(p==0x20000 ? 0 : p==0x10000 ? 0x200 : 0x300);
    }
    *cw=bits;
    unsigned pc=bits&0x300;
    return fp_flags32(bits)|((bits&0xc00)>>2)|(pc==0 ? 0x20000 : pc==0x200 ? 0x10000 : 0);
}

uint32_t guest32_math(const char *op,const uint32_t *a)
{
    x64emu_t *emu=bx_current_emu();
    if (!strcmp(op,"_controlfp")) return control32(&emu->cw.x16,a[0],a[1]);
    if (!strcmp(op,"_clearfp")) {
        unsigned flags=fp_flags32(emu->sw.x16);
        emu->sw.x16&=~0x80ff;
        return flags;
    }
    double v;
    if (!strncmp(op,"_CI",3)) {
        v=ST0.d;
        if (!strcmp(op,"_CIpow") || !strcmp(op,"_CIfmod")) {
            fpu_do_pop(emu);
            v=op[3]=='p' ? pow(ST0.d,v) : fmod(ST0.d,v);
        } else if (!strcmp(op,"_CIcosh")) v=cosh(v);
        else if (!strcmp(op,"_CIsinh")) v=sinh(v);
        else if (!strcmp(op,"_CItanh")) v=tanh(v);
        else if (!strcmp(op,"_CIacos")) v=acos(v);
        else if (!strcmp(op,"_CIasin")) v=asin(v);
        else if (!strcmp(op,"_CIexp")) v=exp(v);
        else v=sqrt(v);
    } else {
        if (!strcmp(op,"atof")) v=strtod((char *)(uintptr_t)a[0],NULL);
        else {
            memcpy(&v,a,8);
            if (!strcmp(op,"_isnan")) return isnan(v)!=0;
            if (!strcmp(op,"_finite")) return isfinite(v)!=0;
            if (!strcmp(op,"_fpclass")) {
                int negative=signbit(v);
                switch (fpclassify(v)) {
                    case FP_NAN: return a[1]&0x80000 ? 2 : 1;
                    case FP_INFINITE: return negative ? 4 : 512;
                    case FP_ZERO: return negative ? 32 : 64;
                    case FP_SUBNORMAL: return negative ? 16 : 128;
                    default: return negative ? 8 : 256;
                }
            }
            if (!strcmp(op,"floor")) v=floor(v);
            else if (!strcmp(op,"ceil")) v=ceil(v);
            else if (!strcmp(op,"ldexp")) v=ldexp(v,(int32_t)a[2]);
            else if (!strcmp(op,"frexp")) v=frexp(v,(int *)(uintptr_t)a[2]);
            else v=modf(v,(double *)(uintptr_t)a[2]);
        }
        fpu_do_push(emu);
    }
    fpu_ld80_clear(emu,0);
    ST0.d=v;
    return 0;
}
