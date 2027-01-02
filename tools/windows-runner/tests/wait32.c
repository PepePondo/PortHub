#include <windows.h>
static HANDLE mutex,ready;
static DWORD WINAPI worker(void *arg)
{
    if (ReleaseMutex(mutex) || GetLastError()!=ERROR_NOT_OWNER) return 1;
    if (WaitForSingleObject(mutex,0)!=WAIT_TIMEOUT) return 2;
    if (!SetEvent(ready)) return 3;
    if (WaitForSingleObject(mutex,5000)!=WAIT_OBJECT_0) return 4;
    return ReleaseMutex(mutex) ? 42 : 5;
}

void start(void)
{
    HANDLE first=CreateEventA(NULL,FALSE,FALSE,"PortHubLocalEvent32");
    HANDLE other=OpenEventW(EVENT_MODIFY_STATE,FALSE,L"PortHubLocalEvent32");
    if (!first || !other || !SetEvent(other) || !CloseHandle(other) ||
        WaitForSingleObject(first,0)!=WAIT_OBJECT_0 ||
        CreateMutexA(NULL,FALSE,"PortHubLocalEvent32") || GetLastError()!=ERROR_INVALID_HANDLE ||
        !CloseHandle(first) || OpenEventA(SYNCHRONIZE,FALSE,"PortHubLocalEvent32") ||
        GetLastError()!=ERROR_FILE_NOT_FOUND) ExitProcess(10);
    HANDLE sem=CreateSemaphoreA(NULL,0,2,"PortHubSem32");
    HANDLE producer=OpenSemaphoreW(SEMAPHORE_MODIFY_STATE,FALSE,L"PortHubSem32");
    LONG prior=42;
    if (!sem || !producer || !ReleaseSemaphore(producer,2,&prior) || prior ||
        ReleaseSemaphore(producer,1,NULL) || GetLastError()!=ERROR_TOO_MANY_POSTS ||
        WaitForSingleObject(sem,0)!=WAIT_OBJECT_0 || WaitForSingleObject(sem,0)!=WAIT_OBJECT_0 ||
        WaitForSingleObject(sem,0)!=WAIT_TIMEOUT || !CloseHandle(sem) || !CloseHandle(producer))
        ExitProcess(11);
    mutex=CreateMutexA(NULL,TRUE,NULL);
    ready=CreateEventW(NULL,FALSE,FALSE,NULL);
    HANDLE go=CreateEventA(NULL,FALSE,TRUE,NULL);
    HANDLE t=CreateThread(NULL,0,worker,NULL,CREATE_SUSPENDED,NULL);
    if (!t || !go || !ready || !mutex) ExitProcess(1);
    HANDLE events[2]={ready,go};
    if (SleepEx(0,TRUE) || WaitForSingleObjectEx(ready,0,TRUE)!=WAIT_TIMEOUT ||
        WaitForMultipleObjectsEx(2,events,TRUE,0,TRUE)!=WAIT_TIMEOUT) ExitProcess(12);
    if (WaitForMultipleObjects(2,events,TRUE,0)!=WAIT_TIMEOUT ||
        WaitForMultipleObjects(2,events,FALSE,0)!=WAIT_OBJECT_0+1 ||
        WaitForMultipleObjects(2,events,FALSE,0)!=WAIT_TIMEOUT) ExitProcess(2);
    if (ResumeThread(t)!=1) ExitProcess(3);
    HANDLE pending[2]={t,ready};
    if (WaitForMultipleObjects(2,pending,FALSE,5000)!=WAIT_OBJECT_0+1) ExitProcess(4);
    if (!SetEvent(ready) || !ReleaseMutex(mutex) ||
        WaitForMultipleObjects(2,pending,TRUE,5000)!=WAIT_OBJECT_0) ExitProcess(5);
    DWORD status;
    if (!GetExitCodeThread(t,&status) || status!=42) ExitProcess(6);
    if (WaitForSingleObject(ready,0)!=WAIT_TIMEOUT) ExitProcess(7);
    CloseHandle(t);
    CloseHandle(mutex);
    CloseHandle(ready);
    CloseHandle(go);
    ExitProcess(0);
}
