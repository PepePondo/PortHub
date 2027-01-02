#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef HOST_TEST
#include <assert.h>
#include "../src/format32.inc"
#include "../src/scan32.inc"
#define SCAN(s,f,x,y,z) scan32(s,f,(uint32_t[]){(uintptr_t)x,(uintptr_t)y,(uintptr_t)z},3)
int main(void)
{
    assert(upper32('q')=='Q');
#else
// Call the legacy DLL directly to avoid UCRT inline wrappers.
extern int __cdecl legacy_scan(const char *,const char *,...) __asm__("_sscanf");
extern int __cdecl legacy_print(char *,size_t,const char *,va_list) __asm__("__vsnprintf");
extern int __cdecl render(char *,unsigned,const char *,...);
#define SCAN legacy_scan
void start(void)
{
#endif
    int x=0;
    char buf[12],word[6];
    float f;
    if (SCAN(" -5 2.5 hello","%d %f %5s",&x,&f,word)!=3 ||
        x!=-5 || f!=2.5f || word[4]!='o' || word[5]) ExitProcess(1);
    int n;
#ifdef HOST_TEST
    uint32_t args[]={12,(uintptr_t)word};
    n=print32(buf,12,"%02d:%s",args,2);
#else

    n=render(buf,12,"%02d:%s",12,word);
#endif
    if (n!=8 || buf[0]!='1' || buf[3]!='h' || buf[8]) ExitProcess(2);
    buf[4]='!';
#ifdef HOST_TEST
    n=print32(buf,4,"%02d:%s",args,2);
#else
    n=render(buf,4,"%02d:%s",12,word);
#endif
    if (n!=-1 || buf[4]!='!') ExitProcess(3);
    ExitProcess(0);
}
#ifndef HOST_TEST
int __cdecl render(char *dst,unsigned cap,const char *fmt,...)
{
    va_list args;
    va_start(args,fmt);
    int n=legacy_print(dst,cap,fmt,args);
    va_end(args);
    return n;
}
#endif
