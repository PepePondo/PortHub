#include <windows.h>
typedef int (*getter)(void);
__declspec(dllimport) int leaf_ready(void);
static getter value;
static DWORD WINAPI worker(void *unused) { return value(); }
void start(void)
{
    if (leaf_ready()!=3) ExitProcess(10+leaf_ready());
    static char cwd[1024];
    DWORD len=GetCurrentDirectoryA(sizeof cwd,cwd);
    if (!len || len>=sizeof cwd || !CreateDirectoryA("dll-working",NULL) ||
        !SetCurrentDirectoryA("dll-working")) ExitProcess(70);
    HMODULE mod=LoadLibraryA("branch32.dll");
    DWORD error=GetLastError();
    if (!SetCurrentDirectoryA(cwd) || !RemoveDirectoryA("dll-working")) ExitProcess(71);
    if (!mod) ExitProcess(1000+error);
    if (GetModuleHandleW(L"BRANCH32.dll")!=mod) ExitProcess(1);
    static char path[512];
    if (!GetModuleFileNameA(mod,path,sizeof path)) ExitProcess(2);
    HMODULE leaf=GetModuleHandleA("leaf32.dll");
    if (!leaf) ExitProcess(3);
    getter ready=(getter)GetProcAddress(mod,"ready");
    getter ordinal=(getter)GetProcAddress(leaf,MAKEINTRESOURCEA(7));
    value=(getter)GetProcAddress(mod,"branch_value");
    if (!ready || !ordinal || !value) ExitProcess(4);
    if (!ready()) ExitProcess(9);
    if (value()!=42 || ordinal()!=38) ExitProcess(5);
    if (!DisableThreadLibraryCalls(mod)) ExitProcess(8);
    // Leave the TLS provider subscribed. The host adapter tests its refusal path.
    DWORD code;
    HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);
    if (!t || WaitForSingleObject(t,5000)!=WAIT_OBJECT_0 ||
        !GetExitCodeThread(t,&code) || code!=42 || value()!=44) ExitProcess(6);
    CloseHandle(t);
    if (!FreeLibrary(mod)) ExitProcess(7);
    ExitProcess(0);
}
