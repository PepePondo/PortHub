// Check module identity, a callable stdcall gate, and failure on a missing name.
#include <windows.h>
typedef DWORD (WINAPI *get_pid)(void);
void start(void)
{
    HMODULE mod = LoadLibraryA("KeRnEl32.dll");
    if (!mod || mod != GetModuleHandleW(L"kernel32.dll")) ExitProcess(1);
    get_pid pid = (get_pid)GetProcAddress(mod, "GetCurrentProcessId");
    if (!pid || pid() != GetCurrentProcessId()) ExitProcess(2);
    if (GetProcAddress(mod, "PortHubAbsentExport") || GetLastError() != ERROR_PROC_NOT_FOUND)
        ExitProcess(3);
    if (!FreeLibrary(mod)) ExitProcess(4);
    ExitProcess(0);
}
