#include <windows.h>

static volatile LONG seen;
static LONG CALLBACK handler(EXCEPTION_POINTERS *e)
{
    if (e->ExceptionRecord->ExceptionCode != 0xe0421001) return EXCEPTION_CONTINUE_SEARCH;
    seen++;
    return EXCEPTION_CONTINUE_EXECUTION;
}

void start(void)
{
    void *token = AddVectoredExceptionHandler(1, handler);
    if (!token) ExitProcess(1);
    RaiseException(0xe0421001, 0, 0, NULL);
    ExitProcess(RemoveVectoredExceptionHandler(token) && seen == 1 ? 0 : 2);
}
