#include <windows.h>
#include <stdint.h>
#ifdef HOST_ENV
#include <assert.h>
static unsigned mappings;
void set_last_error(uint32_t error) { SetLastError(error); }
void *guest32_low(uint32_t hint,size_t bytes)
{
    void *p=VirtualAlloc(NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (p) ++mappings;
    return p;
}
void guest32_unmap(void *p,size_t bytes)
{
    assert(VirtualFree(p,0,MEM_RELEASE));
    --mappings;
}
extern uint32_t guest32_environment(const char *,const uint32_t *);
#define ENV(n,...) guest32_environment(#n,(uint32_t[]){__VA_ARGS__})
#define SETA(k,v) ENV(SetEnvironmentVariableA,(uintptr_t)k,(uintptr_t)v)
#define SETW(k,v) ENV(SetEnvironmentVariableW,(uintptr_t)k,(uintptr_t)v)
#define GETA(k,b,n) ENV(GetEnvironmentVariableA,(uintptr_t)k,(uintptr_t)b,n)
#define GETW(k,b,n) ENV(GetEnvironmentVariableW,(uintptr_t)k,(uintptr_t)b,n)
#define BLOCKA() ((char *)ENV(GetEnvironmentStrings,0))
#define BLOCKW() ((WCHAR *)ENV(GetEnvironmentStringsW,0))
#define FREEA(p) ENV(FreeEnvironmentStringsA,(uintptr_t)p)
#define FREEW(p) ENV(FreeEnvironmentStringsW,(uintptr_t)p)
int main(void)
#else
#define SETA SetEnvironmentVariableA
#define SETW SetEnvironmentVariableW
#define GETA GetEnvironmentVariableA
#define GETW GetEnvironmentVariableW
#define BLOCKA GetEnvironmentStrings
#define BLOCKW GetEnvironmentStringsW
#define FREEA FreeEnvironmentStringsA
#define FREEW FreeEnvironmentStringsW
void start(void)
#endif
{
    const char *key="PH_FIXTURE_32";
    WCHAR w[12];
    char b[12];
    if (!SETA(key,"old") || GETW(L"ph_fixture_32",NULL,0)!=4) ExitProcess(1);
    if (GETW(L"PH_FIXTURE_32",w,12)!=3 || w[0]!='o' || w[2]!='d' || w[3]) ExitProcess(2);
    char *a=BLOCKA();
    WCHAR *u=BLOCKW();
    if (!a || !u || !SETW(L"PH_FIXTURE_32",L"updated")) ExitProcess(3);
    if (GETA(key,b,2)!=8 || GETA(key,b,12)!=7 || b[0]!='u' || b[6]!='d' || b[7])
        ExitProcess(4);
    const char *expected="PH_FIXTURE_32=old";
    int found=0;
    for (volatile char *s=a;*s;s++) {
        unsigned i=0;
        while (s[i] && s[i]==expected[i]) ++i;
        if (!s[i] && !expected[i]) found|=1;
        while (*s) ++s;
    }
    for (volatile WCHAR *s=u;*s;s++) {
        unsigned i=0;
        while (s[i] && s[i]==(BYTE)expected[i]) ++i;
        if (!s[i] && !expected[i]) found|=2;
        while (*s) ++s;
    }
    if (found!=3 || !FREEA(a) || !FREEW(u)) ExitProcess(5);
    if (!SETA(key,NULL) || GETA(key,b,12) || GetLastError()!=ERROR_ENVVAR_NOT_FOUND)
        ExitProcess(6);
#ifdef HOST_ENV
    assert(!mappings && !FREEW(u));
    assert(!GETA("PATH",b,12));
    assert(SETW(L"UTF",L"\x20ac") && GETA("utf",b,12)==3 && (BYTE)b[0]==0xe2);
#endif
    ExitProcess(0);
}
