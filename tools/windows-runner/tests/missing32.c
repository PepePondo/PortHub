// These IAT entries intentionally have no implementation.
#include <windows.h>
__declspec(dllimport) void OptionalOne(void);
__declspec(dllimport) void OptionalTwo(void);
static volatile unsigned select_call =
#ifdef CALL_MISSING
    2;
#else
    0;
#endif
void start(void)
{
    if (select_call==1) OptionalOne();
    if (select_call==2) OptionalTwo();
    ExitProcess(0);
}
