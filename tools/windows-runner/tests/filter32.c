// Direct top-level filter call, followed by self-termination of this fixture.
#include <windows.h>
static EXCEPTION_RECORD record;
static CONTEXT context;
static volatile LONG seen;
static LONG WINAPI report(EXCEPTION_POINTERS *p)
{
    if (p->ExceptionRecord!=&record || p->ContextRecord!=&context ||
        p->ExceptionRecord->ExceptionCode!=0xe0421004) return EXCEPTION_EXECUTE_HANDLER;
    seen++;
    return EXCEPTION_CONTINUE_EXECUTION;
}

void start(void)
{
    EXCEPTION_POINTERS p={&record,&context};
    record.ExceptionCode=0xe0421004;
    SetErrorMode(SEM_NOGPFAULTERRORBOX);
    LPTOP_LEVEL_EXCEPTION_FILTER old=SetUnhandledExceptionFilter(report);
    LONG result=UnhandledExceptionFilter(&p);
    if (SetUnhandledExceptionFilter(old)!=report || result!=EXCEPTION_CONTINUE_EXECUTION ||
        seen!=1) ExitProcess(1);
    TerminateProcess(GetCurrentProcess(),0);
    ExitProcess(2);
}
