// Synthetic, CRT-free entry point. Use the runner's MSVC imports explicitly.
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#ifdef PROBE_GRAPHICS
#define COBJMACROS
#pragma warning(push)
#pragma warning(disable:4201) // anonymous unions in the Windows SDK
#include <d3d11.h>
#include <dxgi1_3.h>
#pragma warning(pop)
#endif
#include <windows.h>
#include <xinput.h>
#include <psapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <shellapi.h>
#include <process.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <math.h>
#include <float.h>
#include <time.h>
#include <corecrt_startup.h>

__declspec(dllimport) DWORD CoreValue(void);
__declspec(dllimport) LONG Detached(void);
__declspec(dllimport) void MarkWorker(void);
__declspec(dllimport) void Invoke(void);
__declspec(dllimport) LONG Cleaned(void);
int check_types(void);
#ifdef PROBE_AUDIO
int check_audio(void);
#endif
int check_worker_names(void);
int release_names(void);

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
static char **names;
static long *seconds_west;

static unsigned __stdcall worker(void *arg)
{
    if (CoreValue() != 44) return 81;
    if (!check_worker_names()) return 83;
    if (MFStartup(MF_VERSION, MFSTARTUP_LITE) != S_OK || MFShutdown() != S_OK) return 85;
    if (__tzname() != names || __timezone() != seconds_west || !*names[0]) return 84;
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

// Force real imports even for small constant copies. The last byte borders
// an uncommitted page so a wide load or store beyond the range will fault.
static int copy_test(void)
{
    void *(*volatile copy)(void *, const void *, size_t) = memcpy;
    void *(*volatile move)(void *, const void *, size_t) = memmove;
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    SIZE_T page = info.dwPageSize;
    BYTE *p = VirtualAlloc(NULL, 4 * page, MEM_RESERVE, PAGE_NOACCESS);
    CHECK(p && VirtualAlloc(p, page, MEM_COMMIT, PAGE_READWRITE) == p &&
          VirtualAlloc(p + 2 * page, page, MEM_COMMIT, PAGE_READWRITE) == p + 2 * page, 204);
    for (SIZE_T n = 0; n <= 129; ++n) {
        BYTE *src = p + page - n, *dst = p + 3 * page - n;
        dst[-1] = 211;
        for (SIZE_T i = 0; i < n; ++i) src[i] = (BYTE)(i + 1);
        CHECK(copy(dst, src, n) == dst && dst[-1] == 211, 205);
        for (SIZE_T i = 0; i < n; ++i) CHECK(dst[i] == i + 1, 206);
        CHECK(move(dst - 1, dst, n) == dst - 1, 207);
        for (SIZE_T i = 0; i < n; ++i) CHECK((dst - 1)[i] == i + 1, 208);
        CHECK(move(dst, dst - 1, n) == dst && move(dst, dst, n) == dst, 209);
        for (SIZE_T i = 0; i < n; ++i) CHECK(dst[i] == i + 1, 210);
    }
    CHECK(VirtualFree(p, 0, MEM_RELEASE), 211);
    OutputDebugStringA("smoke copy bounds and overlap OK");
    return 0;
}

static int memory_test(void)
{
    MEMORYSTATUSEX status;
    status.dwLength = 1;
    CHECK(!GlobalMemoryStatusEx(&status) && GetLastError() == ERROR_INVALID_PARAMETER, 50);
    status.dwLength = sizeof status;
    CHECK(GlobalMemoryStatusEx(&status) && status.dwMemoryLoad <= 100 &&
          status.ullTotalPhys && status.ullAvailPhys <= status.ullTotalPhys &&
          status.ullAvailPageFile <= status.ullTotalPageFile &&
          status.ullAvailVirtual && status.ullAvailVirtual <= status.ullTotalVirtual, 51);
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    SIZE_T page = info.dwPageSize;
    CHECK(info.dwAllocationGranularity == 65536 && (page == 4096 || page == 16384), 52);
    CHECK(!VirtualAlloc(NULL, 0, MEM_RESERVE, PAGE_READWRITE) &&
          !VirtualAlloc(NULL, (SIZE_T)-1, MEM_RESERVE, PAGE_READWRITE), 53);
    BYTE *p = VirtualAlloc(NULL, 2 * page, MEM_RESERVE, PAGE_READWRITE);
    CHECK(p && !((ULONG_PTR)p & 65535), 54);
    CHECK(VirtualAlloc(p + page - 1, 2, MEM_COMMIT, PAGE_READWRITE) == p, 55);
    p[0] = 31;
    p[page] = 44;
    CHECK(!VirtualAlloc(p + page, page + 1, MEM_COMMIT, PAGE_READWRITE), 56);
    CHECK(VirtualFree(p + page, page, MEM_DECOMMIT) &&
          VirtualAlloc(p + page, page, MEM_COMMIT, PAGE_READWRITE) == p + page &&
          p[0] == 31 && p[page] == 0, 57);
    MEMORY_BASIC_INFORMATION mbi;
    CHECK(VirtualQuery(p + page, &mbi, sizeof mbi) && mbi.AllocationBase == p &&
          mbi.State == MEM_COMMIT && mbi.RegionSize == page, 58);
    CHECK(!VirtualFree(p + page, 0, MEM_RELEASE) && !VirtualFree(p, 1, MEM_RELEASE) &&
          VirtualFree(p, 0, MEM_RELEASE) && !VirtualFree(p, 0, MEM_RELEASE), 59);
    // Cross multiple reservation blocks, then leave holes on both sides
    // of live allocations before committing and querying their last page.
    static BYTE *ranges[512];
    for (int i = 0; i < 512; ++i) {
        ranges[i] = VirtualAlloc(NULL, 2 * page, MEM_RESERVE, PAGE_READWRITE);
        CHECK(ranges[i], 270);
    }
    for (int i = 0; i < 512; ++i)
        if (i % 17) CHECK(VirtualFree(ranges[i], 0, MEM_RELEASE), 271);
    for (int i = 0; i < 512; i += 17) {
        BYTE *last = ranges[i] + page;
        CHECK(VirtualAlloc(last, page, MEM_COMMIT, PAGE_READWRITE) == last, 272);
        CHECK(VirtualQuery(last, &mbi, sizeof mbi) && mbi.AllocationBase == ranges[i] &&
              mbi.State == MEM_COMMIT && mbi.RegionSize == page, 273);
        CHECK(VirtualFree(ranges[i], 0, MEM_RELEASE), 274);
    }
    PROCESS_MEMORY_COUNTERS_EX process;
    PROCESS_MEMORY_COUNTERS *basic = (PROCESS_MEMORY_COUNTERS *)&process;
    HANDLE self = GetCurrentProcess();
    process.PrivateUsage = 123;
    CHECK(!GetProcessMemoryInfo(NULL, basic, sizeof process) && GetLastError() == ERROR_INVALID_HANDLE, 260);
    CHECK(!GetProcessMemoryInfo(self, basic, sizeof *basic - 1) &&
          GetLastError() == ERROR_INSUFFICIENT_BUFFER && process.PrivateUsage == 123, 261);
    CHECK(GetProcessMemoryInfo(self, basic, sizeof *basic) && process.cb == sizeof *basic &&
          process.WorkingSetSize && process.PeakWorkingSetSize >= process.WorkingSetSize &&
          process.PrivateUsage == 123, 262);
    CHECK(GetProcessMemoryInfo(self, basic, sizeof process) && process.cb == sizeof process &&
          process.PrivateUsage && process.PrivateUsage == process.PagefileUsage &&
          process.PeakPagefileUsage >= process.PrivateUsage, 263);
    OutputDebugStringA("smoke memory OK");
    return 0;
}

int _fltused = 0;
static int format(unsigned flags, wchar_t *out, size_t n, const wchar_t *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = __stdio_common_vswprintf(flags, out, n, fmt, NULL, args);
    va_end(args);
    return result;
}

static int wide_test(void)
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    CHECK(now.wYear >= 2020 && now.wMonth >= 1 && now.wMonth <= 12 &&
          now.wDay >= 1 && now.wDay <= 31 && now.wDayOfWeek <= 6 &&
          now.wHour < 24 && now.wMinute < 60 && now.wSecond <= 60 && now.wMilliseconds < 1000, 60);
    wchar_t buf[80];
    buf[4] = '!';
    CHECK(wcsncpy(buf, L"A", 4) == buf && buf[0] == 'A' && !buf[1] && !buf[2] &&
          !buf[3] && buf[4] == '!', 61);
    CHECK(wcsncpy(buf, L"ABCDE", 4) == buf && buf[3] == 'D' && buf[4] == '!', 62);
    const wchar_t *expect = L"[\x03bb] hi 0042 -3 4294967297 1.25 %";
    int n = format(4, buf, 80, L"[%s] %S %04d %ld %I64u %.*f %%", L"\x03bb", "hi",
                   42, -3L, 4294967297ULL, 2, 1.25);
    CHECK(n > 0 && n < 80 && !buf[n], 63);
    for (int i = 0; i <= n; ++i) CHECK(buf[i] == expect[i] && (i == n || expect[i]), 64);
    CHECK(format(2, NULL, 0, L"%*.*ls", -8, 2, L"XYZ") == 8, 65);
    buf[3] = '!';
    CHECK(format(2, buf, 3, L"%s", "long") == 4 && buf[1] == 'o' && !buf[2] && buf[3] == '!', 66);
    CHECK(format(1, buf, 3, L"abc") == 3 && buf[2] == 'c' && buf[3] == '!', 67);
    CHECK(format(0, buf, 3, L"abc") < 0 && !buf[2] && buf[3] == '!', 68);
    CHECK(format(4, buf, 80, L"%n", &n) < 0 && !buf[0], 69);
    int argc;
    wchar_t **words = CommandLineToArgvW(GetCommandLineW(), &argc);
    CHECK(words && argc == 3 && !words[3] && !wcsncmp(words[2], L"two words", 10) &&
          !_wcsnicmp(words[1], L"PROBE", 5) && wcsncmp(words[1], L"Proz", 4) < 0, 70);
    CHECK(wcsstr(words[2], L"word") == words[2] + 4 &&
          wcschr(words[2], 'o') == words[2] + 2 && wcsrchr(words[2], 'o') == words[2] + 5 &&
          iswalpha(words[1][0]) && !iswalpha('3') && !LocalFree(words), 71);
    CHECK((iswalpha)('P') && !(iswalpha)('3') && iswctype('9', wctype("digit")) &&
          !iswctype('a', wctype("digit")) && !wctype("invalid"), 74);
    words = CommandLineToArgvW(L" \"\" a\\\"b \"c d\"", &argc);
    CHECK(words && argc == 4 && !*words[0] && !*words[1] &&
          !wcsncmp(words[2], L"a\"b", 4) && !wcsncmp(words[3], L"c d", 4) && !LocalFree(words), 72);
    words = CommandLineToArgvW(L"", &argc);
    CHECK(words && argc == 1 && wcsstr(words[0], L"Probe.exe") && !LocalFree(words), 73);
    OutputDebugStringA("smoke wide and time OK");
    return 0;
}

// Exercise the actual MS x64 floating-point slots instead of compiler
// intrinsics. The integer part of modf is a second, pointer argument.
static int number_test(void)
{
    double (*volatile split_double)(double, double *) = modf;
    float (*volatile split_float)(float, float *) = modff;
    double (*volatile truncate_double)(double) = trunc;
    float (*volatile truncate_float)(float) = truncf;
    const wchar_t *value = L"  -1.25e1\x03bb";
    const wchar_t *invalid = L"  text";
    wchar_t *end;
    double x = wcstod(value, &end);
    CHECK(x == -12.5 && end == value + 9 && *end == 0x03bb, 90);
    CHECK(wcstod(invalid, &end) == 0 && end == invalid, 91);
    CHECK(wcstod(L"3.0", NULL) == 3.0, 92);
    double whole;
    float whole_f;
    CHECK(split_double(x, &whole) == -0.5 && whole == -12, 93);
    CHECK(split_float(2.25f, &whole_f) == 0.25f && whole_f == 2, 94);
    CHECK(truncate_double(x) == -12 && truncate_float(-1.75f) == -1, 95);
    CHECK(_wtof(L" +625e-2") == 6.25 && wcstoul(L"-2", NULL, 10) == 0xfffffffeUL, 96);
    CHECK(wcstoul(L"4294967296!", &end, 10) == 0xffffffffUL && *end == '!', 97);
    CHECK(_wcstoui64(L" 0x100000001:", &end, 0) == 4294967297ULL && *end == ':', 98);
    CHECK(!_wcstoui64(invalid, &end, 10) && end == invalid, 99);
    CHECK(_wtoi64(L"\t -004294967297.5") == -4294967297LL, 170);
    CHECK(_wtoi64(L"+019x") == 19 && !_wtoi64(L"0x10") && !_wtoi64(L" -"), 171);
    CHECK(_wtoi64(L"\x2003+\xff11\x0662") == 12 && !_wtoi64(invalid), 172);
    errno = 0;
    CHECK(_wtoi64(L"9223372036854775807") == _I64_MAX && !errno, 173);
    CHECK(_wtoi64(L"-9223372036854775808") == _I64_MIN && !errno, 174);
    CHECK(_wtoi64(L"9223372036854775808") == _I64_MAX && errno == ERANGE, 175);
    errno = 0;
    CHECK(_wtoi64(L"-9223372036854775809") == _I64_MIN && errno == ERANGE, 176);
    errno = 0;
    CHECK(_wtoi(L"-2147483648") == INT_MIN && _wtoi(L" +0018") == 18 && !errno, 177);
    CHECK(_wtoi(L"2147483648") == INT_MAX && errno == ERANGE, 178);
    errno = 0;
    OutputDebugStringA("smoke numbers OK");
    return 0;
}

// Check both bounds directly. Importing fabs through the guest CRT to
// validate the CRT itself can let negative errors pass on a missing import.
static int small_error(float delta)
{
    return -1e-6f < delta && delta < 1e-6f;
}

// The compiler replaces most of these with instructions, so call through
// pointers. Every one has its argument or its result in XMM0.
static int math_test(void)
{
    float (*volatile f[])(float) = {acosf, asinf, sinhf, log10f};
    const float in[] = {-1, 0.5f, 1, 1000}, out[] = {3.1415927f, 0.5235988f, 1.1752012f, 3};
    for (int i = 0; i < 4; ++i) CHECK(small_error(f[i](in[i]) - out[i]), 130 + i);
    float (*volatile raise)(float, float) = powf;
    float (*volatile larger)(float, float) = fmaxf, (*volatile smaller)(float, float) = fminf;
    float (*volatile nearest)(float) = roundf;
    CHECK(small_error(raise(10, -0.3f) - 0.5011872f) && nearest(-2.5f) == -3 &&
          larger(-1, 2) == 2 && smaller(-1, 2) == -1, 128);
    double (*volatile power)(double) = exp2;
    double (*volatile split)(double, int *) = frexp;
    int (*volatile finite_)(double) = _finite, (*volatile isnan_)(double) = _isnan;
    int (*volatile class_)(double) = _fpclass;
    volatile double zero = 0;
    double inf = 1 / zero, nan = inf - inf;
    int exponent;
    CHECK(power(-3) == 0.125 && split(-20, &exponent) == -0.625 && exponent == 5, 134);
    CHECK(finite_(1e308) && !finite_(inf) && !finite_(nan) && isnan_(nan) && !isnan_(-inf), 135);
    CHECK(class_(nan) == _FPCLASS_QNAN && class_(-inf) == _FPCLASS_NINF && class_(inf) == _FPCLASS_PINF &&
          class_(-1) == _FPCLASS_NN && class_(1) == _FPCLASS_PN && class_(-zero) == _FPCLASS_NZ &&
          class_(zero) == _FPCLASS_PZ && class_(4e-324) == _FPCLASS_PD && class_(-4e-324) == _FPCLASS_ND, 136);
    OutputDebugStringA("smoke math OK");
    return 0;
}

static __declspec(align(16)) SLIST_HEADER list;
static __declspec(align(16)) SLIST_ENTRY entries[4];
static DWORD WINAPI list_worker(void *arg)
{
    (void)arg;
    for (int i = 0; i < 20000; ++i) {
        SLIST_ENTRY *e = InterlockedPopEntrySList(&list);
        if (e) InterlockedPushEntrySList(&list, e);
    }
    return 0;
}
static int list_test(void)
{
    InitializeSListHead(&list);
    CHECK(!InterlockedPopEntrySList(&list) && !QueryDepthSList(&list), 140);
    CHECK(!InterlockedPushEntrySList(&list, &entries[0]), 141);
    CHECK(InterlockedPushEntrySList(&list, &entries[1]) == &entries[0] && QueryDepthSList(&list) == 2, 142);
    CHECK(InterlockedPopEntrySList(&list) == &entries[1] && QueryDepthSList(&list) == 1, 143);
    for (int i = 1; i < 4; ++i) InterlockedPushEntrySList(&list, &entries[i]);
    HANDLE t[3];
    for (int i = 0; i < 3; ++i) CHECK((t[i] = CreateThread(NULL, 0, list_worker, NULL, 0, NULL)) != NULL, 144);
    for (int i = 0; i < 3; ++i) { WaitForSingleObject(t[i], INFINITE); CloseHandle(t[i]); }
    CHECK(QueryDepthSList(&list) == 4, 145);
    unsigned seen = 0;
    for (SLIST_ENTRY *e = InterlockedFlushSList(&list); e; e = e->Next) seen |= 1u << (e - entries);
    CHECK(seen == 15 && !QueryDepthSList(&list) && !InterlockedPopEntrySList(&list), 146);
    FILETIME made, ended, kernel, user;
    CHECK(GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user) && made.dwHighDateTime, 147);
    OutputDebugStringA("smoke lists OK");
    return 0;
}

// A blocked worker must observe ownership, wake the creator and hand the
// lock back. Every wait has a deadline so a missed wake fails the probe.
static CRITICAL_SECTION section;
static SRWLOCK rw;
static CONDITION_VARIABLE changed;
static int published;
enum { LOCK_WORKERS = 4, LOCK_ROUNDS = 4096 };
static unsigned increments;
static DWORD WINAPI increment_worker(void *arg)
{
    (void)arg;
    for (int i = 0; i < LOCK_ROUNDS; ++i) {
        EnterCriticalSection(&section);
        ++increments;
        LeaveCriticalSection(&section);
    }
    return 0;
}
static DWORD WINAPI publish_worker(void *arg)
{
    if (TryEnterCriticalSection(&section)) return 1;
    SetEvent((HANDLE)arg);
    EnterCriticalSection(&section);
    published = 1;
    WakeConditionVariable(&changed);
    LeaveCriticalSection(&section);

    AcquireSRWLockExclusive(&rw);
    published = 2;
    WakeAllConditionVariable(&changed);
    ReleaseSRWLockExclusive(&rw);
    return GetCurrentThreadId();
}
static void CALLBACK signal_apc(ULONG_PTR event)
{
    SetEvent((HANDLE)event);
}
static int lock_test(void)
{
    DWORD tid, code;
    InitializeCriticalSection(&section);
    CHECK(SetCriticalSectionSpinCount(&section, 16) == 0, 275);
    CHECK(SetCriticalSectionSpinCount(&section, 4000) == 16, 276);
    InitializeSRWLock(&rw);
    InitializeConditionVariable(&changed);
    // An uncontended acquire uses the same lock word as the native try/release.
    AcquireSRWLockExclusive(&rw);
    CHECK(!TryAcquireSRWLockExclusive(&rw), 288);
    ReleaseSRWLockExclusive(&rw);
    CHECK(TryAcquireSRWLockExclusive(&rw), 289);
    ReleaseSRWLockExclusive(&rw);
    HANDLE tried = CreateEventW(NULL, FALSE, FALSE, NULL);
    CHECK(tried, 190);
    EnterCriticalSection(&section);
    EnterCriticalSection(&section);
    CHECK(section.RecursionCount == 2 && (ULONG_PTR)section.OwningThread == GetCurrentThreadId(), 290);
    LeaveCriticalSection(&section);
    CHECK(section.RecursionCount == 1 && (ULONG_PTR)section.OwningThread == GetCurrentThreadId(), 291);
    LeaveCriticalSection(&section);
    CHECK(!section.RecursionCount && !section.OwningThread, 292);
    EnterCriticalSection(&section);
    CHECK(TryEnterCriticalSection(&section), 191);
    LeaveCriticalSection(&section);
    AcquireSRWLockShared(&rw);
    HANDLE thread = CreateThread(NULL, 0, publish_worker, tried, 0, &tid);
    CHECK(thread && tid && WaitForSingleObject(tried, 5000) == WAIT_OBJECT_0, 192);
    while (!published) CHECK(SleepConditionVariableCS(&changed, &section, 5000), 193);
    LeaveCriticalSection(&section);
    while (published != 2)
        CHECK(SleepConditionVariableSRW(&changed, &rw, 5000, CONDITION_VARIABLE_LOCKMODE_SHARED), 194);
    CHECK(!TryAcquireSRWLockExclusive(&rw), 195);
    ReleaseSRWLockShared(&rw);
    CHECK(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0 &&
          GetExitCodeThread(thread, &code) && code == tid, 196);
    CHECK(TryAcquireSRWLockExclusive(&rw), 197);
    CHECK(!SleepConditionVariableSRW(&changed, &rw, 1, 0) && GetLastError() == ERROR_TIMEOUT, 198);
    CHECK(!TryAcquireSRWLockExclusive(&rw), 199);
    ReleaseSRWLockExclusive(&rw);
    CloseHandle(thread);
    // An APC runs outside the handle mutex and may signal the very event
    // we are waiting for. A non-alertable poll must leave the APC queued.
    CHECK(QueueUserAPC(signal_apc, GetCurrentThread(), (ULONG_PTR)tried), 200);
    CHECK(WaitForSingleObject(tried, 0) == WAIT_TIMEOUT, 201);
    CHECK(WaitForSingleObjectEx(tried, 0, TRUE) == WAIT_IO_COMPLETION, 202);
    CHECK(WaitForSingleObject(tried, 0) == WAIT_OBJECT_0, 203);
    CloseHandle(tried);

    // Queue several workers behind the owner, then race short handoffs.
    HANDLE workers[LOCK_WORKERS];
    EnterCriticalSection(&section);
    for (int i = 0; i < LOCK_WORKERS; ++i) {
        workers[i] = CreateThread(NULL, 0, increment_worker, NULL, 0, NULL);
        CHECK(workers[i], 277);
    }
    LeaveCriticalSection(&section);
    for (int i = 0; i < LOCK_WORKERS; ++i) {
        CHECK(WaitForSingleObject(workers[i], 5000) == WAIT_OBJECT_0, 278);
        CloseHandle(workers[i]);
    }
    CHECK(increments == LOCK_WORKERS * LOCK_ROUNDS, 279);
    CHECK(SetCriticalSectionSpinCount(&section, 0) == 4000, 280);
    DeleteCriticalSection(&section);
    OutputDebugStringA("smoke worker locks OK");
    return 0;
}

// x86 keeps every thread's writes in order. A reader that sees the flag has
// to see the data written before it, without a lock or fence. ARM doesn't
// promise that, so Box64 has to. Unreal's queues depend on it.
typedef struct { volatile LONG data; LONG a[31]; volatile LONG flag; LONG b[31]; } message;
static message messages[4096];
static volatile LONG round_, stale;
static DWORD WINAPI order_reader(void *arg)
{
    for (LONG r = 1; r <= 400; ++r) {
        for (int i = 0; i < 4096; ++i) {
            message *m = &messages[(i * 1543) & 4095];
            while (m->flag != r) { if (round_ > r) break; }
            if (m->flag != r) continue;
            if (arg) _mm_lfence();
            if (m->data != r) InterlockedIncrement(&stale);
        }
        InterlockedExchange(&round_, r + 1);
    }
    return 0;
}
// A slot used again starts empty, in threads that are still running too.
// Manual events release every kind of waiter, including the ones that must
// also wake for other handles or an APC. Auto events retain just one signal.
static HANDLE gate[2], waiting[4];
static DWORD WINAPI event_worker(void *arg)
{
    DWORD i = (DWORD)(ULONG_PTR)arg;
    SetEvent(waiting[i]);
    if (i == 2) return WaitForMultipleObjects(2, gate, FALSE, 5000);
    return WaitForSingleObjectEx(gate[1], 5000, i == 3);
}
static int event_test(void)
{
    HANDLE workers[4];
    gate[0] = CreateEventW(NULL, FALSE, FALSE, NULL);
    gate[1] = CreateEventW(NULL, TRUE, FALSE, NULL);
    CHECK(gate[0] && gate[1], 180);
    for (DWORD i = 0; i < 4; ++i) {
        waiting[i] = CreateEventW(NULL, FALSE, FALSE, NULL);
        CHECK(waiting[i], 181);
        workers[i] = CreateThread(NULL, 0, event_worker, (void *)(ULONG_PTR)i, 0, NULL);
        CHECK(workers[i], 182);
    }
    CHECK(WaitForMultipleObjects(4, waiting, TRUE, 5000) == WAIT_OBJECT_0, 183);
    CHECK(WaitForMultipleObjects(4, workers, FALSE, 10) == WAIT_TIMEOUT, 184);
    CHECK(SetEvent(gate[1]) && WaitForMultipleObjects(4, workers, TRUE, 5000) == WAIT_OBJECT_0, 185);
    for (DWORD i = 0; i < 4; ++i) {
        DWORD code;
        CHECK(GetExitCodeThread(workers[i], &code) && code == WAIT_OBJECT_0 + (i == 2), 186);
        CloseHandle(workers[i]);
        CloseHandle(waiting[i]);
    }
    CHECK(WaitForSingleObject(gate[1], 0) == WAIT_OBJECT_0 && ResetEvent(gate[1]), 187);
    CHECK(SetEvent(gate[0]) && SetEvent(gate[0]) && WaitForSingleObject(gate[0], 0) == WAIT_OBJECT_0, 188);
    CHECK(WaitForMultipleObjects(2, gate, FALSE, 0) == WAIT_TIMEOUT, 189);
    CloseHandle(gate[0]);
    CloseHandle(gate[1]);
    OutputDebugStringA("smoke event waits OK");
    return 0;
}

static DWORD tls_index;
static HANDLE tls_set, tls_again;
static DWORD WINAPI tls_worker(void *arg)
{
    TlsSetValue(tls_index, arg);
    SetEvent(tls_set);
    WaitForSingleObject(tls_again, 5000);
    return TlsGetValue(tls_index) != NULL;
}
static int tls_test(void)
{
    DWORD left = 1;
    tls_set = CreateEventW(NULL, FALSE, FALSE, NULL);
    tls_again = CreateEventW(NULL, FALSE, FALSE, NULL);
    tls_index = TlsAlloc();
    CHECK(tls_set && tls_again && tls_index != TLS_OUT_OF_INDEXES && !TlsGetValue(tls_index), 137);
    typedef LPVOID (WINAPI *tls_read)(DWORD);
    tls_read read_slot = (tls_read)(void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "TlsGetValue");
    CHECK(read_slot && !read_slot(tls_index), 212);
    SetLastError(123);
    CHECK(TlsSetValue(tls_index, &left) && GetLastError() == 123, 213);
    CHECK(read_slot(tls_index) == &left && GetLastError() == ERROR_SUCCESS && TlsGetValue(tls_index) == &left, 214);
    CHECK(!TlsSetValue(TLS_OUT_OF_INDEXES, &left) && !TlsGetValue(TLS_OUT_OF_INDEXES), 215);
    HANDLE t = CreateThread(NULL, 0, tls_worker, &left, 0, NULL);
    CHECK(t && WaitForSingleObject(tls_set, 5000) == WAIT_OBJECT_0 && TlsSetValue(tls_index, &left), 138);
    DWORD old = tls_index;
    CHECK(TlsFree(old) && (tls_index = TlsAlloc()) == old && !TlsGetValue(old), 139);
    SetEvent(tls_again);
    CHECK(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0 && GetExitCodeThread(t, &left) && !left, 139);
    CloseHandle(t); CloseHandle(tls_set); CloseHandle(tls_again); TlsFree(tls_index);
    OutputDebugStringA("smoke TLS reuse OK");
    return 0;
}
// Games decide how many threads to start from this.
static int processor_test(void)
{
    static BYTE info[65536];
    DWORD size = 0, count = 0;
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    CHECK(!GetLogicalProcessorInformationEx(RelationAll, NULL, &size) && GetLastError() == ERROR_INSUFFICIENT_BUFFER
          && size && size <= sizeof info, 127);
    CHECK(GetLogicalProcessorInformationEx(RelationAll, (void *)info, &size), 127);
    int packages = 0, groups = 0;
    for (DWORD at = 0; at < size;) {
        SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *p = (void *)(info + at);
        CHECK(p->Size && at + p->Size <= size, 127);
        if (p->Relationship == RelationProcessorCore)
            for (KAFFINITY m = p->Processor.GroupMask[0].Mask; m; m &= m - 1) ++count;
        if (p->Relationship == RelationProcessorPackage) packages += p->Processor.GroupCount;
        if (p->Relationship == RelationGroup) groups += p->Group.ActiveGroupCount;
        at += p->Size;
    }
    CHECK(count == system.dwNumberOfProcessors && packages && groups, 127);
    DWORD_PTR all = SetThreadAffinityMask(GetCurrentThread(), 1);
    CHECK(all && SetThreadAffinityMask(GetCurrentThread(), all), 127);
    OutputDebugStringA("smoke processors OK");
    return 0;
}
// Returns how often a flag arrived before its data. With fence, only the writer can cause that.
static LONG order_count(int fence)
{
    stale = 0;
    for (int i = 0; i < 4096; ++i) messages[i].flag = messages[i].data = 0;
    round_ = 1;
    HANDLE t = CreateThread(NULL, 0, order_reader, (void *)(ULONG_PTR)fence, 0, NULL);
    if (!t) return -1;
    for (LONG r = 1; r <= 400; ++r) {
        while (round_ != r) YieldProcessor();
        for (int i = 0; i < 4096; ++i) {
            message *m = &messages[(i * 1543) & 4095];
            m->data = r;
            m->flag = r;
        }
    }
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    return stale;
}
static int order_test(void)
{
    LONG plain = order_count(0), writes = order_count(1);
    CHECK(plain >= 0 && writes >= 0, 148);
    wchar_t line[96];
    format(2, line, 96, L"smoke out of order: %d of 1638400, %d with fenced reads", plain, writes);
    OutputDebugStringW(line);
    CHECK(writes < 50, 149);
    OutputDebugStringA("smoke write order OK");
    return 0;
}

static int read_test(DWORD flags)
{
    wchar_t path[512];
    DWORD length = GetModuleFileNameW(NULL, path, 512);
    CHECK(length && length < 512, 100);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, flags, NULL);
    LARGE_INTEGER size, pos, zero;
    zero.QuadPart = 0;
    CHECK(f != INVALID_HANDLE_VALUE && GetFileSizeEx(f, &size) && size.QuadPart > 4, 101);
    OVERLAPPED op = {0};
    op.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    CHECK(op.hEvent, 102);
    BYTE buf[8];
    DWORD got;
    op.Offset = 1;
    CHECK(ReadFile(f, buf, 1, NULL, &op) && buf[0] == 'Z' && op.Offset == 1, 103);
    CHECK(WaitForSingleObject(op.hEvent, 0) == WAIT_OBJECT_0 &&
          GetOverlappedResult(f, &op, &got, FALSE) && got == 1, 104);
    CHECK(SetFilePointerEx(f, zero, &pos, FILE_CURRENT) &&
          pos.QuadPart == (flags ? 0 : 2), 105);
    op.Offset = size.LowPart - 2;
    CHECK(ReadFile(f, buf, sizeof buf, &got, &op) && got == 2 && op.InternalHigh == 2, 106);
    CHECK(ResetEvent(op.hEvent), 107);
    op.Offset = 0;
    op.OffsetHigh = 1; // Beyond EOF. Dropping the high word would read the MZ header.
    CHECK(!ReadFile(f, buf, 1, &got, &op) && GetLastError() == ERROR_HANDLE_EOF && !got, 108);
    CHECK(WaitForSingleObject(op.hEvent, 0) == WAIT_OBJECT_0 &&
          !GetOverlappedResult(f, &op, &got, TRUE) && GetLastError() == ERROR_HANDLE_EOF, 109);
    op.OffsetHigh = 0;
    CHECK(ReadFile(f, buf, 0, &got, &op) && !got, 110);
    if (!flags) CHECK(ReadFile(f, buf, 1, &got, NULL) && !got, 111);
    CHECK(ReadFile(f, buf, 2, &got, &op) && got == 2 && buf[0] == 'M' && buf[1] == 'Z', 112);
    CHECK(SetFilePointerEx(f, zero, &pos, FILE_CURRENT) &&
          pos.QuadPart == (flags ? 0 : 2), 113);
    if (flags && size.QuadPart >= 32768) {
        // Exercise the seek, read, read pattern used by archive loaders.
        // Each request must report and copy only its own block.
        enum { BLOCK = 16384 };
        static BYTE reference[2 * BLOCK], chunk[BLOCK + 1];
        CHECK(ReadFile(f, reference, sizeof reference, &got, &op) && got == sizeof reference, 281);
        for (int i = 0; i < 64; ++i) {
            op.Offset = (i % 2) * BLOCK;
            chunk[BLOCK] = 0xa5;
            CHECK(ReadFile(f, chunk, BLOCK, &got, &op) && got == BLOCK, 282);
            CHECK(GetOverlappedResult(f, &op, &got, FALSE) && got == BLOCK, 283);
            CHECK(chunk[BLOCK] == 0xa5, 284);
            for (DWORD j = 0; j < BLOCK; ++j) CHECK(chunk[j] == reference[op.Offset + j], 285);
        }
        op.Offset = size.LowPart - 2;
        CHECK(ReadFile(f, chunk, BLOCK, &got, &op) && got == 2, 286);
        CHECK(SetFilePointerEx(f, zero, &pos, FILE_CURRENT) && !pos.QuadPart, 287);
        OutputDebugStringA("smoke paired archive reads OK");
    }
    CHECK(CloseHandle(op.hEvent) && CloseHandle(f), 114);
    OutputDebugStringA(flags ? "smoke overlapped reads OK" : "smoke synchronous reads OK");
    return 0;
}

static int locale_test(void)
{
    names = __tzname();
    seconds_west = __timezone();
    CHECK(names && names[0] && *names[0] && names[1] && seconds_west, 130);
    char *standard = names[0];
    _tzset();
    CHECK(names == __tzname() && standard == names[0] && seconds_west == __timezone() &&
          *seconds_west >= -86400 && *seconds_west <= 86400, 131);
    CHECK(__daylight() && (!*__daylight() || *names[1]), 132);
    OutputDebugStringA(standard);

    WCHAR buf[LOCALE_NAME_MAX_LENGTH];
    ULONG count = 0, size = 0;
    CHECK(GetUserPreferredUILanguages(0, &count, NULL, &size) && count == 1 && size == 7, 133);
    buf[0] = buf[6] = buf[7] = '!';
    size = 6;
    CHECK(!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buf, &size) &&
          GetLastError() == ERROR_INSUFFICIENT_BUFFER && size == 7 && buf[0] == '!', 134);
    CHECK(GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buf, &size) &&
          !wcsncmp(buf, L"en-US", 6) && !buf[6] && buf[7] == '!', 135);
    CHECK(GetUserPreferredUILanguages(MUI_LANGUAGE_ID, &count, buf, &size) &&
          size == 6 && !wcsncmp(buf, L"0409", 5) && !buf[5], 136);
    CHECK(!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME | MUI_LANGUAGE_ID, &count, buf, &size), 137);
    CHECK(!GetUserDefaultLocaleName(buf, 5) && GetLastError() == ERROR_CANNOT_COPY &&
          GetUserDefaultLocaleName(buf, 6) == 6 && !wcsncmp(buf, L"en-US", 6), 138);
    LCID id = LocaleNameToLCID(buf, 0);
    CHECK(id == 0x409 && LCIDToLocaleName(id, buf, 6, 0) == 6 && !wcsncmp(buf, L"en-US", 6), 139);
    CHECK(LocaleNameToLCID(L"EN", LOCALE_ALLOW_NEUTRAL_NAMES) == 9 &&
          ResolveLocaleName(L"en", buf, 6) == 6 && !wcsncmp(buf, L"en-US", 6), 140);
    CHECK(GetLocaleInfoEx(NULL, LOCALE_SISO639LANGNAME, buf, 3) == 3 && !wcsncmp(buf, L"en", 3), 141);
    GEOID geo = GetUserGeoID(GEOCLASS_NATION);
    CHECK(geo == 244 && GetGeoInfoW(geo, GEO_ISO2, NULL, 0, 0) == 3, 142);
    CHECK(!GetGeoInfoW(geo, GEO_ISO2, buf, 2, 0) && GetLastError() == ERROR_INSUFFICIENT_BUFFER &&
          GetGeoInfoW(geo, GEO_ISO2, buf, 3, 0) == 3 && !wcsncmp(buf, L"US", 3), 143);
    CHECK(!GetGeoInfoW(GEOID_NOT_AVAILABLE, GEO_ISO2, buf, 3, 0), 144);
    OutputDebugStringA("smoke locale and zone OK");
    return 0;
}

static int media_test(void)
{
    typedef HRESULT (WINAPI *startup_fn)(ULONG, DWORD);
    typedef HRESULT (WINAPI *shutdown_fn)(void);
    HMODULE plat = LoadLibraryW(L"mfplat.dll");
    HMODULE alias = LoadLibraryA("MF.dll");
    CHECK(plat && alias && plat != alias && plat == GetModuleHandleA("MFPLAT"), 150);
    startup_fn start = (startup_fn)(void *)GetProcAddress(plat, "MFStartup");
    shutdown_fn stop = (shutdown_fn)(void *)GetProcAddress(plat, "MFShutdown");
    shutdown_fn alias_stop = (shutdown_fn)(void *)GetProcAddress(alias, "MFShutdown");
    CHECK(start && stop && alias_stop && GetProcAddress(alias, "MFStartup"), 151);
    // Asking for a module by handle must not make up one that loading refuses.
    SetLastError(0);
    CHECK(!GetModuleHandleW(L"mfplay.dll") && GetLastError() == ERROR_MOD_NOT_FOUND, 151);
    CHECK(!LoadLibraryA("mfplay.dll") && GetLastError() == ERROR_MOD_NOT_FOUND, 151);
    CHECK(!GetProcAddress(plat, "mfstartup") && GetLastError() == ERROR_PROC_NOT_FOUND &&
          !GetProcAddress(GetModuleHandleA("kernel32.dll"), "MFStartup"), 152);
    CHECK(MFShutdown() == S_OK && start(0x30070, 0) == MF_E_BAD_STARTUP_VERSION, 153);
    CHECK(MFStartup(MF_VERSION, MFSTARTUP_FULL) == S_OK &&
          start(0x10070, MFSTARTUP_LITE) == S_OK, 154);
    CHECK(MFStartup(0xffffffff, 0) == MF_E_BAD_STARTUP_VERSION, 155);
    CHECK(alias_stop() == S_OK && stop() == S_OK && MFShutdown() == S_OK, 156);
    CHECK(start(MF_VERSION, MFSTARTUP_FULL) == S_OK, 157);
    return 0; // Keep one reference while the workers start and stop theirs.
}

#ifdef PROBE_GRAPHICS
static int graphics_test(void)
{
    typedef HRESULT (WINAPI *factory2_fn)(UINT, REFIID, void **);
    HMODULE dxgi = LoadLibraryW(L"DXGI.DLL");
    CHECK(dxgi && GetModuleHandleA("dxgi") == dxgi, 160);
    factory2_fn create2 = (factory2_fn)(void *)GetProcAddress(dxgi, "CreateDXGIFactory2");
    CHECK(create2 && GetProcAddress(dxgi, "CreateDXGIFactory1") &&
          !GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateDXGIFactory1"), 161);
    IDXGIFactory1 *factory = NULL;
    CHECK(CreateDXGIFactory1(&IID_IDXGIFactory1, (void **)&factory) == S_OK && factory, 162);
    IDXGIAdapter1 *adapter = NULL;
    CHECK(IDXGIFactory1_EnumAdapters1(factory, 0, &adapter) == S_OK && adapter, 163);
    DXGI_ADAPTER_DESC1 desc;
    CHECK(IDXGIAdapter1_GetDesc1(adapter, &desc) == S_OK && desc.Description[0], 164);
    OutputDebugStringW(desc.Description);
    OutputDebugStringA("smoke DXGI adapter OK");

    IDXGIFactory1 *again = NULL;
    CHECK(create2(0, &IID_IDXGIFactory1, (void **)&again) == S_OK && again, 165);
    IDXGIFactory1_Release(again);
    ID3D11Device *device = NULL;
    ID3D11DeviceContext *context = NULL;
    D3D_FEATURE_LEVEL requested = D3D_FEATURE_LEVEL_11_0, actual = 0;
    HRESULT hr = D3D11CreateDevice((IDXGIAdapter *)adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL,
                                   0, &requested, 1, D3D11_SDK_VERSION, &device, &actual, &context);
    CHECK(hr == S_OK && device && context && actual == requested, 166);
    ID3D11DeviceContext_Release(context);
    ID3D11Device_Release(device);
    IDXGIAdapter1_Release(adapter);
    IDXGIFactory1_Release(factory);
    OutputDebugStringA("smoke D3D11 device OK");
    return 0;
}
#endif

static int controller_test(void)
{
    XINPUT_STATE state = {0};
    XINPUT_VIBRATION motors = {0};
    // Unimplemented imports return zero. An absent slot must return 1167.
    CHECK(XInputGetState(1, &state) == ERROR_DEVICE_NOT_CONNECTED, 250);
    CHECK(XInputSetState(1, &motors) == ERROR_DEVICE_NOT_CONNECTED, 251);
    HMODULE pad = LoadLibraryA("XINPUT1_3.dll");
    CHECK(pad && pad == GetModuleHandleW(L"xinput1_3.dll"), 252);
    CHECK(GetProcAddress(pad, "XInputGetState") && GetProcAddress(pad, MAKEINTRESOURCEA(2)) &&
          GetProcAddress(pad, MAKEINTRESOURCEA(3)) && !GetProcAddress(pad, MAKEINTRESOURCEA(65535)), 253);
    // XInput 1.2 assigns ordinal 2 to Enable, not GetState.
    HMODULE older = LoadLibraryA("xinput1_2.dll");
    CHECK(!older || GetProcAddress(older, MAKEINTRESOURCEA(2)) != GetProcAddress(pad, "XInputGetState"), 254);
    DWORD status = XInputGetState(0, &state);
    CHECK(status == ERROR_SUCCESS || status == ERROR_DEVICE_NOT_CONNECTED, 255);
    CHECK(XInputSetState(0, &motors) == status, 256);
    OutputDebugStringA("smoke XInput ordinals OK");
    return 0;
}

static int message_test(void)
{
    MSG msg;
    for (int i = 0; i < 16; ++i)
        CHECK(!PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE), 264);
    CHECK(PostMessageW(NULL, WM_APP, 17, 42), 265);
    CHECK(!PeekMessageW(&msg, NULL, 0, 0, PM_QS_SENDMESSAGE | PM_REMOVE), 266);
    CHECK(PeekMessageW(&msg, NULL, 0, 0, PM_NOYIELD | PM_NOREMOVE) &&
          msg.message == WM_APP && msg.wParam == 17 && msg.lParam == 42, 267);
    CHECK(PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE) && msg.message == WM_APP, 268);
    CHECK(!PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE), 269);
    OutputDebugStringA("smoke message polling OK");
    return 0;
}

int mainCRTStartup(void)
{
    OutputDebugStringA("smoke entered");
    int result = memory_test();
    if (!result) result = copy_test();
    if (!result) result = controller_test();
    if (!result) result = message_test();
    if (!result) result = wide_test();
    if (!result) result = locale_test();
    if (!result) result = number_test();
    if (!result) result = math_test();
    if (!result) result = list_test();
    if (!result) result = tls_test();
    if (!result) result = event_test();
    if (!result) result = lock_test();
    if (!result) result = processor_test();
    if (!result) result = order_test();
    if (!result) result = read_test(0);
    if (!result) result = read_test(FILE_FLAG_OVERLAPPED);
    if (!result) result = check_types();
    if (!result) result = media_test();
    if (result) return result;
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
    CHECK(MFShutdown() == S_OK, 158);
    OutputDebugStringA("smoke media startup OK");
    CHECK(release_names(), 125);
    OutputDebugStringA("smoke RTTI OK");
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
#ifdef PROBE_AUDIO
    result = check_audio();
    if (result) return result;
#endif
#ifdef PROBE_GRAPHICS
    result = graphics_test();
    if (result) return result;
#endif
    _cexit();
    CHECK(order == 2, 40);
    OutputDebugStringA("smoke PASS");
    return 0;
}
