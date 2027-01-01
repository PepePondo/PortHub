// Resolve by name to exercise the import gates instead of compiler intrinsics.
#include <windows.h>
#include <stdint.h>
#ifdef HOST_STARTUP
extern uint32_t guest32_startup(const char *,const uint32_t *);
void set_last_error(uint32_t e) { SetLastError(e); }
#define CALL(n,...) guest32_startup(n,(uint32_t[]){__VA_ARGS__})
#define INC(p) CALL("InterlockedIncrement",(uintptr_t)p)
#define DEC(p) CALL("InterlockedDecrement",(uintptr_t)p)
#define SWAP(p,x) CALL("InterlockedExchange",(uintptr_t)p,x)
#define ADD(p,x) CALL("InterlockedExchangeAdd",(uintptr_t)p,x)
#define CAS(p,x,y) CALL("InterlockedCompareExchange",(uintptr_t)p,x,y)
#define VERSION_A(p) CALL("GetVersionExA",(uintptr_t)p)
#define VERSION_W(p) CALL("GetVersionExW",(uintptr_t)p)
int main(void)
#else
typedef LONG (WINAPI *unary)(volatile LONG *);
typedef LONG (WINAPI *binary)(volatile LONG *,LONG);
typedef LONG (WINAPI *ternary)(volatile LONG *,LONG,LONG);
#define VERSION_A(p) GetVersionExA(p)
#define VERSION_W(p) GetVersionExW((OSVERSIONINFOW *)(p))
void start(void)
#endif
{
#ifndef HOST_STARTUP
    HMODULE k=GetModuleHandleA("kernel32.dll");
    unary INC=(unary)GetProcAddress(k,"InterlockedIncrement");
    unary DEC=(unary)GetProcAddress(k,"InterlockedDecrement");
    binary SWAP=(binary)GetProcAddress(k,"InterlockedExchange");
    binary ADD=(binary)GetProcAddress(k,"InterlockedExchangeAdd");
    ternary CAS=(ternary)GetProcAddress(k,"InterlockedCompareExchange");
    if (!INC || !DEC || !SWAP || !ADD || !CAS) ExitProcess(1);
#endif
    struct { LONG value; DWORD guard; } v={0,0xfacade01};
    if (INC(&v.value)!=1 || DEC(&v.value)!=0 || SWAP(&v.value,7)!=0 ||
        ADD(&v.value,3)!=7 || v.value!=10) ExitProcess(2);
    if (CAS(&v.value,30,9)!=10 || v.value!=10 || CAS(&v.value,30,10)!=10 ||
        v.value!=30 || v.guard!=0xfacade01) ExitProcess(3);
    struct { OSVERSIONINFOA info; DWORD guard; } a;
    struct { OSVERSIONINFOEXW info; DWORD guard; } w;
    a.guard=w.guard=0xcafeaffe;
    a.info.dwOSVersionInfoSize=sizeof a.info;
    w.info.dwOSVersionInfoSize=sizeof w.info;
    if (!VERSION_A(&a.info) || !VERSION_W(&w.info)) ExitProcess(4);
    if (!a.info.dwMajorVersion || a.info.dwMajorVersion!=w.info.dwMajorVersion ||
        a.info.dwBuildNumber!=w.info.dwBuildNumber || !w.info.wProductType ||
        a.guard!=0xcafeaffe || w.guard!=0xcafeaffe) ExitProcess(5);
    ExitProcess(0);
}
