// x86 code cache regression. The guest function only returns a constant.
#include <windows.h>
typedef unsigned (__cdecl *constant)(void);
void start(void)
{
    HANDLE process = GetCurrentProcess();
    for (int pass=0;pass<2;pass++) {
        DWORD rw = pass ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE;
        volatile BYTE *p = VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,rw);
        if (!p) ExitProcess(1);
        // mov eax, 17 / ret
        p[0]=0xb8; p[1]=17; p[2]=p[3]=p[4]=0; p[5]=0xc3;
        DWORD old;
        if (!pass && (!VirtualProtect((void *)p,6,PAGE_EXECUTE_READ,&old) || old!=rw)) ExitProcess(2);
        if (!FlushInstructionCache(process,(void *)p,6)) ExitProcess(3);
        for (int i=0;i<64;i++) if (((constant)p)()!=17) ExitProcess(4);
        if (!pass && (!VirtualProtect((void *)p,6,rw,&old) || old!=PAGE_EXECUTE_READ)) ExitProcess(5);
        p[1]=42;
        if (!pass && !VirtualProtect((void *)p,6,PAGE_EXECUTE_READ,&old)) ExitProcess(6);
        if (!FlushInstructionCache(process,(void *)p,6) || ((constant)p)()!=42) ExitProcess(7+pass);
        if (!VirtualFree((void *)p,0,MEM_RELEASE)) ExitProcess(9);
    }
    ExitProcess(0);
}
