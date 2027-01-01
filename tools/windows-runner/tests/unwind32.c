// PE32 registration chain. No CRT or compiler-specific C++ exception library.
#include <windows.h>
#include <intrin.h>
static volatile unsigned seen;
static volatile DWORD prior, target;
static EXCEPTION_DISPOSITION __cdecl handle(EXCEPTION_RECORD *r,void *frame,CONTEXT *c,void *dispatch)
{
    if (r->ExceptionFlags & EXCEPTION_UNWINDING) {
        ++seen;
        return ExceptionContinueSearch;
    }
    if (r->ExceptionCode!=0xe0422001 || r->NumberParameters!=2 ||
        r->ExceptionInformation[0]!=17 || r->ExceptionInformation[1]!=42)
        return ExceptionContinueSearch;
    ++seen;
    return ExceptionContinueExecution;
}

void start(void)
{
    prior=__readfsdword(0);
    volatile DWORD frames[4]={(DWORD)&frames[2],(DWORD)handle,prior,(DWORD)handle};
    __writefsdword(0,(DWORD)frames);
    ULONG_PTR values[]={17,42};
    RaiseException(0xe0422001,0,2,values);
    if (seen!=1 || __readfsdword(0)!=(DWORD)frames) ExitProcess(1);
    target=(DWORD)&frames[2];
    RtlUnwind((void *)target,NULL,NULL,NULL);
    if (seen!=2 || __readfsdword(0)!=target) ExitProcess(2);
    __writefsdword(0,prior);
    ExitProcess(0);
}
