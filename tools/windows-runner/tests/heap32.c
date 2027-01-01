// Same sequence against the Windows heap and the runner's PE32 adapter.
#include <windows.h>
#include <shellapi.h>
#include <stdint.h>
#include <stddef.h>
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
#define VALID(h,p) H(HeapValidate,h,0,p)
#define WALK(h,e) H(HeapWalk,h,(uintptr_t)e)
#define COMPACT(h) H(HeapCompact,h,0)
#define PROCESS H(GetProcessHeap,0)
#define CREATE(n) H(HeapCreate,0,0,n)
#define DESTROY(h) H(HeapDestroy,h)
#define ALLOC(h,f,n) H(HeapAlloc,h,f,n)
#define RESIZE(h,f,p,n) H(HeapReAlloc,h,f,p,n)
#define SIZE(h,p) H(HeapSize,h,0,p)
#define FREE(h,p) H(HeapFree,h,0,p)
int main(void)
#else
#define VALID(h,p) HeapValidate((HANDLE)h,0,(void *)p)
#define WALK(h,e) HeapWalk((HANDLE)h,e)
#define COMPACT(h) HeapCompact((HANDLE)h,0)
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
    _Static_assert(sizeof(PROCESS_HEAP_ENTRY)==28 && offsetof(PROCESS_HEAP_ENTRY,wFlags)==10,
        "i386 heap layout");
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
    if (!VALID(h,0) || !VALID(h,q)) ExitProcess(10);
    DWORD zero=ALLOC(h,0,0);
    if (!zero || SIZE(h,zero)!=0 || !VALID(h,zero)) ExitProcess(13);
    PROCESS_HEAP_ENTRY entry={0};
    unsigned seen=0;
    while (WALK(h,&entry)) {
        if (!(entry.wFlags&PROCESS_HEAP_ENTRY_BUSY)) continue;
        if ((DWORD)entry.lpData==zero && !entry.cbData) seen|=4;
        if ((DWORD)entry.lpData==q && entry.cbData>=131072) seen|=1;
        if ((DWORD)entry.lpData==guard && entry.cbData>=80) seen|=2;
    }
    if (GetLastError()!=ERROR_NO_MORE_ITEMS || seen!=7) ExitProcess(11);
    if (!FREE(h,zero)) ExitProcess(14);
    if (!FREE(h,q) || !FREE(h,guard)) ExitProcess(6);
    DWORD slots[512];
    for (unsigned i=0;i<512;i++) {
        slots[i]=ALLOC(h,0,8+i);
        if (!slots[i]) ExitProcess(7);
        *(volatile DWORD *)slots[i]=i;
    }
    for (int i=511;i>=0;i--)
        if (*(volatile DWORD *)slots[i]!=(DWORD)i || !FREE(h,slots[i])) ExitProcess(8);
    COMPACT(h);
    if (!VALID(h,0)) ExitProcess(12);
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
    assert(VALID(h,0) && !VALID(h,p+1) && COMPACT(h)==0);
    assert(DESTROY(h) && !mappings && !ALLOC(h,0,8));
#endif
#ifdef HOST_HEAP
#define BA(fn,first,...) H(fn,(DWORD)(first),##__VA_ARGS__)
#else
#define BA(fn,...) ((DWORD)fn(__VA_ARGS__))
#endif
    DWORD fixed=BA(LocalAlloc,LPTR,32);
    if (!fixed || *(volatile DWORD *)fixed || BA(LocalSize,(HANDLE)fixed)<32) ExitProcess(15);
    *(volatile DWORD *)fixed=42;
    DWORD expanded=BA(LocalReAlloc,(HANDLE)fixed,128,LMEM_MOVEABLE|LMEM_ZEROINIT);
    if (!expanded || *(volatile DWORD *)expanded!=42 || BA(LocalFree,(HANDLE)expanded)) ExitProcess(16);
    DWORD block=BA(GlobalAlloc,GHND,32),ptr=BA(GlobalLock,(HANDLE)block);
    if (!ptr || *(volatile DWORD *)ptr || BA(GlobalHandle,(HANDLE)ptr)!=block ||
        BA(GlobalLock,(HANDLE)block)!=ptr || (BA(GlobalFlags,(HANDLE)block)&255)!=2) ExitProcess(17);
    *(volatile DWORD *)ptr=81;
    if (!BA(GlobalUnlock,(HANDLE)block) || BA(GlobalUnlock,(HANDLE)block) || GetLastError()) ExitProcess(18);
    if (BA(GlobalReAlloc,(HANDLE)block,4096,GHND)!=block) ExitProcess(19);
    ptr=BA(GlobalLock,(HANDLE)block);
    if (!ptr || *(volatile DWORD *)ptr!=81 || *(volatile DWORD *)(ptr+4092) ||
        BA(GlobalUnlock,(HANDLE)block) || BA(GlobalFree,(HANDLE)block)) ExitProcess(20);
    DWORD discarded=BA(GlobalAlloc,GMEM_MOVEABLE,0);
    if (!discarded || !(BA(GlobalFlags,(HANDLE)discarded)&GMEM_DISCARDED) ||
        BA(GlobalLock,(HANDLE)discarded) || BA(GlobalFree,(HANDLE)discarded)) ExitProcess(21);
#ifdef HOST_HEAP
#define QUERY_DROP(d,b) BA(DragQueryFileA,d,1,(DWORD)b,6)
#else
#define QUERY_DROP(d,b) DragQueryFileA(d,1,b,6)
#endif
    for (unsigned wide=0;wide<=1;wide++) {
        HDROP drop=(HDROP)BA(GlobalAlloc,GHND,48);
        DWORD *data=(DWORD *)BA(GlobalLock,drop);
        if (!data) ExitProcess(22);
        data[0]=20;
        data[4]=wide;
        for (unsigned i=0;i<6;i++) ((char *)data)[20+(i<<wide)]="a\0test"[i];
        BA(GlobalUnlock,drop);
        char buf[6];
        if (BA(DragQueryFileA,drop,~0u,0,0)!=2 || BA(DragQueryFileA,drop,1,0,0)!=4 ||
            QUERY_DROP(drop,buf)!=4 || buf[0]!='t' || buf[4]) ExitProcess(23);
#ifdef HOST_HEAP
        BA(DragFinish,drop);
#else
        DragFinish(drop);
#endif
    }
    ExitProcess(0);
}
