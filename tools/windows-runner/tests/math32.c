#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
typedef struct { struct { uint16_t x16; } cw,sw; unsigned top; struct { double d; } reg[8]; } x64emu_t;
static x64emu_t state;
#define bx_current_emu() (&state)
#define ST0 emu->reg[emu->top]
#define fpu_do_pop(e) ((e)->top++)
#define fpu_do_push(e) ((e)->top--)
#define fpu_ld80_clear(e,i) ((void)0)
#include "../src/math32.inc"
int main(void)
{
    uint32_t a[3]={0};
    x64emu_t *emu=&state;
    emu->top=4;
    ST0.d=3;
    emu->reg[5].d=2;
    guest32_math("_CIpow",a);
    assert(emu->top==5 && ST0.d==8);
    guest32_math("_CIsqrt",a);
    assert(fabs(ST0.d-2.82842712474619)<1e-12);
    double d=-2.75,whole;
    memcpy(a,&d,8);
    a[2]=(uintptr_t)&whole;
    guest32_math("modf",a);
    assert(emu->top==4 && ST0.d==-0.75 && whole==-2);
    assert(guest32_math("_fpclass",a)==8 && emu->top==4);
    int exp;
    a[2]=(uintptr_t)&exp;
    guest32_math("frexp",a);
    assert(ST0.d==-0.6875 && exp==2);
    emu->cw.x16=0x37f;
    assert(control32(&emu->cw.x16,0x10100,0x30300)==0x9011f && emu->cw.x16==0x67f);
    emu->sw.x16=0x2804;
    assert(guest32_math("_clearfp",a)==8 && emu->sw.x16==0x2800);
    return 0;
}
