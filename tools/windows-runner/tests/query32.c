#include <windows.h>
#include <stdint.h>
#include <stddef.h>

_Static_assert(sizeof(SYSTEM_INFO)==36 && offsetof(SYSTEM_INFO,dwPageSize)==4,"SYSTEM_INFO");
_Static_assert(sizeof(MEMORY_BASIC_INFORMATION)==28 &&
    offsetof(MEMORY_BASIC_INFORMATION,RegionSize)==12,"MEMORY_BASIC_INFORMATION");

#ifdef HOST_QUERY
#include <assert.h>
#include "../src/query32.inc"

int main(void)
{
    for (unsigned page=4096;page<=16384;page*=4) {
        SYSTEM_INFO sys;
        system_info32(&sys,page,64);
        assert(sys.dwNumberOfProcessors==32 && sys.dwActiveProcessorMask==UINT32_MAX);
        assert(sys.wProcessorArchitecture==PROCESSOR_ARCHITECTURE_INTEL && sys.dwPageSize==page);
        region *r=calloc(1,sizeof *r+4);
        assert(r);
        r->base=0x400000;
        r->size=4*page;
        r->initial=4;
        r->flags[0]=r->flags[1]=4;
        r->flags[2]=2;
        MEMORY_BASIC_INFORMATION info;
        assert(!query32(r,r->base,page,&info,sizeof info-1));
        assert(query32(r,r->base+1,page,&info,sizeof info)==sizeof info);
        assert(info.RegionSize==page*2 && info.Protect==PAGE_READWRITE);
        assert(query32(r,r->base+page,page,&info,sizeof info) && info.RegionSize==page);
        assert(query32(r,r->base+2*page,page,&info,sizeof info) && info.Protect==PAGE_READONLY);
        assert(info.AllocationProtect==PAGE_READWRITE && info.Type==MEM_PRIVATE);
        assert(query32(r,r->base+3*page,page,&info,sizeof info) && info.State==MEM_RESERVE);
        assert(query32(r,r->base-page,page,&info,sizeof info) && info.State==MEM_FREE);
        assert(info.RegionSize==page && !info.AllocationBase);
        r->image=1;
        assert(query32(r,r->base,page,&info,sizeof info) && info.Type==MEM_IMAGE);
        assert(!bad_range32(r,0,0,page,1));
        assert(bad_range32(r,0x7ffffff0,64,page,0));
        assert(!bad_range32(r,r->base+page,2*page,page,0));
        assert(bad_range32(r,r->base+2*page-1,2,page,1));
        assert(bad_range32(r,r->base+3*page-1,2,page,0));
        free(r);
    }
    return 0;
}
#else
void start(void)
{
    struct { SYSTEM_INFO sys; DWORD guard; } s;
    s.guard=0xabcdef01;
    GetSystemInfo(&s.sys);
    DWORD page=s.sys.dwPageSize;
    if (s.guard!=0xabcdef01 || page<4096 || !s.sys.dwNumberOfProcessors ||
        s.sys.dwAllocationGranularity!=65536) ExitProcess(1);
    struct { MEMORY_BASIC_INFORMATION m; DWORD guard; } out;
    out.guard=0x12345678;
#define QUERY(p) (VirtualQuery(p,&out.m,sizeof out.m)==sizeof out.m && out.guard==0x12345678)
    if (!QUERY((void *)start) || out.m.Type!=MEM_IMAGE) ExitProcess(2);
    if (!QUERY(&s) || out.m.State!=MEM_COMMIT || out.m.Type!=MEM_PRIVATE) ExitProcess(3);
    BYTE *p=VirtualAlloc(NULL,3*page,MEM_RESERVE,PAGE_READWRITE);
    if (!p || !QUERY(p) || out.m.State!=MEM_RESERVE || out.m.RegionSize!=3*page) ExitProcess(4);
    if (VirtualAlloc(p,2*page,MEM_COMMIT,PAGE_READWRITE)!=p ||
        !QUERY(p+1) || out.m.RegionSize!=2*page || out.m.Protect!=PAGE_READWRITE) ExitProcess(5);
    DWORD old;
    if (!VirtualProtect(p+page,page,PAGE_READONLY,&old) || !QUERY(p) || out.m.RegionSize!=page ||
        !QUERY(p+page) || out.m.AllocationBase!=p || out.m.Protect!=PAGE_READONLY ||
        out.m.AllocationProtect!=PAGE_READWRITE) ExitProcess(6);
    if (IsBadReadPtr(p,page*2) || !IsBadWritePtr(p+page-1,2) ||
        !IsBadReadPtr(p+2*page-1,2) || IsBadCodePtr((FARPROC)(uintptr_t)start)) ExitProcess(8);
    struct { SIZE_T count; DWORD guard; } bytes={0,0x12345678};
    BYTE copy=0;
    p[0]=42;
    if (!ReadProcessMemory(GetCurrentProcess(),p,&copy,1,&bytes.count) ||
        copy!=42 || bytes.count!=1 || bytes.guard!=0x12345678 ||
        ReadProcessMemory(NULL,p,&copy,1,NULL) ||
        ReadProcessMemory(GetCurrentProcess(),p+2*page,&copy,1,NULL)) ExitProcess(10);
    const BYTE *peb;
    __asm__("movl %%fs:0x30,%0":"=r"(peb));
    if (!!IsDebuggerPresent()!=!!peb[2]) ExitProcess(11);
    BYTE *image=(BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS32 *nt=(void *)(image+((IMAGE_DOS_HEADER *)image)->e_lfanew);
    if (GetProcessVersion(0)!=MAKELONG(nt->OptionalHeader.MinorSubsystemVersion,
        nt->OptionalHeader.MajorSubsystemVersion)) ExitProcess(9);
    if (!VirtualFree(p,0,MEM_RELEASE) || !QUERY(p) || out.m.State!=MEM_FREE) ExitProcess(7);
    ExitProcess(0);
}
#endif
