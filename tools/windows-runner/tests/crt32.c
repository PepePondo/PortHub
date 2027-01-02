#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
static int __cdecl compare(const void *p,const void *q)
{
    return *(const int *)p-*(const int *)q;
}
#ifdef HOST_TEST
extern uint32_t guest32_crt(const char *,const uint32_t *);
void *guest32_low(uint32_t hint,size_t bytes)
{
    return VirtualAlloc(NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
}
void guest32_unmap(void *p,size_t bytes) { VirtualFree(p,0,MEM_RELEASE); }
void set_last_error(uint32_t e) { SetLastError(e); }
uint32_t guest32_handler(uint32_t fn,const uint32_t *a,unsigned count)
{
    if (fn!=(uintptr_t)compare || count!=2) ExitProcess(10);
    return compare((void *)a[0],(void *)a[1]);
}
#define C(fn,...) guest32_crt(#fn,(uint32_t[]){__VA_ARGS__})
#define P(p) ((uintptr_t)(p))
int main(void)
#else
#define C(fn,...) fn(__VA_ARGS__)
#define P(p) (p)
void start(void)
#endif
{
    C(srand,1);
    if (C(rand)!=41 || C(rand)!=18467) ExitProcess(1);
    int *a=(int *)C(calloc,4,4);
    if (!a || a[3]) ExitProcess(2);
    a[0]=5; a[1]=-1; a[2]=2; a[3]=2;
    a=(int *)C(realloc,P(a),64);
    if (!a) ExitProcess(3);
    C(qsort,P(a),4,4,P(compare));
    if (a[0]!=-1 || a[1]!=2 || a[2]!=2 || a[3]!=5) ExitProcess(4);
    C(free,P(a));
    char b[40];
    if (!C(_ultoa,255,P(b),16) || C(_stricmp,P(b),P("FF"))) ExitProcess(5);
    if (C(wcstombs,P(b),P(L"test"),40)!=4 || b[3]!='t' || b[4]) ExitProcess(6);
#ifndef HOST_TEST
    extern char *__cdecl temporary(const char *,const char *) __asm__("__tempnam");
    char *path=temporary(".","ph");
    if (!path || GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES) ExitProcess(8);
    free(path);
    double whole;
    int exponent;
    volatile double x=atof("-2.75");
    if (modf(x,&whole)!=-0.75 || whole!=-2 || frexp(x,&exponent)!=-0.6875 ||
        exponent!=2 || floor(x)!=-3 || ceil(x)!=-2 || ldexp(x,2)!=-11) ExitProcess(7);
#endif
    ExitProcess(0);
}
