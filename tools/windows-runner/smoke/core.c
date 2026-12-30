// Freestanding x64 DLL with a small static TLS template and real PE callbacks.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>

static DWORD slot;
static DWORD seed = 41;
static volatile LONG detached;

static DWORD *local(void)
{
    void **slots = (void **)__readgsqword(0x58);
    return slots[slot];
}

static void NTAPI tls_callback(void *base, DWORD reason, void *reserved)
{
    (void)base; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH || reason == DLL_THREAD_ATTACH) {
        if (*local() == 41) ++*local();
    }
}

static PIMAGE_TLS_CALLBACK callbacks[] = {tls_callback, NULL};
#pragma section(".rdata$T", read)
__declspec(allocate(".rdata$T")) const IMAGE_TLS_DIRECTORY64 _tls_used = {
    (ULONGLONG)&seed, (ULONGLONG)(&seed + 1), (ULONGLONG)&slot,
    (ULONGLONG)callbacks, 0, 0
};
#pragma comment(linker, "/include:_tls_used")

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        OutputDebugStringA("smoke core attach");
        if (DisableThreadLibraryCalls(h) || *local() != 42) return FALSE;
        *local() = 43;
    }
    if (reason == DLL_THREAD_ATTACH && *local() == 42) *local() = 44;
    if (reason == DLL_THREAD_DETACH && *local() == 45) InterlockedIncrement(&detached);
    return TRUE;
}

__declspec(dllexport) DWORD CoreValue(void) { return *local(); }
__declspec(dllexport) LONG Detached(void) { return detached; }
__declspec(dllexport) void MarkWorker(void) { *local() = 45; }
__declspec(dllexport) void RaiseProbe(void)
{
    RaiseException(0xE0100042, 0, 0, NULL);
}
