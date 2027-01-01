// Repair two faults and retry the original guest instruction each time.
#include <windows.h>
static volatile DWORD *page;
static volatile LONG seen;
static LONG CALLBACK repair(EXCEPTION_POINTERS *p)
{
    EXCEPTION_RECORD *r=p->ExceptionRecord;
    if (r->ExceptionCode!=EXCEPTION_ACCESS_VIOLATION || seen>1 ||
        r->NumberParameters!=2 || r->ExceptionInformation[1]!=(DWORD)page ||
        (DWORD)r->ExceptionAddress!=p->ContextRecord->Eip ||
        r->ExceptionInformation[0]!=(DWORD)seen)
        return EXCEPTION_CONTINUE_SEARCH;
    DWORD old;
    if (!VirtualProtect((void *)page,4096,seen ? PAGE_READWRITE : PAGE_READONLY,&old))
        ExitProcess(3);
    ++seen;
    return EXCEPTION_CONTINUE_EXECUTION;
}

void start(void)
{
    page=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_NOACCESS);
    if (!page) ExitProcess(1);
    void *h=AddVectoredExceptionHandler(1,repair);
    if (!h) ExitProcess(2);
    if (*page || seen!=1) ExitProcess(4);
    *page=42;
    if (*page!=42 || seen!=2) ExitProcess(5);
    if (!RemoveVectoredExceptionHandler(h) || !VirtualFree((void *)page,0,MEM_RELEASE))
        ExitProcess(6);
    ExitProcess(0);
}
