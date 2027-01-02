#include <windows.h>
#include <stdint.h>
// The build host can deny global atom access. Compare the guest's
// process-local semantics to the Windows local table in the host run.
#ifdef LOCAL_REFERENCE
#define GlobalAddAtomA AddAtomA
#define GlobalDeleteAtom DeleteAtom
#define GlobalGetAtomNameA GetAtomNameA
#endif
#ifdef HOST_BASIC
void set_last_error(uint32_t e) { SetLastError(e); }
uint32_t guest32_heap(const char *name,const uint32_t *a)
{
    (void)name;
    return (uintptr_t)LocalAlloc(a[0],a[1]);
}
#include "../src/basic32.c"
#define FormatMessageA(f,s,id,l,d,n,v) B(FormatMessageA,f,P(s),id,l,P(d),n,P(v))
#define B(n,...) guest32_basic(#n,(uint32_t[]){__VA_ARGS__})
#define P(x) ((uintptr_t)(x))
#define lstrlenA(s) B(lstrlenA,P(s))
#define lstrcpyA(d,s) ((char *)B(lstrcpyA,P(d),P(s)))
#define lstrcpynA(d,s,n) ((char *)B(lstrcpynA,P(d),P(s),n))
#define lstrcatA(d,s) ((char *)B(lstrcatA,P(d),P(s)))
#define lstrcmpA(x,y) ((int)B(lstrcmpA,P(x),P(y)))
#define lstrcmpiA(x,y) ((int)B(lstrcmpiA,P(x),P(y)))
#define MulDiv(a,b,c) ((int)B(MulDiv,a,b,c))
#define GlobalAddAtomA(s) B(GlobalAddAtomA,P(s))
#define GlobalDeleteAtom(t) B(GlobalDeleteAtom,t)
#define GlobalGetAtomNameA(t,s,n) B(GlobalGetAtomNameA,t,P(s),n)
int main(void)
#else
void start(void)
#endif
{
    char text[40];
    text[4]='!';
    if (lstrcpynA(text,"hello",4)!=text || text[3] || text[4]!='!' ||
        lstrcatA(text,"lo")!=text || lstrlenA(text)!=5 || lstrcmpA(text,"hello") ||
        lstrcmpiA(text,"HELLO") || lstrcpyA(text,"abc")!=text || lstrcmpA(text,"abd")>=0)
        ExitProcess(1);
    if (MulDiv(-7,3,2)!=-11 || MulDiv(-7,3,-2)!=11 || MulDiv(1,1,0)!=-1 ||
        MulDiv(INT32_MAX,2,1)!=-1 || MulDiv(65536,65536,4)!=1073741824) ExitProcess(2);
    ATOM first=GlobalAddAtomA("PortHubTestAtom_32");
    ATOM second=GlobalAddAtomA("porthubtestatom_32");
    int ok=first>=0xc000 && first==second;
    if (first) GlobalDeleteAtom(first);
    ok=ok && GlobalGetAtomNameA(second,text,sizeof text)==18 && !lstrcmpiA(text,"PortHubTestAtom_32");
    if (second) GlobalDeleteAtom(second);
    if (!ok || GlobalAddAtomA("#23")!=23 || GlobalGetAtomNameA(23,text,sizeof text)!=3 ||
        lstrcmpA(text,"#23")) ExitProcess(3);
    struct { char *msg; DWORD guard; } result={NULL,456};
    DWORD flags=FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS;
    if (!FormatMessageA(flags|FORMAT_MESSAGE_ALLOCATE_BUFFER,NULL,5,0,(char *)&result.msg,0,NULL) ||
        !result.msg || result.guard!=456 || LocalFree(result.msg)) ExitProcess(4);
    if (FormatMessageA(FORMAT_MESSAGE_FROM_STRING,"abc",0,0,text,3,NULL) ||
        GetLastError()!=ERROR_INSUFFICIENT_BUFFER ||
        FormatMessageA(FORMAT_MESSAGE_FROM_STRING,"abc",0,0,text,4,NULL)!=3 ||
        lstrcmpA(text,"abc")) ExitProcess(5);
    ExitProcess(0);
}
