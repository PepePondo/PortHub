#include <windows.h>
#include <mmsystem.h>
static struct { CRITICAL_SECTION lock; DWORD guard; } cs;
static HANDLE event;
static DWORD WINAPI worker(void *unused)
{
    if (TryEnterCriticalSection(&cs.lock)) return 1;
    if (!SetEvent(event)) return 2;
    EnterCriticalSection(&cs.lock);
    LeaveCriticalSection(&cs.lock);
    return 42;
}
void start(void)
{
    DWORD_PTR process,system;
    if (!GetProcessAffinityMask(GetCurrentProcess(),&process,&system) || !process ||
        (process&~system) || SetThreadAffinityMask(GetCurrentThread(),0)) ExitProcess(7);
    DWORD_PTR one=process&-process;
    DWORD_PTR old=SetThreadAffinityMask(GetCurrentThread(),one);
    if (!old || SetThreadAffinityMask(GetCurrentThread(),old)!=one) ExitProcess(8);
    cs.guard=0xaabbccdd;
    InitializeCriticalSection(&cs.lock);
    EnterCriticalSection(&cs.lock);
    if (!TryEnterCriticalSection(&cs.lock)) ExitProcess(1);
    LeaveCriticalSection(&cs.lock);
    event=CreateEventW(NULL,TRUE,FALSE,NULL);
    HANDLE thread=CreateThread(NULL,0,worker,NULL,0,NULL);
    if (!event || !thread || WaitForSingleObject(event,5000)!=WAIT_OBJECT_0) ExitProcess(2);
    LeaveCriticalSection(&cs.lock);
    DWORD status;
    if (WaitForSingleObject(thread,5000)!=WAIT_OBJECT_0 ||
        !GetExitCodeThread(thread,&status) || status!=42) ExitProcess(3);
    CloseHandle(thread);
    CloseHandle(event);
    DeleteCriticalSection(&cs.lock);
    if (cs.guard!=0xaabbccdd) ExitProcess(4);
    if (timeBeginPeriod(1) || timeEndPeriod(1)) ExitProcess(5);
    if (CoInitialize(NULL)!=S_OK || CoInitializeEx(NULL,COINIT_APARTMENTTHREADED)!=S_FALSE ||
        CoInitializeEx(NULL,COINIT_MULTITHREADED)!=RPC_E_CHANGED_MODE) ExitProcess(6);
    CoUninitialize();
    CoUninitialize();
    ExitProcess(0);
}
