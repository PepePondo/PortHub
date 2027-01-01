// Resolve by name to exercise the import gates instead of compiler intrinsics.
#include <windows.h>
#include <stdint.h>
#ifdef HOST_STARTUP
void *guest32_low(uint32_t hint,size_t bytes) { return NULL; }
void guest32_unmap(void *p,size_t bytes) {}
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
#ifdef HOST_STARTUP
#define CPINFO32(cp,p) CALL("GetCPInfo",cp,(uintptr_t)p)
#define DECODE(cp,f,s,n,d,k) CALL("MultiByteToWideChar",cp,f,(uintptr_t)s,n,(uintptr_t)d,k)
#define ENCODE(cp,f,s,n,d,k,b,u) CALL("WideCharToMultiByte",cp,f,(uintptr_t)s,n,(uintptr_t)d,k,(uintptr_t)b,(uintptr_t)u)
#else
#define CPINFO32 GetCPInfo
#define DECODE MultiByteToWideChar
#define ENCODE WideCharToMultiByte
#endif
    struct { CPINFO info; DWORD guard; } cp;
    cp.guard=0x12345678;
    if (!CPINFO32(CP_UTF8,&cp.info) || cp.info.MaxCharSize!=4 || cp.guard!=0x12345678)
        ExitProcess(6);
    static const char bytes[]="A\0\xc3\xa9\xf0\x9f\x8e\xae";
    WCHAR wide[6];
    char buf[12];
    if (DECODE(CP_UTF8,0,bytes,8,NULL,0)!=5 ||
        DECODE(CP_UTF8,0,bytes,8,wide,6)!=5 || wide[0]!='A' || wide[1] ||
        wide[2]!=0xe9 || wide[3]!=0xd83c || wide[4]!=0xdfae) ExitProcess(7);
    if (ENCODE(CP_UTF8,0,wide,5,NULL,0,NULL,NULL)!=8 ||
        ENCODE(CP_UTF8,0,wide,5,buf,8,NULL,NULL)!=8) ExitProcess(8);
    for (unsigned i=0;i<8;i++) if (buf[i]!=bytes[i]) ExitProcess(9);
    wide[2]=0x4321;
    if (DECODE(CP_UTF8,0,"abc",-1,wide,2) || GetLastError()!=ERROR_INSUFFICIENT_BUFFER ||
        wide[2]!=0x4321) ExitProcess(10);
    if (DECODE(CP_UTF8,MB_ERR_INVALID_CHARS,"\xf0\x9f",2,wide,6) ||
        GetLastError()!=ERROR_NO_UNICODE_TRANSLATION) ExitProcess(11);
    BOOL used=FALSE;
    if (DECODE(1252,0,"\x80",-1,wide,6)!=2 || wide[0]!=0x20ac || wide[1] ||
        ENCODE(1252,WC_NO_BEST_FIT_CHARS,L"\x20ac\x4e2d",-1,buf,12, "!",&used)!=3 ||
        (BYTE)buf[0]!=0x80 || buf[1]!='!' || buf[2] || !used) ExitProcess(12);
    ExitProcess(0);
}
