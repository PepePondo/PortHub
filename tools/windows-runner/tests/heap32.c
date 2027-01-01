// Same sequence against the Windows heap and the runner's PE32 adapter.
#include <windows.h>
#include <stdint.h>
#ifdef HOST_HEAP
#include <stdlib.h>
#include <assert.h>
static unsigned mappings;
void *guest32_low(uint32_t hint,size_t bytes)
{
    void *p=VirtualAlloc(NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (p) ++mappings;
    return p;
}
void guest32_unmap(void *p,size_t size)
{
    assert(VirtualFree(p,0,MEM_RELEASE));
    --mappings;
}
void set_last_error(uint32_t error) { SetLastError(error); }
extern uint32_t guest32_heap(const char *,const uint32_t *);
#define H(fn,...) guest32_heap(#fn,(uint32_t[]){__VA_ARGS__})
#define PROCESS H(GetProcessHeap,0)
#define CREATE(n) H(HeapCreate,0,0,n)
#define DESTROY(h) H(HeapDestroy,h)
#define ALLOC(h,f,n) H(HeapAlloc,h,f,n)
#define RESIZE(h,f,p,n) H(HeapReAlloc,h,f,p,n)
#define SIZE(h,p) H(HeapSize,h,0,p)
#define FREE(h,p) H(HeapFree,h,0,p)
int main(void)
#else
#define PROCESS ((DWORD)GetProcessHeap())
#define CREATE(n) ((DWORD)HeapCreate(0,0,n))
#define DESTROY(h) HeapDestroy((HANDLE)h)
#define ALLOC(h,f,n) ((DWORD)HeapAlloc((HANDLE)h,f,n))
#define RESIZE(h,f,p,n) ((DWORD)HeapReAlloc((HANDLE)h,f,(void *)p,n))
#define SIZE(h,p) HeapSize((HANDLE)h,0,(void *)p)
#define FREE(h,p) HeapFree((HANDLE)h,0,(void *)p)
void start(void)
#endif
{
    DWORD process=PROCESS,h=CREATE(0);
    if (!process || process!=PROCESS || !h || h==process) ExitProcess(1);
    DWORD p=ALLOC(h,HEAP_ZERO_MEMORY,73),guard=ALLOC(h,0,80);
    if (!p || (p&7) || !guard || SIZE(h,p)<73) ExitProcess(2);
    volatile BYTE *b=(void *)p;
    for (unsigned i=0;i<73;i++) {
        if (b[i]) ExitProcess(3);
        b[i]=i+1;
    }
    DWORD q=RESIZE(h,HEAP_ZERO_MEMORY,p,131072);
    if (!q || SIZE(h,q)<131072) ExitProcess(4);
    b=(void *)q;
    for (unsigned i=0;i<131072;i++)
        if (b[i]!=(i<73 ? i+1 : 0)) ExitProcess(5);
    if (!FREE(h,q) || !FREE(h,guard)) ExitProcess(6);
    DWORD slots[512];
    for (unsigned i=0;i<512;i++) {
        slots[i]=ALLOC(h,0,8+i);
        if (!slots[i]) ExitProcess(7);
        *(volatile DWORD *)slots[i]=i;
    }
    for (int i=511;i>=0;i--)
        if (*(volatile DWORD *)slots[i]!=(DWORD)i || !FREE(h,slots[i])) ExitProcess(8);
    if (!DESTROY(h)) ExitProcess(9);
#ifdef HOST_HEAP
    assert(!mappings && !DESTROY(process));
    h=CREATE(65536);
    p=ALLOC(h,0,32); guard=ALLOC(h,0,32);
    assert(p && guard && !FREE(process,p));
    assert(!RESIZE(h,HEAP_REALLOC_IN_PLACE_ONLY,p,128) && SIZE(h,p)==32);
    assert(FREE(h,guard) && RESIZE(h,HEAP_REALLOC_IN_PLACE_ONLY,p,128)==p);
    assert(!RESIZE(h,0,p,65537) && SIZE(h,p)==128);
    assert(FREE(h,p) && !FREE(h,p) && ALLOC(h,0,65536));
    assert(DESTROY(h) && !mappings && !ALLOC(h,0,8));
#endif
    ExitProcess(0);
}
