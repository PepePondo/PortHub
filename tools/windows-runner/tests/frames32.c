// Exercise the actual scope walker on synthetic, low Windows allocations.
#include <windows.h>
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t word;
typedef struct { word eax,ebp,esp,eip; uintptr_t segs_offs[1]; } x64emu_t;
typedef struct { word record[20]; } exception32;
static x64emu_t cpu;
static word page[1024],calls;
static unsigned char *stack=(void *)page;
static struct scope { void *outer; } scope,*current_scope=&scope;
#define STACK_SIZE sizeof(page)
#define LOW(x) ((uintptr_t)(x))
#define bx_current_emu() (&cpu)
#define R_EBP emu->ebp
#define R_EAX emu->eax
#define R_ESP emu->esp
#define R_RSP emu->esp
#define R_RBP emu->ebp
#define R_RIP emu->eip
#define _FS 0
#define UNWINDING 2
#define EXIT_UNWIND 4
#define PROT_EXEC 4
#define getProtection(fn) ((fn)<10 ? 4 : 0)
#define transferring32() 0
#define capture32(...) ((exception32 *)page)
#define reachable(h,...) ((void)(h),0)
#define walk_frames(...) 0
#define restore32(e,c) ((void)(c))
#define transfer32(...) ((void)0)
#define bad_jump32() abort()
static word guest32_memory(const char *op,const word *a)
{
    return a[0]<LOW(page) || a[0]>LOW(page)+sizeof page-a[1];
}
static word guest32_handler(word fn,const word *a,unsigned n)
{
    calls=calls*10+fn;
    return fn==3 ? -1 : 0;
}
#include "../src/frames32.inc"
int main(void)
{
    word *f=page+700,*table=page+200,*info=page+300;
    word a[]={LOW(page),LOW(f),LOW(page+400),0};
    cpu.esp=LOW(page+650);
    cpu.ebp=47;
    f[2]=LOW(table); f[3]=1;
    table[0]=UINT32_MAX; table[1]=3; table[2]=8;
    table[3]=0; table[4]=0; table[5]=2;
    assert(guest32_frames("_except_handler3",a)==0 && calls==3 && cpu.ebp==47);
    page[1]=2;
    assert(guest32_frames("_except_handler3",a)==1 && calls==32 && f[3]==UINT32_MAX);
    cpu.eax=LOW(info);
    info[0]=0x19930520; info[1]=2; info[2]=LOW(table);
    table[0]=UINT32_MAX; table[1]=4; table[2]=0; table[3]=5;
    f[2]=1;
    assert(guest32_frames("__CxxFrameHandler",a)==1 && calls==3254 && f[2]==UINT32_MAX);
    table[2]=1;
    f[2]=1;
    assert(!cleanup32(f+2,LOW(table),UINT32_MAX,0,1) && calls==3254);
    return 0;
}
