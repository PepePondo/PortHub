#include <windows.h>
#include <stdint.h>
extern int __cdecl save(uint32_t *,int,...) __asm__("__setjmp3") __attribute__((returns_twice));
extern void __cdecl jump(uint32_t *,int) __asm__("_longjmp") __attribute__((noreturn));
static uint32_t buffer[16];
__declspec(noinline) static void nested(int value)
{
    jump(buffer,value);
}
void start(void)
{
    volatile int stage=0;
    int result=save(buffer,2,NULL,-1);
    if (!stage) {
        if (result) ExitProcess(1);
        stage=1;
        nested(0);
    }
    if (stage==1) {
        if (result!=1) ExitProcess(2);
        stage=2;
        nested(73);
    }
    if (result!=73) ExitProcess(3);
    ExitProcess(0);
}
