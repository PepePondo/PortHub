#include <windows.h>
#include <dde.h>
#include <stdint.h>
#ifdef HOST_DDE
#include <string.h>
#include <pthread.h>
#include "../src/dde32.inc"
#define D(fn,...) dde_request32(#fn,(uint32_t[]){__VA_ARGS__})
#define PackDDElParam(m,l,h) D(PackDDElParam,m,l,h)
#define UnpackDDElParam(m,p,l,h) D(UnpackDDElParam,m,p,(uintptr_t)l,(uintptr_t)h)
#define ReuseDDElParam(p,m,n,l,h) D(ReuseDDElParam,p,m,n,l,h)
#define FreeDDElParam(m,p) D(FreeDDElParam,m,p)
int main(void)
#else
void start(void)
#endif
{
    UINT_PTR lo,hi;
    for (int i=0;i<256;i++) {
        LPARAM p=PackDDElParam(WM_DDE_DATA,0x12345678,77);
        if (!p || !UnpackDDElParam(WM_DDE_DATA,p,&lo,&hi) || lo!=0x12345678 || hi!=77)
            ExitProcess(1);
        p=ReuseDDElParam(p,WM_DDE_DATA,WM_DDE_ACK,7,0x12345678);
        if (!p || !UnpackDDElParam(WM_DDE_ACK,p,&lo,&hi) || lo!=7 || hi!=0x12345678)
            ExitProcess(2);
        if (!FreeDDElParam(WM_DDE_ACK,p)) ExitProcess(3);
#ifdef HOST_DDE
        if (UnpackDDElParam(WM_DDE_ACK,p,&lo,&hi)) ExitProcess(4);
#endif
    }
    LPARAM p=PackDDElParam(WM_DDE_REQUEST,5,6);
    if (!UnpackDDElParam(WM_DDE_REQUEST,p,&lo,&hi) || lo!=5 || hi!=6) ExitProcess(5);
    ExitProcess(0);
}
