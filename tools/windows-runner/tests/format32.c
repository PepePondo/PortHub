#include <windows.h>
#include <stdint.h>
#include <string.h>
#ifdef HOST_FORMAT
#include "../src/format32.inc"
#define CharUpperA(x) ((char *)upper32((uintptr_t)(x)))
int main(void)
#else
void start(void)
#endif
{
    static char result[1024],key[]="Menu";
    const char *fmt="%s:%04X %d %u %% %.3s";
    const char *expected="Menu:002A -17 4000000000 % End";
#ifdef HOST_FORMAT
    uint32_t args[]={(uintptr_t)key,42,-17,4000000000u,(uintptr_t)"Ending"};
    if (format32(result,fmt,args,4) || result[0]) ExitProcess(4);
    unsigned count=format32(result,fmt,args,5);
#else
    unsigned count=wsprintfA(result,fmt,key,42,-17,4000000000u,"Ending");
#endif
    for (unsigned i=0;;i++) {
        if (expected[i]!=result[i]) ExitProcess(1);
        if (!expected[i]) { if (count!=i) ExitProcess(2); break; }
    }
    if (CharUpperA(key)!=key || key[1]!='E' || key[3]!='U' ||
        CharUpperA((char *)'a')!=(char *)'A') ExitProcess(3);
    ExitProcess(0);
}
