// Synthetic, CRT-free entry point. Use the runner's MSVC imports explicitly.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#include <stdlib.h>
#include <corecrt_startup.h>

__declspec(dllimport) DWORD CoreValue(void);
__declspec(dllimport) LONG Detached(void);
__declspec(dllimport) void MarkWorker(void);
__declspec(dllimport) void Invoke(void);
__declspec(dllimport) LONG Cleaned(void);

static volatile LONG order;
static void exit_first(void) { if (order == 1) order = 2; }
static void exit_last(void) { if (order == 0) order = 1; }
static void (*volatile first)(void) = exit_first;
static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static int catch_probe(void);

static unsigned __stdcall worker(void *arg)
{
    if (CoreValue() != 44) return 81;
    MarkWorker();
    OutputDebugStringA("smoke worker TLS");
    if (arg) {
        if (!catch_probe()) return 82;
        _endthreadex(72);
    }
    return 71;
}

static PTP_WORK work;
static PTP_TIMER timer;
static volatile LONG fired;

static void CALLBACK on_work(PTP_CALLBACK_INSTANCE instance, void *ctx, PTP_WORK source)
{
    (void)instance;
    if (ctx == &work && source == work && CoreValue() == 44) MarkWorker();
}

static void CALLBACK on_timer(PTP_CALLBACK_INSTANCE instance, void *ctx, PTP_TIMER source)
{
    (void)instance;
    if (ctx == &timer && source == timer && CoreValue() == 44) {
        MarkWorker();
        InterlockedIncrement(&fired);
    }
}

static int wait_for_detach(LONG count)
{
    for (int i = 0; i < 500 && Detached() < count; ++i) Sleep(10);
    return Detached() == count;
}

static int catch_probe(void)
{
    __try {
        Invoke();
    } __except(GetExceptionCode() == 0xE0100042 ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        OutputDebugStringA("smoke caught");
        return 1;
    }
    return 0;
}

#define CHECK(test, code) do { if (!(test)) { OutputDebugStringA("smoke FAIL " #code); return code; } } while (0)

int mainCRTStartup(void)
{
    OutputDebugStringA("smoke entered");
    CHECK(_configure_narrow_argv(_crt_argv_unexpanded_arguments) == 0, 10);
    CHECK(__argc == 3 && equal(__argv[1], "Probe") && equal(__argv[2], "two words"), 11);
    CHECK(!_crt_atexit(first) && !_crt_atexit(exit_last), 12);
    HMODULE module = LoadLibraryW(L"C:\\Game\\Engine\\Binaries\\Module.dll");
    CHECK(module && module == GetModuleHandleA("MODULE.DLL"), 13);
    CHECK(GetProcAddress(module, MAKEINTRESOURCEA(7)) == GetProcAddress(module, "Cleaned") &&
          GetProcAddress(module, "Cleaned") != NULL, 14);
    CHECK(CoreValue() == 43, 15);
    DWORD64 address = (DWORD64)GetProcAddress(module, "Invoke"), base = 0;
    CHECK(address && RtlLookupFunctionEntry(address, &base, NULL) && base == (DWORD64)module, 16);
    OutputDebugStringA("smoke imports OK");
    for (DWORD i = 0; i < 2; ++i) {
        unsigned id = 0;
        HANDLE h = (HANDLE)_beginthreadex(NULL, 0, worker, (void *)(ULONG_PTR)i, CREATE_SUSPENDED, &id);
        CHECK(h && id && ResumeThread(h) == 1, 20);
        CHECK(WaitForSingleObject(h, 5000) == WAIT_OBJECT_0, 21);
        DWORD code;
        CHECK(GetExitCodeThread(h, &code) && code == 71 + i, 22);
        CloseHandle(h);
        CHECK(Detached() == (LONG)i + 1 && CoreValue() == 43, 23);
    }
    OutputDebugStringA("smoke workers OK");
    CHECK(Cleaned() == 1 && catch_probe() && Cleaned() == 2, 30);
    OutputDebugStringA("smoke exceptions OK");
    work = CreateThreadpoolWork(on_work, &work, NULL);
    CHECK(work, 31);
    SubmitThreadpoolWork(work);
    CloseThreadpoolWork(work);
    CHECK(wait_for_detach(3), 32);
    timer = CreateThreadpoolTimer(on_timer, &timer, NULL);
    CHECK(timer, 33);
    FILETIME due = {0xffffffff, 0xffffffff}; // relative, one 100 ns tick
    SetThreadpoolTimer(timer, &due, 0, 0);
    for (int i = 0; i < 500 && !fired; ++i) Sleep(10);
    CHECK(fired == 1, 34);
    WaitForThreadpoolTimerCallbacks(timer, FALSE);
    CloseThreadpoolTimer(timer);
    CHECK(wait_for_detach(4) && CoreValue() == 43, 35);
    OutputDebugStringA("smoke pool OK");
    _cexit();
    CHECK(order == 2, 40);
    OutputDebugStringA("smoke PASS");
    return 0;
}
