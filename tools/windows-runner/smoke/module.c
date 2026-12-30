// Loaded before the EXE, after Core.dll. Exercises lookup by ordinal as well.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
__declspec(dllimport) DWORD CoreValue(void);
__declspec(dllimport) void RaiseProbe(void);
static volatile LONG cleaned;
// Both DLLs request the same image base. Make the linker emit a relocation.
static volatile LONG *volatile counter = &cleaned;

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        OutputDebugStringA("smoke module attach");
        return CoreValue() == 43 && DisableThreadLibraryCalls(h);
    }
    if (reason == DLL_THREAD_ATTACH || reason == DLL_THREAD_DETACH)
        OutputDebugStringA("smoke FAIL unexpected notification");
    return TRUE;
}

#pragma comment(linker, "/export:Cleaned,@7")
LONG Cleaned(void) { return cleaned; }
__declspec(dllexport) void Invoke(void)
{
    __try {
        RaiseProbe();
    } __finally {
        InterlockedIncrement(counter);
        OutputDebugStringA("smoke finally");
    }
}
