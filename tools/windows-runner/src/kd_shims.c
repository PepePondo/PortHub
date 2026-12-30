// Win32, Direct3D 11 and COM stand-ins, and the tables the game's imports are looked up in.
// First written by santigt11 for Keep Driving (PepePondo/PortHub PR 30).
// Modeled after tools/hades-runner: Box64 runs the game's x64 code and this
// file supplies the Windows APIs GameMaker's runner imports.
#include "shim.h"
#include "startup.h"
#include "win_memory.h"
#include "game_dll.h"
#include "worker.h"
#include "kd_audio.h"
#include <ctype.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <sched.h>
#include <stdatomic.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <linux/futex.h>

extern bx_import_t kd_imports[];
extern bx_import_t kd_crt_table[], win_mf_imports[], win_dxgi_imports[], win_xaudio_imports[];
typedef uint8_t u8;
typedef uint16_t u16;

extern bx_import_t hades_crt[], hades_math[], hades_platform[], hades_jump[];
extern bx_import_t hades_extra[], hades_kernel[], hades_display[], hades_stdio[];
extern bx_import_t shim_seh_table[], shim_core_table[], shim_misc_table[], shim_extra_table[];

static uint8_t *kd_image;
static size_t kd_image_size;

void kd_set_image(uint8_t *base, size_t size)
{
    kd_image = base;
    kd_image_size = size;
}


// present() asks input once per frame; filled in with the touch/controller path.
static void kd_input_frame(void);
void input_frame(void) { kd_input_frame(); }

static bx_import_t *all_tables[] = {
    hades_stdio, hades_display, hades_extra, hades_kernel, hades_jump,
    hades_crt, hades_math, hades_platform, shim_seh_table, shim_core_table,
    shim_misc_table, shim_extra_table, NULL
};

static bx_import_t *find_entry(const char *dll, const char *name)
{
    for (int t = 0; all_tables[t]; ++t)
        for (bx_import_t *p = all_tables[t]; p->name; ++p)
            if (!strcmp(p->name, name) && (!dll || !strcasecmp(dll, p->dll))) return p;
    return NULL;
}

static void *find_fn(const char *dll, const char *name)
{
    bx_import_t *p = find_entry(dll, name);
    return p ? p->fn : NULL;
}

// ---------- fake module handles / LoadLibrary / GetProcAddress ----------
static struct { char *name; } modules[256];
static int nmodules;
static const char mfplat_module[] = "MFPlat.dll", mf_module[] = "MF.dll";
static const char dxgi_module[] = "dxgi.dll";
static const char xinput13[] = "xinput1_3.dll", xinput14[] = "xinput1_4.dll";
static const char *const xaudio_modules[] = {"xaudio2_9redist", "xaudio2_9", "xaudio2_8"};
static pthread_once_t xaudio_once = PTHREAD_ONCE_INIT;
static void *xaudio_create;
static void init_xaudio_export(void)
{
    // AddBridge allocates a new thunk. Name and ordinal must return one address.
    xaudio_create = bx_import_bridge(win_xaudio_imports);
}

static u64 module_handle(const char *name)
{
    if (!name) return (u64)kd_image;
    void *guest = kd_library_handle(name);
    if (guest) return (u64)guest;
    size_t n = strlen(name);
    char *base = malloc(n + 5);
    if (!base) return 0;
    memcpy(base, name, n + 1);
    char *dot = strrchr(base, '.');
    if (dot && (!strcasecmp(dot, ".dll") || !strcasecmp(dot, ".drv"))) *dot = 0;
    const char *leaf = base;
    for (const char *s = base; *s; ++s)
        if (*s == '/' || *s == '\\') leaf = s + 1;
    if (!strcasecmp(leaf, "mfplat")) { free(base); return (u64)mfplat_module; }
    if (!strcasecmp(leaf, "mf")) { free(base); return (u64)mf_module; }
    // There is no media player: without mfplay.dll, as on Windows N, Unreal skips
    // its startup movies instead of using a session that isn't there.
    if (!strcasecmp(leaf, "mfplay")) { free(base); return 0; }
    if (!strcasecmp(leaf, "dxgi")) { free(base); return (u64)dxgi_module; }
    if (!strcasecmp(leaf, "xinput1_3")) { free(base); return (u64)xinput13; }
    if (!strcasecmp(leaf, "xinput1_4")) { free(base); return (u64)xinput14; }
    for (size_t i = 0; i < sizeof xaudio_modules / sizeof *xaudio_modules; ++i)
        if (!strcasecmp(leaf, xaudio_modules[i])) { free(base); return (u64)xaudio_modules[i]; }
    for (int i = 0; i < nmodules; ++i)
        if (!strcasecmp(modules[i].name, base)) { free(base); return (u64)&modules[i]; }
    if (nmodules >= (int)(sizeof modules / sizeof modules[0])) { free(base); return 0x7FFD0001; }
    modules[nmodules].name = base;
    return (u64)&modules[nmodules++];
}

extern void *hades_loader_proc(const char *name);
static char kd_vulkan_mod;
static char kd_xinput_mod;
static bx_import_t kd_xinput_table[];

// The PE loader spells ordinal imports "#N". Older XInput versions assign
// different ordinals, so never resolve these aliases by function name alone.
bx_import_t *kd_xinput_import(const char *dll, const char *name)
{
    int v13 = !strcasecmp(dll, xinput13);
    if (!v13 && strcasecmp(dll, xinput14)) return NULL;
    if (!strcmp(name, "#2")) name = "XInputGetState";
    else if (!strcmp(name, "#3")) name = "XInputSetState";
    else if (!strcmp(name, "#4")) name = "XInputGetCapabilities";
    else if (!strcmp(name, "#5")) name = "XInputEnable";
    else if (!strcmp(name, "#7")) name = "XInputGetBatteryInformation";
    else if (!strcmp(name, "#8")) name = "XInputGetKeystroke";
    if (v13 && !strcmp(name, "XInputGetAudioDeviceIds")) return NULL;
    for (bx_import_t *p = kd_xinput_table; p->name; ++p)
        if (!strcmp(p->name, name)) return p;
    return NULL;
}

typedef struct {
    u16 buttons;
    int16_t lx, ly, rx, ry;
    u8 lt, rt;
} kd_pad_state_t;
static kd_pad_state_t kd_pad;
static int kd_pad_connected, kd_pad_lock;
static u32 kd_pad_packet;

// input.c publishes the current Android gamepad state here; GameMaker polls it
// through the XInput shim.
void kd_pad_publish(const kd_pad_state_t *s)
{
    while (__atomic_exchange_n(&kd_pad_lock, 1, __ATOMIC_ACQUIRE)) sched_yield();
    kd_pad = *s;
    kd_pad_connected = 1;
    kd_pad_packet++;
    __atomic_store_n(&kd_pad_lock, 0, __ATOMIC_RELEASE);
}
void kd_pad_mark_connected(void)
{
    while (__atomic_exchange_n(&kd_pad_lock, 1, __ATOMIC_ACQUIRE)) sched_yield();
    kd_pad_connected = 1;
    __atomic_store_n(&kd_pad_lock, 0, __ATOMIC_RELEASE);
}
static int kd_pad_snapshot(kd_pad_state_t *s, u32 *packet)
{
    while (__atomic_exchange_n(&kd_pad_lock, 1, __ATOMIC_ACQUIRE)) sched_yield();
    int c = kd_pad_connected;
    if (c) { *s = kd_pad; *packet = kd_pad_packet; }
    __atomic_store_n(&kd_pad_lock, 0, __ATOMIC_RELEASE);
    return c;
}

static u64 kd_LoadLibraryA(const char *name)
{
    if (!name) return 0;
    void *guest = kd_library_handle(name);
    if (guest) return (u64)guest;
    if (!strcasecmp(name, "vulkan-1.dll") || !strcasecmp(name, "vulkan-1")) {
        fprintf(stderr, "[kd] LoadLibraryA(%s) -> Vulkan WSI\n", name);
        return (u64)&kd_vulkan_mod;
    }
    if (strcasestr(name, "xinput")) {
        u64 module = module_handle(name);
        if (module == (u64)xinput13 || module == (u64)xinput14) return module;
        fprintf(stderr, "[kd] LoadLibraryA(%s) -> XInput shim\n", name);
        return (u64)&kd_xinput_mod;
    }
    // Let GameMaker use its plain Win32 message/keyboard path instead of COM
    // DirectInput.
    if (strcasestr(name, "dinput")) {
        fprintf(stderr, "[kd] LoadLibraryA(%s) -> NULL (not provided)\n", name);
        set_last_error(126);
        return 0;
    }
    // GameMaker ships Steamworks DLLs. Their functions stay unresolved; the
    // game runs offline as it does in Wine when Steam is not running.
    u64 h = module_handle(name);
    if (!h) set_last_error(126);
    fprintf(stderr, "[kd] LoadLibraryA(%s) -> %llx\n", name, (unsigned long long)h);
    return h;
}
static u64 kd_LoadLibraryW(const WCHAR16 *name)
{
    if (!name) return 0;
    char *n = w2u(name, -1);
    u64 h = kd_LoadLibraryA(n);
    free(n);
    return h;
}
static u64 kd_LoadLibraryExA(const char *name, u64 file, u64 flags)
{ (void)file; (void)flags; return kd_LoadLibraryA(name); }
static u64 kd_LoadLibraryExW(const WCHAR16 *name, u64 file, u64 flags)
{ (void)file; (void)flags; return kd_LoadLibraryW(name); }

static u64 kd_DisableThreadLibraryCalls(void *handle)
{
    if (kd_disable_thread_calls(handle)) return 1;
    set_last_error(87);
    return 0;
}

static u64 kd_RtlPcToFileHeader(u64 pc, u64 *out)
{
    u64 base = seh_image_base(pc);
    if (out) *out = base;
    return base;
}

static u64 kd_GetModuleHandleA(const char *name)
{
    u64 h = name ? module_handle(name) : (u64)kd_image;
    if (!h) set_last_error(126); // ERROR_MOD_NOT_FOUND
    return h;
}
static u64 kd_GetModuleHandleW(const WCHAR16 *name)
{
    if (!name) return (u64)kd_image;
    char *n = w2u(name, -1);
    u64 h = kd_GetModuleHandleA(n);
    free(n);
    return h;
}
static u64 kd_GetModuleHandleExA(u64 flags, const char *name, u64 out)
{
    u64 h;
    if (flags & 4) {
        u64 a = (u64)name;
        h = kd_image && a >= (u64)kd_image && a < (u64)kd_image + kd_image_size
            ? (u64)kd_image : (u64)kd_library_containing(a);
    } else h = kd_GetModuleHandleA(name);
    if (out) *(u64 *)out = h;
    return h != 0;
}
static u64 kd_GetModuleHandleExW(u64 flags, const WCHAR16 *name, u64 out)
{
    if (flags & 4) return kd_GetModuleHandleExA(flags, (const char *)name, out);
    u64 h = kd_GetModuleHandleW(name);
    if (out) *(u64 *)out = h;
    return h != 0;
}

static u64 kd_GetModuleFileNameA(u64 mod, char *buf, u64 n)
{
    const char *src = kd_library_path((void *)mod);
    if (!src) src = kd_module_path();
    size_t len = strlen(src);
    if (!buf || !n) return 0;
    size_t c = len < n - 1 ? len : n - 1;
    memcpy(buf, src, c); buf[c] = 0;
    if (len >= n) { set_last_error(ERROR_INSUFFICIENT_BUFFER); return n; }
    return (u64)c;
}
static u64 kd_GetModuleFileNameW(u64 mod, WCHAR16 *buf, u64 n)
{
    if (!buf || !n) return 0;
    const char *src = kd_library_path((void *)mod);
    size_t len = u2w(src ? src : kd_module_path(), buf, n - 1);
    if (len >= n) { buf[n - 1] = 0; set_last_error(ERROR_INSUFFICIENT_BUFFER); return n; }
    buf[len] = 0;
    return len;
}

static u64 kd_FreeLibrary(u64 m) { (void)m; return 1; }
static void kd_FreeLibraryAndExitThread(u64 m, u64 code)
{ (void)m; kd_exit_thread(code); }

static u64 kd_GetProcAddress(u64 mod, const char *name)
{
    pe_image_t *guest = kd_library_image((void *)mod);
    if (guest) {
        void *address = pe_export(guest, name);
        if (!address) set_last_error(127); // ERROR_PROC_NOT_FOUND
        return (u64)address;
    }
    for (size_t i = 0; i < sizeof xaudio_modules / sizeof *xaudio_modules; ++i) {
        if (mod != (u64)xaudio_modules[i]) continue;
        // Only the redistributable binds XAudio2Create by ordinal 1 here.
        if ((!i && (u64)name == 1) || ((u64)name >= 0x10000 && !strcmp(name, "XAudio2Create"))) {
            pthread_once(&xaudio_once, init_xaudio_export);
            return (u64)xaudio_create;
        }
        set_last_error(127);
        return 0;
    }
    if (mod == (u64)xinput13 || mod == (u64)xinput14) {
        char ordinal[8];
        if ((u64)name < 0x10000) {
            snprintf(ordinal, sizeof ordinal, "#%u", (u32)(u64)name);
            name = ordinal;
        }
        bx_import_t *p = kd_xinput_import((const char *)mod, name);
        if (p) return (u64)bx_import_bridge(p);
        set_last_error(127);
        return 0;
    }
    if (!name || (u64)name < 0x10000) return 0;
    if (mod == (u64)&kd_vulkan_mod) {
        void *p = hades_loader_proc(name);
        if (!p) fprintf(stderr, "[kd] Vulkan GetProcAddress(%s) -> NULL\n", name);
        return (u64)p;
    }
    if (mod == (u64)&kd_xinput_mod) {
        for (bx_import_t *p = kd_xinput_table; p->name; ++p)
            if (!strcmp(p->name, name)) return (u64)bx_import_bridge(p);
        fprintf(stderr, "[kd] XInput GetProcAddress(%s) -> NULL\n", name);
        return 0;
    }
    // Delay-loaded imports must reach the same entries as direct PE imports.
    if (mod == (u64)mfplat_module || mod == (u64)mf_module || mod == (u64)dxgi_module) {
        bx_import_t *exports = mod == (u64)dxgi_module ? win_dxgi_imports : win_mf_imports;
        for (bx_import_t *p = exports; p->name; ++p)
            if (!strcmp(p->name, name) && !strcmp(p->dll, (const char *)mod))
                return (u64)bx_import_bridge(p);
        fprintf(stderr, "[kd] %s GetProcAddress(%s) -> NULL\n", (const char *)mod, name);
        set_last_error(127); // ERROR_PROC_NOT_FOUND
        return 0;
    }
    for (bx_import_t *p = kd_imports; p->name; ++p)
        if (!strcmp(p->name, name)) return (u64)bx_import_bridge(p);
    for (bx_import_t *p = kd_crt_table; p->name; ++p)
        if (!strcmp(p->name, name)) return (u64)bx_import_bridge(p);
    bx_import_t *p = find_entry(NULL, name);
    if (p) {
        void *br = bx_import_bridge(p);
        fprintf(stderr, "[kd] GetProcAddress(%s) -> shim\n", name);
        return (u64)br;
    }
    fprintf(stderr, "[kd] GetProcAddress(%s) -> NULL\n", name);
    return 0;
}

// ---------- sync / threadpool / CRT support ----------
static u64 kd_GetTickCount64(void)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static u64 kd_GetSystemTimePreciseAsFileTime(u64 out)
{
    struct timespec t; clock_gettime(CLOCK_REALTIME, &t);
    *(u64 *)out = ((u64)t.tv_sec + 11644473600ull) * 10000000ull + t.tv_nsec / 100;
    return 0;
}
static u64 kd_FlushProcessWriteBuffers(void) { __sync_synchronize(); return 0; }
static u64 kd_GetCurrentProcessorNumber(void) { return 0; }
static u64 kd_CreateSymbolicLinkW(u64 a, u64 b, u64 c)
{ (void)a; (void)b; (void)c; set_last_error(1); return 0; }
static u64 kd_GetCurrentPackageId(u64 len, u64 buf)
{ (void)buf; if (len) *(u32 *)len = 0; return 15700; /* APPMODEL_ERROR_NO_PACKAGE */ }

static u64 kd_TryAcquireSRWLockExclusive(u64 p)
{
    int32_t z = 0;
    return atomic_compare_exchange_strong((_Atomic int32_t *)p, &z, -1);
}

// ---------- fast synchronization primitives (hot in DXVK/GameMaker) ----------
// Same lock word encoding as shim_core/shim_extra: 0 free, -1 writer, >0 readers.
// Releases only issue a futex wake when some thread is actually sleeping.
static long kd_futex_ts(void *addr, int op, int val, const struct timespec *ts)
{
    return syscall(SYS_futex, addr, op, val, ts, NULL, 0);
}
static int kd_srw_waiters, kd_cv_waiters;

static u64 kd_InitializeSRWLock(u64 p) { __atomic_store_n((int32_t *)p, 0, __ATOMIC_RELAXED); return 0; }
static u64 kd_AcquireSRWLockExclusive(u64 p)
{
    int32_t *s = (int32_t *)p, z = 0;
    if (__atomic_compare_exchange_n(s, &z, -1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0;
    for (;;) {
        __atomic_add_fetch(&kd_srw_waiters, 1, __ATOMIC_SEQ_CST);
        int32_t v = __atomic_load_n(s, __ATOMIC_SEQ_CST);
        if (v != 0) kd_futex_ts(s, FUTEX_WAIT_PRIVATE, v, NULL);
        __atomic_sub_fetch(&kd_srw_waiters, 1, __ATOMIC_SEQ_CST);
        z = 0;
        if (__atomic_compare_exchange_n(s, &z, -1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0;
    }
}
static void kd_srw_store_release(int32_t *s)
{
    __atomic_store_n(s, 0, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&kd_srw_waiters, __ATOMIC_SEQ_CST) > 0)
        kd_futex_ts(s, FUTEX_WAKE_PRIVATE, 0x7fffffff, NULL);
}
static u64 kd_ReleaseSRWLockExclusive(u64 p) { kd_srw_store_release((int32_t *)p); return 0; }
static u64 kd_AcquireSRWLockShared(u64 p)
{
    int32_t *s = (int32_t *)p;
    for (;;) {
        int32_t v = __atomic_load_n(s, __ATOMIC_SEQ_CST);
        if (v >= 0) {
            if (__atomic_compare_exchange_n(s, &v, v + 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0;
        } else {
            __atomic_add_fetch(&kd_srw_waiters, 1, __ATOMIC_SEQ_CST);
            v = __atomic_load_n(s, __ATOMIC_SEQ_CST);
            if (v < 0) kd_futex_ts(s, FUTEX_WAIT_PRIVATE, v, NULL);
            __atomic_sub_fetch(&kd_srw_waiters, 1, __ATOMIC_SEQ_CST);
        }
    }
}
static u64 kd_ReleaseSRWLockShared(u64 p)
{
    int32_t *s = (int32_t *)p;
    int32_t old = __atomic_fetch_sub(s, 1, __ATOMIC_SEQ_CST);
    if (old == 1 && __atomic_load_n(&kd_srw_waiters, __ATOMIC_SEQ_CST) > 0)
        kd_futex_ts(s, FUTEX_WAKE_PRIVATE, 0x7fffffff, NULL);
    return 0;
}

typedef struct { u64 dbg; int32_t lock, rec; u64 owner, sem, spin; } kd_cs_t;
static void kd_cs_lock(kd_cs_t *c)
{
    int32_t *l = &c->lock;
    int32_t z = 0;
    if (__atomic_compare_exchange_n(l, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
    while (__atomic_exchange_n(l, 2, __ATOMIC_ACQUIRE) != 0)
        kd_futex_ts(l, FUTEX_WAIT_PRIVATE, 2, NULL);
}
static void kd_cs_unlock(kd_cs_t *c)
{
    int32_t *l = &c->lock;
    if (__atomic_exchange_n(l, 0, __ATOMIC_RELEASE) == 2)
        kd_futex_ts(l, FUTEX_WAKE_PRIVATE, 1, NULL);
}
static u64 kd_InitializeConditionVariable(u64 p) { __atomic_store_n((int32_t *)p, 0, __ATOMIC_RELAXED); __atomic_store_n((int32_t *)p + 1, 0, __ATOMIC_RELAXED); return 0; }
static u64 kd_WakeConditionVariable(u64 p)
{
    __atomic_fetch_add((int32_t *)p, 1, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&kd_cv_waiters, __ATOMIC_SEQ_CST) > 0)
        kd_futex_ts((void *)p, FUTEX_WAKE_PRIVATE, 1, NULL);
    return 0;
}
static u64 kd_WakeAllConditionVariable(u64 p)
{
    __atomic_fetch_add((int32_t *)p, 1, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&kd_cv_waiters, __ATOMIC_SEQ_CST) > 0)
        kd_futex_ts((void *)p, FUTEX_WAKE_PRIVATE, 0x7fffffff, NULL);
    return 0;
}
static u64 kd_SleepConditionVariableCS(u64 cv, u64 csp, u64 ms)
{
    kd_cs_t *c = (kd_cs_t *)csp;
    int32_t seq = __atomic_load_n((int32_t *)cv, __ATOMIC_SEQ_CST);
    int32_t rec = c->rec; u64 owner = c->owner;
    c->rec = 0; c->owner = 0; kd_cs_unlock(c);
    __atomic_add_fetch(&kd_cv_waiters, 1, __ATOMIC_SEQ_CST);
    struct timespec ts = {(u32)ms / 1000, ((u32)ms % 1000) * 1000000L};
    long r = kd_futex_ts((void *)cv, FUTEX_WAIT_PRIVATE, seq, (u32)ms == 0xffffffffu ? NULL : &ts);
    int e = errno;
    __atomic_sub_fetch(&kd_cv_waiters, 1, __ATOMIC_SEQ_CST);
    kd_cs_lock(c); c->owner = owner; c->rec = rec;
    if (r < 0 && e == ETIMEDOUT) { set_last_error(1460); return 0; }
    return 1;
}
static u64 kd_SleepConditionVariableSRW(u64 cv, u64 lockp, u64 ms, u64 flags)
{
    int shared = (u32)flags & 1;
    int32_t *s = (int32_t *)lockp;
    int32_t seq = __atomic_load_n((int32_t *)cv, __ATOMIC_SEQ_CST);
    if (shared) {
        int32_t old = __atomic_fetch_sub(s, 1, __ATOMIC_SEQ_CST);
        if (old == 1 && __atomic_load_n(&kd_srw_waiters, __ATOMIC_SEQ_CST) > 0)
            kd_futex_ts(s, FUTEX_WAKE_PRIVATE, 0x7fffffff, NULL);
    } else kd_srw_store_release(s);
    __atomic_add_fetch(&kd_cv_waiters, 1, __ATOMIC_SEQ_CST);
    struct timespec ts = {(u32)ms / 1000, ((u32)ms % 1000) * 1000000L};
    long r = kd_futex_ts((void *)cv, FUTEX_WAIT_PRIVATE, seq, (u32)ms == 0xffffffffu ? NULL : &ts);
    int e = errno;
    __atomic_sub_fetch(&kd_cv_waiters, 1, __ATOMIC_SEQ_CST);
    if (shared) kd_AcquireSRWLockShared(lockp);
    else kd_AcquireSRWLockExclusive(lockp);
    if (r < 0 && e == ETIMEDOUT) { set_last_error(1460); return 0; }
    return 1;
}

static u64 kd_QueryPerformanceCounter(u64 out)
{
    u64 frq;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frq));
    if (frq) {
        u64 cnt;
        __asm__ volatile("mrs %0, cntvct_el0" : "=r"(cnt));
        if (out) *(u64 *)out = cnt;
        return 1;
    }
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (out) *(u64 *)out = (u64)t.tv_sec * 10000000ull + (u64)t.tv_nsec / 100;
    return 1;
}
static u64 kd_QueryPerformanceFrequency(u64 out)
{
    u64 frq;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frq));
    if (!frq) frq = 10000000;
    if (out) *(u64 *)out = frq;
    return 1;
}

typedef struct { u64 addr; int state; pthread_cond_t cv; } once_slot;
static once_slot once_slots[128];
static pthread_mutex_t once_lock = PTHREAD_MUTEX_INITIALIZER;
static u64 kd_InitOnceExecuteOnce(u64 once, u64 callback, u64 param, u64 ctx)
{
    once_slot *s = NULL;
    pthread_mutex_lock(&once_lock);
    for (int i = 0; i < 128; ++i)
        if (once_slots[i].addr == once) { s = &once_slots[i]; break; }
    if (!s) for (int i = 0; i < 128; ++i)
        if (!once_slots[i].addr) {
            s = &once_slots[i]; s->addr = once; s->state = 0;
            pthread_cond_init(&s->cv, NULL); break;
        }
    if (!s) { pthread_mutex_unlock(&once_lock); return 0; }
    while (s->state == 1) pthread_cond_wait(&s->cv, &once_lock);
    if (s->state == 2) { pthread_mutex_unlock(&once_lock); return 1; }
    s->state = 1;
    pthread_mutex_unlock(&once_lock);
    u64 ok = bx_call((void *)callback, 3, once, param, ctx);
    pthread_mutex_lock(&once_lock);
    s->state = ok ? 2 : 0;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&once_lock);
    return ok ? 1 : 0;
}

static u64 kd_CreateEventExW(u64 sa, u64 name, u64 flags, u64 access)
{
    (void)access;
    int manual = (flags & 1) ? 1 : 0;   // CREATE_EVENT_MANUAL_RESET
    int initial = (flags & 2) ? 1 : 0;  // CREATE_EVENT_INITIAL_SET
    u64 (*fn)(u64, u64, u64, u64) = (void *)find_fn("KERNEL32.dll", "CreateEventW");
    return fn ? fn(sa, manual, initial, name) : 0;
}
static u64 kd_CreateEventExA(u64 sa, u64 name, u64 flags, u64 access)
{
    (void)access;
    int manual = (flags & 1) ? 1 : 0;
    int initial = (flags & 2) ? 1 : 0;
    u64 (*fn)(u64, u64, u64, u64) = (void *)find_fn("KERNEL32.dll", "CreateEventW");
    if (!name) return fn ? fn(sa, manual, initial, 0) : 0;
    WCHAR16 *w = u2w_dup((const char *)name);
    u64 h = fn ? fn(sa, manual, initial, (u64)w) : 0;
    free(w);
    return h;
}
static u64 kd_CreateSemaphoreExW(u64 sa, u64 initial, u64 max, u64 name, u64 flags, u64 access)
{
    (void)flags; (void)access;
    u64 (*fn)(u64, u64, u64, u64) = (void *)find_fn("KERNEL32.dll", "CreateSemaphoreW");
    return fn ? fn(sa, initial, max, name) : 0;
}
u64 kd_WaitForSingleObject(u64 h, u64 ms);
static void kd_ExitThread(u64 code) { kd_exit_thread(code); }

static u64 kd_FreeLibraryWhenCallbackReturns(u64 inst, u64 mod)
{ (void)inst; (void)mod; return 0; }
static u64 kd_CreateThreadpoolWait(u64 cb, u64 ctx, u64 env)
{ (void)cb; (void)ctx; (void)env; return (u64)calloc(1, 16); }
static u64 kd_SetThreadpoolWait(u64 wait, u64 handle, u64 timeout)
{ (void)wait; (void)handle; (void)timeout; return 0; }
static u64 kd_CloseThreadpoolWait(u64 wait) { free((void *)wait); return 0; }

// ---------- code page / locale helpers ----------
static int kd_CompareStringEx(u64 loc, u64 flags, const WCHAR16 *a, int alen,
                              const WCHAR16 *b, int blen, u64 version, u64 reserved, u64 sortkey)
{
    (void)loc; (void)flags; (void)version; (void)reserved; (void)sortkey;
    if (!a || !b) return 0;
    if (alen < 0) alen = (int)wlen(a);
    if (blen < 0) blen = (int)wlen(b);
    int n = alen < blen ? alen : blen;
    for (int i = 0; i < n; ++i)
        if (a[i] != b[i]) return a[i] < b[i] ? 1 : 3;
    return alen == blen ? 2 : alen < blen ? 1 : 3;
}
// Keep the guest profile consistent with GetUserDefaultLCID and GetLocaleInfoW
// in shim_misc.c. Locale names and geographic codes below are ASCII in UTF-16.
enum { US_ENGLISH = 0x409, NEUTRAL_ENGLISH = 9, INVARIANT = 0x7f,
       ALLOW_NEUTRAL = 0x08000000, GEO_US = 244, GEO_NORTH_AMERICA = 23581 };

static int nls_error(u32 code)
{
    set_last_error(code);
    return 0;
}

static int nls_string(const char *value, WCHAR16 *out, int cap)
{
    int need = (int)strlen(value) + 1;
    if (!cap) return need;
    if (!out || cap < 0) return nls_error(87);
    if (cap < need) return nls_error(ERROR_INSUFFICIENT_BUFFER);
    for (int i = 0; i < need; ++i) out[i] = (WCHAR16)value[i];
    return need;
}

static int locale_matches(const WCHAR16 *name, const char *lower)
{
    while (*lower) {
        if (*name > 127 || tolower(*name) != *lower) return 0;
        ++name;
        ++lower;
    }
    return !*name;
}

static u32 locale_id(const WCHAR16 *name, u32 flags)
{
    if (!name || locale_matches(name, "en-us") || locale_matches(name, "!x-sys-default-locale"))
        return US_ENGLISH;
    if (!*name) return INVARIANT;
    if (locale_matches(name, "en")) return flags & ALLOW_NEUTRAL ? NEUTRAL_ENGLISH : US_ENGLISH;
    return 0;
}

static u32 kd_LocaleNameToLCID(const WCHAR16 *name, u32 flags)
{
    if (flags & ~ALLOW_NEUTRAL) return nls_error(1004);
    u32 id = locale_id(name, flags);
    return id ? id : nls_error(87);
}

static int kd_LCIDToLocaleName(u32 id, WCHAR16 *out, int cap, u32 flags)
{
    if (flags & ~ALLOW_NEUTRAL) return nls_error(1004);
    switch (id) {
    case INVARIANT: return nls_string("", out, cap);
    case NEUTRAL_ENGLISH: if (flags & ALLOW_NEUTRAL) return nls_string("en", out, cap);
        /* fall through */
    case 0x400: case 0x800: case US_ENGLISH: return nls_string("en-US", out, cap);
    default: return nls_error(87);
    }
}

static int kd_ResolveLocaleName(const WCHAR16 *name, WCHAR16 *out, int cap)
{
    return nls_string(locale_id(name, 0) == US_ENGLISH ? "en-US" : "", out, cap);
}

static int kd_GetUserDefaultLocaleName(WCHAR16 *out, int cap)
{
    if (!out || cap < 6) return nls_error(266); // ERROR_CANNOT_COPY
    return nls_string("en-US", out, cap);
}

static int kd_GetUserPreferredUILanguages(u32 flags, u32 *count, WCHAR16 *out, u32 *size)
{
    if (!count || !size) return nls_error(87);
    if (flags && flags != 4 && flags != 8) return nls_error(1004);
    const char *language = flags == 4 ? "0409" : "en-US";
    u32 cap = *size, need = (u32)strlen(language) + 2;
    *count = 1;
    *size = need;
    if (!out && !cap) return 1;
    if (!out || cap < need) return nls_error(ERROR_INSUFFICIENT_BUFFER);
    nls_string(language, out, need - 1);
    out[need - 1] = 0; // MULTI_SZ ends in two NULs
    return 1;
}

static int kd_GetUserGeoID(u32 kind)
{
    if (kind == 16) return GEO_US;
    if (kind == 14) return GEO_NORTH_AMERICA;
    set_last_error(87);
    return -1;
}

static int kd_GetGeoInfoW(int id, u32 type, WCHAR16 *out, int cap, u16 language)
{
    (void)language;
    if (id != GEO_US) return nls_error(87);
    const char *value;
    switch (type) {
    case 1: case 18: value = "244"; break;
    case 4: case 17: value = "US"; break;
    case 5: value = "USA"; break;
    case 6: value = "en-us"; break;
    case 8: value = "United States"; break;
    case 9: value = "United States of America"; break;
    case 12: value = "840"; break;
    case 13: value = "23581"; break;
    case 14: value = "1"; break;
    case 15: value = "USD"; break;
    case 16: value = "$"; break;
    default: return nls_error(1004);
    }
    return nls_string(value, out, cap);
}

static u64 kd_GetLocaleInfoEx(const WCHAR16 *loc, u32 type, WCHAR16 *buf, int cch)
{
    u32 id = locale_id(loc, 0);
    if (!id || cch < 0 || (cch && !buf)) return nls_error(87);
    if (id == INVARIANT && (type & 0xffff) == 0x5c) return nls_string("", buf, cch);
    u64 (*info)(u64, u64, u64, u64) = find_fn("KERNEL32.dll", "GetLocaleInfoW");
    return info ? info(id, type, (u64)buf, cch) : 0;
}

// ---------- time conversions ----------
typedef struct { u16 year, month, dayofweek, day, hour, minute, second, ms; } systime_t;
static u64 kd_GetLocalTime(systime_t *out)
{
    struct timespec now;
    struct tm local;
    if (out && !clock_gettime(CLOCK_REALTIME, &now) && localtime_r(&now.tv_sec, &local))
        *out = (systime_t){local.tm_year + 1900, local.tm_mon + 1, local.tm_wday,
                           local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec,
                           now.tv_nsec / 1000000};
    return 0;
}
static int filetime_to_systime(u64 ft, systime_t *st)
{
    if (!st) return 0;
    u64 ticks = ft / 10000ull; // ms since 1601
    u64 ms = ticks % 1000; ticks /= 1000;
    u64 secs = ticks;
    // days since 1601-01-01 (civil algorithm)
    u64 days = secs / 86400; u64 rem = secs % 86400;
    st->hour = rem / 3600; rem %= 3600;
    st->minute = rem / 60; st->second = rem % 60;
    st->ms = (u16)ms;
    u64 z = days + 11644473600ull / 86400; // days since 1970
    // Howard Hinnant civil_from_days
    z += 719468;
    u64 era = z / 146097; unsigned doe = z % 146097;
    unsigned yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;
    u64 y = yoe + era * 400;
    unsigned doy = doe - (365*yoe + yoe/4 - yoe/100);
    unsigned mp = (5*doy + 2) / 153;
    unsigned d = doy - (153*mp + 2)/5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);
    st->year = (u16)y; st->month = (u16)m; st->day = (u16)d;
    // 1970-01-01 was Thursday (4)
    st->dayofweek = (u16)((days + 4) % 7);
    return 1;
}
static u64 kd_FileTimeToSystemTime(u64 ft, u64 out)
{ return filetime_to_systime(*(u64 *)ft, (systime_t *)out); }
static u64 kd_SystemTimeToTzSpecificLocalTime(u64 tz, u64 utc, u64 local)
{
    (void)tz; if (utc && local) memcpy((void *)local, (void *)utc, 16); return 1;
}
static u64 kd_GetTimeFormatW(u64 loc, u64 flags, u64 st, const WCHAR16 *fmt, WCHAR16 *buf, int cch)
{
    (void)loc; (void)flags; (void)st; (void)fmt;
    if (buf && cch > 0) { buf[0] = 0; }
    return 0;
}
static u64 kd_ExpandEnvironmentStringsW(const WCHAR16 *src, WCHAR16 *dst, u64 n)
{
    size_t len = src ? wlen(src) : 0;
    if (dst && n) { size_t c = len < n - 1 ? len : n - 1; for (size_t i = 0; i < c; ++i) dst[i] = src[i]; dst[c] = 0; }
    return len + 1;
}

// ---------- file helpers ----------
static u64 kd_MoveFileA(const char *src, const char *dst)
{
    char *a = map_path(u2w_dup(src)), *b = map_path(u2w_dup(dst));
    int ok = rename(a, b) == 0;
    free(a); free(b);
    return ok;
}
static u64 kd_MoveFileW(const WCHAR16 *src, const WCHAR16 *dst)
{
    char *a = map_path(src), *b = map_path(dst);
    int ok = rename(a, b) == 0;
    free(a); free(b);
    return ok;
}
static u64 kd_MoveFileExW(const WCHAR16 *src, const WCHAR16 *dst, u64 flags)
{ (void)flags; return kd_MoveFileW(src, dst); }
static u64 kd_GetFileSize(u64 h, u64 high)
{
    hobj_t *o = h_get(h); if (!o || o->fd < 0) { if (high) *(u32 *)high = 0; return 0xFFFFFFFF; }
    struct stat st; if (fstat(o->fd, &st)) { if (high) *(u32 *)high = 0; return 0xFFFFFFFF; }
    if (high) *(u32 *)high = (u32)((u64)st.st_size >> 32);
    return (u32)st.st_size;
}
static u64 kd_GetFileInformationByHandle(u64 h, u64 info)
{
    hobj_t *o = h_get(h); if (!o || !info) return 0;
    memset((void *)info, 0, 52);
    struct stat st; if (o->fd >= 0 && !fstat(o->fd, &st)) {
        *(u32 *)(info + 28) = (u32)((u64)st.st_size >> 32);
        *(u32 *)(info + 32) = (u32)st.st_size;
    }
    return 1;
}
static u64 kd_GetFinalPathNameByHandleW(u64 h, WCHAR16 *buf, u64 len, u64 flags)
{ (void)h; (void)buf; (void)len; (void)flags; set_last_error(1); return 0; }
static u64 kd_GetDriveTypeW(const WCHAR16 *root) { (void)root; return 3; }
static u64 kd_PeekNamedPipe(u64 h, u64 buf, u64 len, u64 avail, u64 left, u64 msg)
{ (void)h; (void)buf; (void)len; (void)avail; (void)left; (void)msg; return 0; }
static u64 kd_SetErrorMode(u64 mode) { (void)mode; return 0; }
static u64 kd_SetPriorityClass(u64 h, u64 cls) { (void)h; (void)cls; return 1; }
static u64 kd_SetProcessInformation(u64 h, u64 cls, u64 info, u64 sz)
{ (void)h; (void)cls; (void)info; (void)sz; return 1; }
// ---------- waitable timers (GM's per-thread sleep helper uses these) ----------
#define KD_MAX_TIMERS 64
typedef struct {
    u64 handle;
    int used, thread_started, armed, period_ms;
    u64 gen;
    struct timespec due;
    pthread_cond_t cv;
} kd_timer_t;
static kd_timer_t kd_timers[KD_MAX_TIMERS];
static pthread_mutex_t kd_timer_lock = PTHREAD_MUTEX_INITIALIZER;
static void *kd_timer_worker(void *arg)
{
    kd_timer_t *t = arg;
    pthread_mutex_lock(&kd_timer_lock);
    for (;;) {
        while (!t->armed) pthread_cond_wait(&t->cv, &kd_timer_lock);
        int r = pthread_cond_timedwait(&t->cv, &kd_timer_lock, &t->due);
        if (!t->armed || r != ETIMEDOUT) continue;
        u64 h = t->handle;
        if (t->period_ms > 0) {
            clock_gettime(CLOCK_REALTIME, &t->due);
            kd_ts_add_ns(&t->due, (int64_t)t->period_ms * 1000000ll);
        } else t->armed = 0;
        // Signal under kd_timer_lock so SetWaitableTimer's ResetEvent cannot
        // interleave with this signal.
        u64 (*se)(u64) = (void *)find_fn("KERNEL32.dll", "SetEvent");
        if (se) se(h);
    }
    return NULL;
}
static u64 kd_CreateWaitableTimerW(u64 sa, u64 manual, const WCHAR16 *name)
{
    (void)name;
    u64 (*ce)(u64, u64, u64, u64) = (void *)find_fn("KERNEL32.dll", "CreateEventW");
    u64 h = ce ? ce(sa, manual ? 1 : 0, 0, 0) : 0;
    if (!h) return 0;
    pthread_mutex_lock(&kd_timer_lock);
    kd_timer_t *slot = NULL;
    for (int i = 0; i < KD_MAX_TIMERS; ++i)
        if (!kd_timers[i].used) { slot = &kd_timers[i]; break; }
    if (slot) {
        memset(slot, 0, sizeof *slot);
        slot->used = 1; slot->handle = h; slot->gen = 1;
        pthread_cond_init(&slot->cv, NULL);
    }
    pthread_mutex_unlock(&kd_timer_lock);
    fprintf(stderr, "[kd] CreateWaitableTimerW manual=%llu -> %llx%s\n",
            (unsigned long long)manual, (unsigned long long)h, slot ? "" : " (table full)");
    return h;
}
static u64 kd_SetWaitableTimer(u64 h, u64 due, u64 period, u64 completion, u64 arg, u64 resume)
{
    (void)arg; (void)resume;
    if (completion) {
        // Completion-routine timers (GM's frame pacer) rely on APCs; not emulated.
        return 1;
    }
    if (!due) return 0;
    int64_t d = *(int64_t *)due;
    int32_t p = (int32_t)period;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    if (d < 0) kd_ts_add_ns(&ts, -d * 100ll);
    else {
        u64 ft = (u64)d;
        u64 unix100 = ft > 116444736000000000ull ? ft - 116444736000000000ull : 0;
        ts.tv_sec = (time_t)(unix100 / 10000000ull);
        ts.tv_nsec = (long)((unix100 % 10000000ull) * 100ull);
    }
    pthread_mutex_lock(&kd_timer_lock);
    kd_timer_t *t = NULL;
    for (int i = 0; i < KD_MAX_TIMERS; ++i)
        if (kd_timers[i].used && kd_timers[i].handle == h) { t = &kd_timers[i]; break; }
    if (!t) { pthread_mutex_unlock(&kd_timer_lock); return 0; }
    t->due = ts;
    t->period_ms = p > 0 ? p : 0;
    t->gen++;
    t->armed = 1;
    // A waitable timer starts non-signaled each time it is armed.
    u64 (*re)(u64) = (void *)find_fn("KERNEL32.dll", "ResetEvent");
    if (re) re(h);
    int need_thread = !t->thread_started;
    if (need_thread) t->thread_started = 1;
    pthread_cond_broadcast(&t->cv);
    pthread_mutex_unlock(&kd_timer_lock);
    if (need_thread) {
        pthread_t th; pthread_attr_t at; pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        pthread_attr_setstacksize(&at, 128 * 1024);
        if (pthread_create(&th, &at, kd_timer_worker, t)) {
            pthread_mutex_lock(&kd_timer_lock); t->thread_started = 0; pthread_mutex_unlock(&kd_timer_lock);
            return 0;
        }
        pthread_attr_destroy(&at);
    }
    return 1;
}
static u64 kd_HeapWalk(u64 h, u64 entry) { (void)h; (void)entry; return 0; }
static u64 kd_HeapValidate(u64 h, u64 flags, u64 ptr) { (void)h; (void)flags; (void)ptr; return 1; }
static u64 kd_K32GetProcessMemoryInfo(u64 h, u64 out, u64 sz)
{ (void)h; if (out && sz) memset((void *)out, 0, sz); return 0; }
static u64 kd_FormatMessageA(u64 flags, u64 src, u64 id, u64 lang, char *buf, u64 size, u64 args)
{
    (void)flags; (void)src; (void)lang; (void)args;
    if (!buf || !size) return 0;
    char msg[32]; int n = snprintf(msg, sizeof msg, "error %u", (u32)id);
    if ((u64)n >= size) n = (int)size - 1;
    memcpy(buf, msg, (size_t)n); buf[n] = 0;
    return (u64)n;
}

// ---------- OLE / WASAPI (MMDeviceEnumerator -> IMMDevice -> IAudioClient -> IAudioRenderClient) ----------
typedef struct { u32 a; u16 b, c; u8 d[8]; } guid_t;
static const guid_t CLSID_MMDeviceEnumerator = {0xbcde0395, 0xe52f, 0x467c, {0x8e,0x3d,0xc4,0x57,0x92,0x91,0x69,0x2e}};
static const guid_t IID_IMMDeviceEnumerator = {0xa95664d2, 0x9614, 0x4f35, {0xa7,0x46,0xde,0x8d,0xb6,0x36,0x17,0xe6}};
static const guid_t IID_IUnknown = {0x00000000, 0x0000, 0x0000, {0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const guid_t IID_IMMDevice = {0xd666063f, 0x1587, 0x4e43, {0x81,0xf1,0xb9,0x48,0xe8,0x07,0x36,0x3f}};
static const guid_t IID_IAudioClient = {0x1cb9ad4c, 0xdbfa, 0x4c32, {0xb1,0x78,0xc2,0xf5,0x68,0xa7,0x03,0xb2}};
static const guid_t IID_IAudioRenderClient = {0xf294acfc, 0x3146, 0x4483, {0xa7,0xbf,0xad,0xdc,0xa7,0xc2,0x60,0xe2}};

void kd_shim_set_event(u64 h)
{
    u64 (*se)(u64) = (void *)find_fn("KERNEL32.dll", "SetEvent");
    if (se) se(h);
}
static const char *guid_fmt(const void *g, char *buf, size_t n)
{
    const u8 *b = g;
    snprintf(buf, n, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        b[3],b[2],b[1],b[0], b[5],b[4], b[7],b[6], b[8],b[9], b[10],b[11],b[12],b[13],b[14],b[15]);
    return buf;
}

typedef struct { void **vt; } com_obj;
static bx_import_t mm_enum_methods[], mm_dev_methods[], mm_client_methods[], mm_render_methods[];
static void *mm_enum_vt[8], *mm_dev_vt[7], *mm_client_vt[15], *mm_render_vt[5];
static com_obj mm_enumerator, mm_dev, mm_client, mm_render;
static pthread_once_t mm_once = PTHREAD_ONCE_INIT;
static void *collection_vt[5], *properties_vt[8];
static com_obj render_devices, empty_devices, render_properties;
static const guid_t collection_iid = {0x0bd7a1be,0x7a1a,0x44db,{0x83,0x97,0xcc,0x53,0x92,0x38,0x7b,0x5e}};
static const guid_t properties_iid = {0x886d8eeb,0x8cf2,0x4446,{0x8d,0x02,0xcd,0xba,0x1d,0xbd,0xcf,0x99}};

// --- IMMDeviceEnumerator ---
static u64 mm_QI(u64 self, u64 riid, u64 ppv)
{
    if (ppv) *(u64 *)ppv = 0;
    if (!riid || !ppv) return 0x80070057;
    if (!memcmp((void *)riid, &IID_IUnknown, 16) || !memcmp((void *)riid, &IID_IMMDeviceEnumerator, 16)) {
        *(u64 *)ppv = self; return 0;
    }
    return 0x80004002;
}
static u64 mm_AddRef(u64 self) { (void)self; return 1; }
static u64 mm_Release(u64 self) { (void)self; return 1; }
static u64 mm_EnumAudioEndpoints(u64 self, u64 flow, u64 mask, u64 out)
{
    (void)self;
    if (!out) return 0x80004003;
    *(u64 *)out = 0;
    if ((u32)flow > 2) return 0x80070057;
    // One active render endpoint, no capture or inactive endpoints.
    *(u64 *)out = (u64)((u32)flow != 1 && (mask & 1) ? &render_devices : &empty_devices);
    return 0;
}
static u64 mm_GetDefaultAudioEndpoint(u64 self, u64 flow, u64 role, u64 out)
{
    (void)self; (void)role;
    if (!out) return 0x80004003;
    *(u64 *)out = 0;
    if ((u32)flow != 0) return 0x80070490;
    fprintf(stderr, "[kd] GetDefaultAudioEndpoint -> IMMDevice\n");
    if (out) *(u64 *)out = (u64)&mm_dev;
    return 0;
}
static u64 mm_GetDevice(u64 self, u64 id, u64 out)
{
    (void)self;
    if (!out || !id) return 0x80004003;
    *(u64 *)out = kd_audio_render_id((const u16 *)id) ? (u64)&mm_dev : 0;
    return *(u64 *)out ? 0 : 0x80070490;
}
static u64 mm_RegisterCallback(u64 self, u64 cb) { (void)self; (void)cb; return 0; }
static u64 mm_UnregisterCallback(u64 self, u64 cb) { (void)self; (void)cb; return 0; }

// --- IMMDevice ---
static u64 dev_QI(u64 self, u64 riid, u64 ppv)
{
    if (ppv) *(u64 *)ppv = 0;
    if (!riid || !ppv) return 0x80070057;
    if (!memcmp((void *)riid, &IID_IUnknown, 16) || !memcmp((void *)riid, &IID_IMMDevice, 16)) {
        *(u64 *)ppv = self; return 0;
    }
    return 0x80004002;
}
static u64 dev_AddRef(u64 self) { (void)self; return 1; }
static u64 dev_Release(u64 self) { (void)self; return 1; }
static u64 dev_Activate(u64 self, u64 iid, u64 ctx, u64 params, u64 out)
{
    (void)self; (void)ctx; (void)params;
    if (out) *(u64 *)out = 0;
    if (!iid || !out) return 0x80070057;
    if (!memcmp((void *)iid, &IID_IAudioClient, 16)) {
        fprintf(stderr, "[kd] IMMDevice::Activate(IAudioClient) -> IAudioClient\n");
        *(u64 *)out = (u64)&mm_client;
        return 0;
    }
    char b[40]; guid_fmt((void *)iid, b, sizeof b);
    fprintf(stderr, "[kd] IMMDevice::Activate(%s) -> E_NOINTERFACE\n", b);
    return 0x80004002;
}
static u64 dev_OpenPropertyStore(u64 self, u64 access, u64 out)
{
    (void)self;
    if (!out) return 0x80004003;
    *(u64 *)out = 0;
    if (access & 3) return 0x80070005;
    *(u64 *)out = (u64)&render_properties;
    return 0;
}
static u64 dev_GetId(u64 self, u64 out)
{ (void)self; if (!out) return 0x80004003; *(u64 *)out = (u64)u2w_dup(KD_RENDER_ID); return 0; }
static u64 dev_GetState(u64 self, u64 out)
{ (void)self; if (out) *(u32 *)out = 1; return 0; }

// --- IAudioClient ---
static const u8 kd_ksd_float[16] = {0x03,0,0,0, 0,0,0x10,0, 0x80,0,0,0xaa, 0,0x38,0x9b,0x71};
static u64 cl_QI(u64 self, u64 riid, u64 ppv)
{
    if (ppv) *(u64 *)ppv = 0;
    if (!riid || !ppv) return 0x80070057;
    if (!memcmp((void *)riid, &IID_IUnknown, 16) || !memcmp((void *)riid, &IID_IAudioClient, 16)) {
        *(u64 *)ppv = self; return 0;
    }
    return 0x80004002;
}
static u64 cl_AddRef(u64 self) { (void)self; return 1; }
static u64 cl_Release(u64 self) { (void)self; return 1; }
static u64 cl_Initialize(u64 self, u64 share, u64 flags, u64 dur, u64 periodicity, u64 fmt, u64 guid)
{
    (void)self; (void)guid;
    fprintf(stderr, "[kd] IAudioClient::Initialize share=%llu flags=0x%llx dur=%lld periodicity=%lld fmt=%llx\n",
            (unsigned long long)share, (unsigned long long)flags, (long long)dur,
            (long long)periodicity, (unsigned long long)fmt);
    int r = kd_audio_init((const void *)fmt, dur);
    if (r) fprintf(stderr, "[kd] IAudioClient::Initialize -> AUDCLNT_E_UNSUPPORTED_FORMAT\n");
    return r ? 0x88890008 : 0;
}
static u64 cl_GetBufferSize(u64 self, u64 out)
{ (void)self; if (out) *(u32 *)out = kd_audio_buffer_frames(); return 0; }
static u64 cl_GetStreamLatency(u64 self, u64 out)
{ (void)self; if (out) *(u64 *)out = 100000; return 0; }
static u64 cl_GetCurrentPadding(u64 self, u64 out)
{ (void)self; if (out) *(u32 *)out = kd_audio_padding(); return 0; }
static u64 cl_IsFormatSupported(u64 self, u64 share, u64 fmt, u64 closest)
{
    (void)self; (void)share;
    if (closest) *(u64 *)closest = 0;
    fprintf(stderr, "[kd] IAudioClient::IsFormatSupported fmt=%llx -> S_OK\n", (unsigned long long)fmt);
    return fmt ? 0 : 0x80070057;
}
static u64 cl_GetMixFormat(u64 self, u64 out)
{
    (void)self;
    if (!out) return 0x80070057;
    u8 *p = calloc(1, 40);
    if (!p) return 0x8007000e;
    *(u16 *)(p + 0) = 0xfffe;
    *(u16 *)(p + 2) = 2;
    *(u32 *)(p + 4) = 44100;
    *(u32 *)(p + 8) = 44100u * 8;
    *(u16 *)(p + 12) = 8;
    *(u16 *)(p + 14) = 32;
    *(u16 *)(p + 16) = 22;
    *(u16 *)(p + 18) = 32;
    *(u32 *)(p + 20) = 3;
    memcpy(p + 24, kd_ksd_float, 16);
    *(u64 *)out = (u64)p;
    fprintf(stderr, "[kd] IAudioClient::GetMixFormat -> 44100 Hz stereo float32 (WAVEFORMATEXTENSIBLE)\n");
    return 0;
}
static u64 cl_GetDevicePeriod(u64 self, u64 defp, u64 minp)
{ (void)self; if (defp) *(u64 *)defp = 100000; if (minp) *(u64 *)minp = 30000; return 0; }
static u64 cl_Start(u64 self) { (void)self; kd_audio_start(); return 0; }
static u64 cl_Stop(u64 self) { (void)self; kd_audio_stop(); return 0; }
static u64 cl_Reset(u64 self) { (void)self; kd_audio_reset(); return 0; }
static u64 cl_SetEventHandle(u64 self, u64 h) { (void)self; kd_audio_set_event(h); return 0; }
static u64 cl_GetService(u64 self, u64 riid, u64 out)
{
    (void)self;
    if (out) *(u64 *)out = 0;
    if (!riid || !out) return 0x80070057;
    if (!memcmp((void *)riid, &IID_IAudioRenderClient, 16)) {
        fprintf(stderr, "[kd] IAudioClient::GetService(IAudioRenderClient) -> IAudioRenderClient\n");
        *(u64 *)out = (u64)&mm_render;
        return 0;
    }
    char b[40]; guid_fmt((void *)riid, b, sizeof b);
    fprintf(stderr, "[kd] IAudioClient::GetService(%s) -> E_NOINTERFACE\n", b);
    return 0x80004002;
}

// --- IAudioRenderClient ---
static u64 rc_QI(u64 self, u64 riid, u64 ppv)
{
    if (ppv) *(u64 *)ppv = 0;
    if (!riid || !ppv) return 0x80070057;
    if (!memcmp((void *)riid, &IID_IUnknown, 16) || !memcmp((void *)riid, &IID_IAudioRenderClient, 16)) {
        *(u64 *)ppv = self; return 0;
    }
    return 0x80004002;
}
static u64 rc_AddRef(u64 self) { (void)self; return 1; }
static u64 rc_Release(u64 self) { (void)self; return 1; }
static u64 rc_GetBuffer(u64 self, u64 frames, u64 out)
{
    (void)self;
    static int logged;
    if (!out) return 0x80070057;
    u8 *p = kd_audio_get_buffer((u32)frames);
    if (!p) {
        if (!logged) { logged = -1; fprintf(stderr, "[kd] IAudioRenderClient::GetBuffer invalid frames=%llu\n", (unsigned long long)frames); }
        return 0x80070057;
    }
    *(u64 *)out = (u64)p;
    if (!logged) { logged = 1; fprintf(stderr, "[kd] IAudioRenderClient::GetBuffer frames=%llu -> %p\n", (unsigned long long)frames, p); }
    return 0;
}
static u64 rc_ReleaseBuffer(u64 self, u64 frames, u64 flags)
{
    (void)self;
    static int logged;
    kd_audio_release_buffer((u32)frames);
    if (!logged) { logged = 1; fprintf(stderr, "[kd] IAudioRenderClient::ReleaseBuffer frames=%llu flags=%llu\n", (unsigned long long)frames, (unsigned long long)flags); }
    return 0;
}

static bx_import_t mm_enum_methods[] = {
    {"ole32.dll", "QueryInterface", (void *)mm_QI, 0},
    {"ole32.dll", "AddRef", (void *)mm_AddRef, 0},
    {"ole32.dll", "Release", (void *)mm_Release, 0},
    {"ole32.dll", "EnumAudioEndpoints", (void *)mm_EnumAudioEndpoints, 0},
    {"ole32.dll", "GetDefaultAudioEndpoint", (void *)mm_GetDefaultAudioEndpoint, 0},
    {"ole32.dll", "GetDevice", (void *)mm_GetDevice, 0},
    {"ole32.dll", "RegisterEndpointNotificationCallback", (void *)mm_RegisterCallback, 0},
    {"ole32.dll", "UnregisterEndpointNotificationCallback", (void *)mm_UnregisterCallback, 0},
    {0}
};
static bx_import_t mm_dev_methods[] = {
    {"ole32.dll", "Dev_QueryInterface", (void *)dev_QI, 0},
    {"ole32.dll", "Dev_AddRef", (void *)dev_AddRef, 0},
    {"ole32.dll", "Dev_Release", (void *)dev_Release, 0},
    {"ole32.dll", "Activate", (void *)dev_Activate, 0},
    {"ole32.dll", "OpenPropertyStore", (void *)dev_OpenPropertyStore, 0},
    {"ole32.dll", "GetId", (void *)dev_GetId, 0},
    {"ole32.dll", "GetState", (void *)dev_GetState, 0},
    {0}
};
static bx_import_t mm_client_methods[] = {
    {"ole32.dll", "Cl_QueryInterface", (void *)cl_QI, 0},
    {"ole32.dll", "Cl_AddRef", (void *)cl_AddRef, 0},
    {"ole32.dll", "Cl_Release", (void *)cl_Release, 0},
    {"ole32.dll", "Initialize", (void *)cl_Initialize, 0},
    {"ole32.dll", "GetBufferSize", (void *)cl_GetBufferSize, 0},
    {"ole32.dll", "GetStreamLatency", (void *)cl_GetStreamLatency, 0},
    {"ole32.dll", "GetCurrentPadding", (void *)cl_GetCurrentPadding, 0},
    {"ole32.dll", "IsFormatSupported", (void *)cl_IsFormatSupported, 0},
    {"ole32.dll", "GetMixFormat", (void *)cl_GetMixFormat, 0},
    {"ole32.dll", "GetDevicePeriod", (void *)cl_GetDevicePeriod, 0},
    {"ole32.dll", "Start", (void *)cl_Start, 0},
    {"ole32.dll", "Stop", (void *)cl_Stop, 0},
    {"ole32.dll", "Reset", (void *)cl_Reset, 0},
    {"ole32.dll", "SetEventHandle", (void *)cl_SetEventHandle, 0},
    {"ole32.dll", "GetService", (void *)cl_GetService, 0},
    {0}
};
static bx_import_t mm_render_methods[] = {
    {"ole32.dll", "Rc_QueryInterface", (void *)rc_QI, 0},
    {"ole32.dll", "Rc_AddRef", (void *)rc_AddRef, 0},
    {"ole32.dll", "Rc_Release", (void *)rc_Release, 0},
    {"ole32.dll", "GetBuffer", (void *)rc_GetBuffer, 0},
    {"ole32.dll", "ReleaseBuffer", (void *)rc_ReleaseBuffer, 0},
    {0}
};
// IMMDeviceCollection and read-only IPropertyStore for the AAudio route.
static u64 endpoint_qi(u64 self, const guid_t *iid, u64 *out)
{
    if (!iid || !out) return 0x80004003;
    const guid_t *type = self == (u64)&render_properties ? &properties_iid : &collection_iid;
    *out = !memcmp(iid, type, 16) || !memcmp(iid, &IID_IUnknown, 16) ? self : 0;
    return *out ? 0 : 0x80004002;
}
static u64 device_count(u64 self, u32 *out)
{
    if (!out) return 0x80004003;
    *out = self == (u64)&render_devices;
    return 0;
}
static u64 device_item(u64 self, u32 index, u64 *out)
{
    if (!out) return 0x80004003;
    *out = self == (u64)&render_devices && !index ? (u64)&mm_dev : 0;
    return *out ? 0 : 0x80070057;
}
typedef struct { guid_t fmt; u32 id; } property_key;
static const property_key render_keys[] = {
    {{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14}, // friendly name
    {{0xf19f064d,0x082c,0x4e27,{0xbc,0x73,0x68,0x82,0xa1,0xbb,0x8e,0x4c}},0}, // device format
    {{0x1da5d803,0xd492,0x4edd,{0x8c,0x23,0xe0,0xc0,0xff,0xee,0x7f,0x0e}},3}  // speaker mask
};
static u64 property_count(u64 self, u32 *out)
{
    (void)self;
    if (!out) return 0x80004003;
    *out = sizeof render_keys / sizeof *render_keys;
    return 0;
}
static u64 property_at(u64 self, u32 index, property_key *out)
{
    (void)self;
    if (!out) return 0x80004003;
    if (index >= sizeof render_keys / sizeof *render_keys) return 0x80070057;
    *out = render_keys[index];
    return 0;
}
static u64 property_value(u64 self, const property_key *key, u64 *pv)
{
    (void)self;
    if (!pv || !key) return 0x80004003;
    // Win64 PROPVARIANT has an 8-byte header followed by a 16-byte union.
    memset(pv, 0, 24);
    if (!memcmp(key, render_keys, sizeof *key)) {
        pv[0] = 31; // VT_LPWSTR
        pv[1] = (u64)u2w_dup("Android audio output");
    } else if (!memcmp(key, render_keys + 1, sizeof *key)) {
        u64 hr = cl_GetMixFormat(0, (u64)&pv[2]);
        if (hr) return hr;
        pv[0] = 65; // VT_BLOB
        pv[1] = 40;
    } else if (!memcmp(key, render_keys + 2, sizeof *key)) {
        pv[0] = 19; // VT_UI4
        pv[1] = 3;
    }
    return 0; // VT_EMPTY for absent properties
}
static u64 property_readonly(void) { return 0x80070005; }
#define MM_FN(fn) {"ole32.dll", #fn, (void *)fn, 0}
static bx_import_t collection_methods[] = {
    MM_FN(endpoint_qi), MM_FN(mm_AddRef), MM_FN(mm_Release), MM_FN(device_count), MM_FN(device_item), {0}
};
static bx_import_t property_methods[] = {
    MM_FN(endpoint_qi), MM_FN(mm_AddRef), MM_FN(mm_Release), MM_FN(property_count), MM_FN(property_at),
    MM_FN(property_value), MM_FN(property_readonly), MM_FN(property_readonly), {0}
};
#undef MM_FN

static void mm_build_vt(void **vt, bx_import_t *methods)
{
    for (size_t i = 0; methods[i].name; ++i) vt[i] = bx_import_bridge(&methods[i]);
}
static void mm_init(void)
{
    mm_build_vt(collection_vt, collection_methods);
    mm_build_vt(properties_vt, property_methods);
    render_devices.vt = empty_devices.vt = collection_vt;
    render_properties.vt = properties_vt;
    mm_build_vt(mm_enum_vt, mm_enum_methods);
    mm_build_vt(mm_dev_vt, mm_dev_methods);
    mm_build_vt(mm_client_vt, mm_client_methods);
    mm_build_vt(mm_render_vt, mm_render_methods);
    mm_enumerator.vt = mm_enum_vt;
    mm_dev.vt = mm_dev_vt;
    mm_client.vt = mm_client_vt;
    mm_render.vt = mm_render_vt;
}
static u64 kd_CoInitialize(u64 reserved) { (void)reserved; return 0; }
static u64 kd_CoInitializeEx(u64 reserved, u64 coinit) { (void)reserved; (void)coinit; return 0; }
static u64 kd_CoCreateInstance(u64 clsid, u64 outer, u64 ctx, u64 riid, u64 out)
{
    (void)outer; (void)ctx;
    if (out) *(u64 *)out = 0;
    if (clsid && !memcmp((void *)clsid, &CLSID_MMDeviceEnumerator, sizeof(guid_t))) {
        pthread_once(&mm_once, mm_init);
        if (riid && memcmp((void *)riid, &IID_IMMDeviceEnumerator, sizeof(guid_t)) &&
            memcmp((void *)riid, &IID_IUnknown, sizeof(guid_t)))
            return 0x80004002;
        if (out) *(u64 *)out = (u64)&mm_enumerator;
        fprintf(stderr, "[kd] CoCreateInstance(MMDeviceEnumerator) -> enumerator\n");
        return 0;
    }
    fprintf(stderr, "[kd] CoCreateInstance unknown clsid=%08x\n", clsid ? *(u32 *)clsid : 0);
    return 0x80004005;
}
static u64 kd_CoCreateFreeThreadedMarshaler(u64 outer, u64 out)
{ (void)outer; if (out) *(u64 *)out = 0; return 0x80004005; }
static u64 kd_PropVariantClear(u64 pv)
{
    if (!pv) return 0x80004003;
    u64 *value = (u64 *)pv;
    if (*(u16 *)pv == 31) free((void *)value[1]);
    if (*(u16 *)pv == 65) free((void *)value[2]);
    memset(value, 0, 24);
    return 0;
}

// ---------- registry / crypto / misc ----------
static u64 kd_RegOpenKeyExW(u64 hk, const WCHAR16 *sub, u64 opt, u64 sam, u64 out)
{ (void)hk; (void)sub; (void)opt; (void)sam; if (out) *(u64 *)out = 0; return 2; }
static u64 kd_RegOpenKeyExA(u64 hk, const char *sub, u64 opt, u64 sam, u64 out)
{ (void)hk; (void)sub; (void)opt; (void)sam; if (out) *(u64 *)out = 0; return 2; }
static u64 kd_RegQueryValueExW(u64 hk, const WCHAR16 *name, u64 res, u64 type, u64 data, u64 size)
{ (void)hk; (void)name; (void)res; (void)type; (void)data; (void)size; return 2; }
static u64 kd_RegQueryValueExA(u64 hk, const char *name, u64 res, u64 type, u64 data, u64 size)
{ (void)hk; (void)name; (void)res; (void)type; (void)data; (void)size; return 2; }
static u64 kd_RegCloseKey(u64 hk) { (void)hk; return 0; }
static u64 kd_RegNotifyChangeKeyValue(u64 hk, u64 sub, u64 filter, u64 event, u64 async)
{ (void)hk; (void)sub; (void)filter; (void)event; (void)async; return 0; }
static u64 kd_CryptAcquireContextA(u64 prov, const char *cont, const char *name, u64 type, u64 flags)
{ (void)cont; (void)name; (void)type; (void)flags; if (prov) *(u64 *)prov = 1; return 1; }
static u64 kd_CryptReleaseContext(u64 prov, u64 flags) { (void)prov; (void)flags; return 1; }
static u64 kd_CryptGenRandom(u64 prov, u64 len, u64 buf)
{ (void)prov; if (buf && len) { ssize_t r = getrandom((void *)buf, (size_t)len, 0); (void)r; } return 1; }

static u64 kd_GetFileVersionInfoSizeW(const WCHAR16 *file, u64 handle)
{ (void)file; if (handle) *(u32 *)handle = 0; return 0; }
static u64 kd_GetFileVersionInfoSizeA(const char *file, u64 handle)
{ (void)file; if (handle) *(u32 *)handle = 0; return 0; }
static u64 kd_GetFileVersionInfoW(const WCHAR16 *file, u64 handle, u64 len, u64 data)
{ (void)file; (void)handle; (void)len; (void)data; return 0; }
static u64 kd_GetFileVersionInfoA(const char *file, u64 handle, u64 len, u64 data)
{ (void)file; (void)handle; (void)len; (void)data; return 0; }
static u64 kd_VerQueryValueW(u64 block, const WCHAR16 *sub, u64 val, u64 len)
{ (void)block; (void)sub; if (val) *(u64 *)val = 0; if (len) *(u32 *)len = 0; return 0; }
static u64 kd_VerQueryValueA(u64 block, const char *sub, u64 val, u64 len)
{ (void)block; (void)sub; if (val) *(u64 *)val = 0; if (len) *(u32 *)len = 0; return 0; }
static u64 kd_UuidCreate(u64 out)
{
    if (out) {
        if (getrandom((void *)out, 16, 0) != 16) memset((void *)out, 0x42, 16);
        u8 *b = (u8 *)out; b[6] = (b[6] & 0x0f) | 0x40; b[8] = (b[8] & 0x3f) | 0x80;
    }
    return 0;
}
static u64 kd_UuidToStringW(u64 uuid, WCHAR16 **out)
{
    if (out) {
        const u8 *b = (const u8 *)uuid;
        char s[64];
        snprintf(s, sizeof s, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
            b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
        *out = u2w_dup(s);
    }
    return 0;
}
static u64 kd_NotifyIpInterfaceChange(u64 fam, u64 cb, u64 ctx, u64 initial, u64 handle)
{
    (void)fam; (void)cb; (void)ctx; (void)initial; if (handle) *(u64 *)handle = 0; return 50;
}
static u64 kd_GetAdaptersAddresses(u64 fam, u64 flags, u64 res, u64 addrs, u64 size)
{
    (void)fam; (void)flags; (void)res; (void)addrs;
    if (size) *(u32 *)size = 0;
    return 232; // ERROR_NO_DATA
}
static u64 kd_AvSetMmThreadPriority(u64 task, u64 prio) { (void)task; (void)prio; return 1; }
static u64 kd_AvSetMmThreadCharacteristicsA(const char *name, u64 idx)
{ (void)name; if (idx) *(u32 *)idx = 0; return 1; }
static u64 kd_PropVariantToInt64(u64 pv, u64 out)
{ (void)pv; if (out) *(u64 *)out = 0; return 0; }
static u64 kd_PropVariantToUInt32(u64 pv, u64 out)
{ (void)pv; if (out) *(u32 *)out = 0; return 0; }
const char *shim_root(void);
// Current working directory in Windows form. The game's folder is C:\\Game: GameMaker takes the working
// directory's name plus one backslash off its paths, which a drive's root would break.
const char *kd_game_dir(void);
static int kd_below(const char *path, const char *dir, const char *win, char *out, size_t cap)
{
    size_t n = strlen(dir);
    if (strncmp(path, dir, n) || (path[n] && path[n] != '/')) return 0;
    snprintf(out, cap, "%s%s", win, path + n);
    for (char *c = out; *c; ++c) if (*c == '/') *c = '\\';
    return 1;
}
static void kd_win_cwd(char *out, size_t cap)
{
    char cwd[1024];
    if (!getcwd(cwd, sizeof cwd) || (!kd_below(cwd, kd_game_dir(), "C:\\Game", out, cap)
            && !kd_below(cwd, shim_root(), "C:\\Users\\Player", out, cap)))
        snprintf(out, cap, "C:\\Game");
}
static void kd_win_normalize(char *p)
{
    char copy[2048];
    snprintf(copy, sizeof copy, "%s", p);
    char *s = copy;
    char drive[3] = "C:";
    if (isalpha((unsigned char)s[0]) && s[1] == ':') { drive[0] = s[0]; s += 2; }
    while (*s == '\\' || *s == '/') ++s;
    char *parts[128]; int n = 0;
    while (*s) {
        char *e = s;
        while (*e && *e != '\\' && *e != '/') ++e;
        char save = *e; *e = 0;
        if (!strcmp(s, ".")) { /* skip */ }
        else if (!strcmp(s, "..")) { if (n) --n; }
        else if (n < 128) parts[n++] = s;
        if (!save) break;
        s = e + 1;
        while (*s == '\\' || *s == '/') ++s;
    }
    char res[2048]; size_t o = 0;
    res[o++] = drive[0]; res[o++] = ':'; res[o++] = '\\';
    for (int i = 0; i < n; ++i) {
        size_t l = strlen(parts[i]);
        if (o + l + 2 >= sizeof res) break;
        memcpy(res + o, parts[i], l); o += l;
        if (i + 1 < n) res[o++] = '\\';
    }
    res[o] = 0;
    strcpy(p, res);
}
static u64 kd_PathCchCombine(WCHAR16 *out, u64 cap, const WCHAR16 *a, const WCHAR16 *b)
{
    if (!out || !cap) return 0x80070057;
    char *sa = a ? w2u(a, -1) : strdup("");
    char *sb = b ? w2u(b, -1) : strdup("");
    char res[2048];
    int babs = (isalpha((unsigned char)sb[0]) && sb[1] == ':') || sb[0] == '\\' || sb[0] == '/';
    if (babs || !*sa) snprintf(res, sizeof res, "%s", sb);
    else if (!*sb) snprintf(res, sizeof res, "%s", sa);
    else {
        size_t la = strlen(sa);
        snprintf(res, sizeof res, "%s%s%s", sa, (sa[la - 1] == '\\' || sa[la - 1] == '/') ? "" : "\\", sb);
    }
    free(sa); free(sb);
    size_t len = strlen(res);
    if (len + 1 > cap) { out[0] = 0; return 0x8007007A; }
    WCHAR16 *w = u2w_dup(res);
    memcpy(out, w, (len + 1) * sizeof(WCHAR16));
    free(w);
    return 0;
}
static u64 kd_GetOpenFileNameW(u64 ofn) { (void)ofn; return 0; }
static u64 kd_GetSaveFileNameW(u64 ofn) { (void)ofn; return 0; }
static u64 kd_InitCommonControlsEx(u64 icc) { (void)icc; return 1; }
static u64 kd_GdiplusStartup(u64 token, u64 input, u64 output)
{ (void)input; (void)output; if (token) *(u64 *)token = 1; return 0; }
static u64 kd_GdiplusShutdown(u64 token) { (void)token; return 0; }
static u64 kd_ShellExecuteW(u64 hwnd, const WCHAR16 *op, const WCHAR16 *file, const WCHAR16 *params, const WCHAR16 *dir, int show)
{ (void)hwnd; (void)op; (void)file; (void)params; (void)dir; (void)show; return 33; }
static u64 kd_DwmSetWindowAttribute(u64 hwnd, u64 attr, u64 val, u64 sz)
{ (void)hwnd; (void)attr; (void)val; (void)sz; return 0; }
static u64 kd_DwmGetWindowAttribute(u64 hwnd, u64 attr, u64 val, u64 sz)
{ (void)hwnd; (void)attr; if (val && sz) memset((void *)val, 0, sz); return 0; }
static u64 kd_DwmGetCompositionTimingInfo(u64 hwnd, u64 info)
{ (void)hwnd; if (info) memset((void *)info, 0, 48); return 0; }
static u64 kd_ImmStub(u64 a, u64 b, u64 c, u64 d) { (void)a; (void)b; (void)c; (void)d; return 0; }
// ---------- Win32 window and message loop (single native Android surface) ----------
static void *kd_wndproc;
static void *const kd_hwnd = (void *)0x1001;
static int kd_injected;

// Input is produced on Android's UI thread (input queue looper) and consumed by
// GameMaker's message pump on the game thread, so the ring uses atomics.
#define KD_QN 256
typedef struct { u32 msg, pad; u64 wp, lp; } kd_msg_t;
static kd_msg_t kd_queue[KD_QN];
static u32 kd_q_head, kd_q_tail;
static u32 kd_keystate[256];
static u32 kd_hold[256];
static int kd_mouse_x, kd_mouse_y, kd_mouse_release;

static void kd_push_msg(u32 msg, u64 wp, u64 lp)
{
    u32 head = __atomic_load_n(&kd_q_head, __ATOMIC_RELAXED);
    u32 next = (head + 1) & (KD_QN - 1);
    if (next == __atomic_load_n(&kd_q_tail, __ATOMIC_ACQUIRE)) {
        fprintf(stderr, "[kd] input queue full, dropping msg 0x%x\n", msg);
        return;
    }
    kd_queue[head].msg = msg;
    kd_queue[head].wp = wp;
    kd_queue[head].lp = lp;
    __atomic_store_n(&kd_q_head, next, __ATOMIC_RELEASE);
}

static int kd_pop_msg(kd_msg_t *out)
{
    u32 tail = __atomic_load_n(&kd_q_tail, __ATOMIC_RELAXED);
    if (tail == __atomic_load_n(&kd_q_head, __ATOMIC_ACQUIRE)) return 0;
    *out = kd_queue[tail];
    __atomic_store_n(&kd_q_tail, (tail + 1) & (KD_QN - 1), __ATOMIC_RELEASE);
    return 1;
}

void kd_input_key(u32 vk, int down)
{
    if (vk > 255) return;
    if (down) {
        kd_hold[vk] = 0;
        if (kd_keystate[vk]) return;
        kd_keystate[vk] = 1;
        kd_push_msg(0x0100 /* WM_KEYDOWN */, vk, 1);
    } else {
        if (!kd_keystate[vk]) return;
        // Emit the key-up on a frame tick so very short presses still span
        // a couple of frames for both message and polled input paths.
        if (!kd_hold[vk]) kd_hold[vk] = 2;
    }
}

static void kd_release_key(u32 vk)
{
    if (vk > 255 || !kd_keystate[vk]) return;
    kd_keystate[vk] = 0;
    kd_hold[vk] = 0;
    kd_push_msg(0x0101 /* WM_KEYUP */, vk, 0xC0000001u);
}

// Inject a key tap: held for a couple of presented frames so both message-based
// and GetAsyncKeyState()-polling code observe it.
void kd_input_key_tap(u32 vk)
{
    if (vk > 255) return;
    kd_input_key(vk, 1);
    kd_hold[vk] = 3;
}

void kd_input_mouse_move(int x, int y)
{
    kd_mouse_x = x;
    kd_mouse_y = y;
    kd_push_msg(0x0200 /* WM_MOUSEMOVE */, 0, ((u64)(u16)y << 16) | (u16)x);
}

static u32 kd_mouse_down;
void kd_input_mouse_button(int down, int x, int y)
{
    kd_mouse_x = x;
    kd_mouse_y = y;
    if (down) {
        if (kd_mouse_down) return;
        kd_mouse_down = 1;
        kd_mouse_release = 0;
        kd_keystate[0x01 /* VK_LBUTTON */] = 1;
        kd_push_msg(0x0201, 1, ((u64)(u16)y << 16) | (u16)x);
    } else {
        if (!kd_mouse_down) return;
        // Let short taps span at least a couple of presented frames.
        if (!kd_mouse_release) kd_mouse_release = 3;
    }
}

static void kd_mouse_finish_release(int x, int y)
{
    kd_mouse_down = 0;
    kd_mouse_x = x;
    kd_mouse_y = y;
    kd_keystate[0x01] = 0;
    kd_push_msg(0x0202, 0, ((u64)(u16)y << 16) | (u16)x);
}

// ---------- input hold bookkeeping ----------
// frames left before a synthetic mouse-up is delivered
static void kd_mouse_finish_release(int x, int y);
static void kd_input_frame(void)
{
    for (int vk = 0; vk < 256; ++vk) {
        if (kd_hold[vk] && !--kd_hold[vk]) kd_release_key((u32)vk);
    }
    if (kd_mouse_release && !--kd_mouse_release)
        kd_mouse_finish_release(kd_mouse_x, kd_mouse_y);
}

static int kd_translate_vk(u32 vk)
{
    if (vk >= 'A' && vk <= 'Z') return (int)vk + 32;
    if (vk >= '0' && vk <= '9') return (int)vk;
    if (vk >= 0x60 && vk <= 0x69) return (int)(vk - 0x60 + '0');
    switch (vk) {
        case 0x20: return ' ';
        case 0x0D: return '\r';
        case 0x09: return '\t';
        case 0x08: return '\b';
        case 0x1B: return 0x1B;
        default: return -1;
    }
}

static u64 kd_RegisterClassExW(const void *cls)
{
    kd_wndproc = cls ? *(void *const *)((const u8 *)cls + 8) : NULL;
    fprintf(stderr, "[kd] RegisterClassExW wndproc=%p cbSize=%u\n", kd_wndproc, cls ? *(const u32 *)cls : 0);
    return kd_wndproc ? 1 : 0;
}
static u64 kd_RegisterClassW(const void *cls)
{
    kd_wndproc = cls ? *(void *const *)((const u8 *)cls + 8) : NULL;
    fprintf(stderr, "[kd] RegisterClassW wndproc=%p\n", kd_wndproc);
    return kd_wndproc ? 1 : 0;
}
static atomic_uint kd_window_thread;
static u32 kd_thread_id(void) { return cur_teb() ? cur_teb()->tid : (u32)gettid(); }
static u64 kd_CreateWindowExW(u64 exstyle, const WCHAR16 *cls, const WCHAR16 *title, u64 style,
                              int x, int y, int w, int h, u64 parent, u64 menu, u64 inst, u64 param)
{
    (void)exstyle; (void)style; (void)x; (void)y; (void)w; (void)h; (void)parent; (void)menu; (void)inst; (void)param;
    char *c = cls ? w2u(cls, -1) : strdup("");
    char *t = title ? w2u(title, -1) : strdup("");
    fprintf(stderr, "[kd] CreateWindowExW class='%s' title='%s'\n", c, t);
    free(c); free(t);
    kd_window_thread = kd_thread_id();
    if (kd_wndproc) bx_call(kd_wndproc, 4, (u64)kd_hwnd, 1 /* WM_CREATE */, 0, 0);
    return (u64)kd_hwnd;
}
static u64 kd_now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec;
}
static u64 kd_PeekMessageW(u64 msg, u64 hwnd, u32 min, u32 max, u32 remove)
{
    (void)hwnd;
    if (!kd_injected && kd_wndproc) {
        kd_injected = 1;
        bx_call(kd_wndproc, 4, (u64)kd_hwnd, 0x1c /* WM_ACTIVATEAPP */, 1, 0);
        bx_call(kd_wndproc, 4, (u64)kd_hwnd, 6 /* WM_ACTIVATE */, 1, 0);
        bx_call(kd_wndproc, 4, (u64)kd_hwnd, 5 /* WM_SIZE */, 0, 0);
        bx_call(kd_wndproc, 4, (u64)kd_hwnd, 7 /* WM_SETFOCUS */, 0, 0);
    }
    u32 tail = __atomic_load_n(&kd_q_tail, __ATOMIC_RELAXED);
    if (tail == __atomic_load_n(&kd_q_head, __ATOMIC_ACQUIRE)) {
        // GameMaker waits for the next frame by asking for messages and the time over and over, which keeps a
        // core at full load. A second empty answer within a moment is that wait: let the core rest a little.
        static __thread u64 last;
        u64 now = kd_now_ns();
        if (now - last < 60000) { usleep(100); now = kd_now_ns(); }
        last = now;
        return 0;
    }
    kd_msg_t m = kd_queue[tail];
    u32 lo = min == 0 && max == 0 ? 0 : min, hi = min == 0 && max == 0 ? 0xffff : max;
    if (m.msg < lo || m.msg > hi) return 0;
    if (remove) {
        __atomic_store_n(&kd_q_tail, (tail + 1) & (KD_QN - 1), __ATOMIC_RELEASE);
    }
    if (msg) {
        u8 *o = (u8 *)msg;
        memset(o, 0, 48);
        *(u64 *)(o + 0) = (u64)kd_hwnd;
        *(u32 *)(o + 8) = m.msg;
        *(u64 *)(o + 16) = m.wp;
        *(u64 *)(o + 24) = m.lp;
        *(u32 *)(o + 32) = (u32)kd_GetTickCount64();
        *(int32_t *)(o + 36) = kd_mouse_x;
        *(int32_t *)(o + 40) = kd_mouse_y;
    }
    return 1;
}
static u64 kd_DefWindowProcW(u64 hwnd, u32 msg, u64 wp, u64 lp)
{ (void)hwnd; (void)msg; (void)wp; (void)lp; return 0; }
static u64 kd_DefWindowProcA(u64 hwnd, u32 msg, u64 wp, u64 lp)
{ return kd_DefWindowProcW(hwnd, msg, wp, lp); }
static u64 kd_AdjustWindowRectEx(u64 rect, u64 style, u64 menu, u64 exstyle)
{ (void)rect; (void)style; (void)menu; (void)exstyle; return 1; }
static u64 kd_LoadImageW(u64 inst, const WCHAR16 *name, u32 type, int cx, int cy, u32 flags)
{ (void)inst; (void)name; (void)type; (void)cx; (void)cy; (void)flags; return 0x4001; }
static u64 kd_LoadImageA(u64 inst, const char *name, u32 type, int cx, int cy, u32 flags)
{ (void)inst; (void)name; (void)type; (void)cx; (void)cy; (void)flags; return 0x4001; }
static u64 kd_LoadCursorW(u64 inst, const WCHAR16 *name)
{ (void)inst; (void)name; return 0x4002; }
static u64 kd_LoadCursorA(u64 inst, const char *name)
{ (void)inst; (void)name; return 0x4002; }
static u64 kd_ShowWindow(u64 hwnd, u32 cmd) { (void)hwnd; (void)cmd; return 1; }
static u64 kd_DestroyWindow(u64 hwnd) { (void)hwnd; return 1; }
static u64 kd_UpdateWindow(u64 hwnd) { (void)hwnd; return 1; }
static u64 kd_InvalidateRect(u64 hwnd, u64 rect, u64 erase) { (void)hwnd; (void)rect; (void)erase; return 1; }
static u64 kd_TranslateMessage(u64 msg)
{
    if (!msg) return 0;
    const u8 *m = (const u8 *)msg;
    u32 id = *(const u32 *)(m + 8);
    if (id == 0x0100 || id == 0x0104) {
        int ch = kd_translate_vk((u32)(*(const u64 *)(m + 16) & 0xff));
        if (ch > 0) {
            kd_push_msg(0x0102 /* WM_CHAR */, (u64)ch, *(const u64 *)(m + 24));
            return 1;
        }
    }
    return 0;
}
static u64 kd_DispatchMessageW(u64 msg)
{
    if (!msg || !kd_wndproc) return 0;
    const u8 *m = (const u8 *)msg;
    u32 id = *(const u32 *)(m + 8);
    u64 wp = *(const u64 *)(m + 16);
    u64 lp = *(const u64 *)(m + 24);
    return bx_call(kd_wndproc, 4, (u64)kd_hwnd, id, wp, lp);
}
static u64 kd_PostMessageW(u64 hwnd, u32 msg, u64 wp, u64 lp)
{
    (void)hwnd;
    kd_push_msg(msg, wp, lp);
    return 1;
}
static u64 kd_SendMessageW(u64 hwnd, u32 msg, u64 wp, u64 lp)
{ (void)hwnd; return kd_wndproc ? bx_call(kd_wndproc, 4, (u64)kd_hwnd, msg, wp, lp) : 0; }
static u64 kd_SetWindowPos(u64 hwnd, u64 after, int x, int y, int cx, int cy, u32 flags)
{ (void)hwnd; (void)after; (void)x; (void)y; (void)cx; (void)cy; (void)flags; return 1; }
static u64 kd_GetWindowLongPtrW(u64 hwnd, int idx) { (void)hwnd; (void)idx; return 0; }
static u64 kd_SetWindowLongPtrW(u64 hwnd, int idx, u64 val) { (void)hwnd; (void)idx; (void)val; return 0; }
static u64 kd_IsWindowVisible(u64 hwnd) { (void)hwnd; return 1; }
static u64 kd_SetForegroundWindow(u64 hwnd) { (void)hwnd; return 1; }
static u64 kd_SetFocus(u64 hwnd) { (void)hwnd; return 0x1001; }
static u64 kd_ClientToScreen(u64 hwnd, u64 pt) { (void)hwnd; (void)pt; return 1; }
static u64 kd_ScreenToClient(u64 hwnd, u64 pt) { (void)hwnd; (void)pt; return 1; }
static u64 kd_MapWindowPoints(u64 from, u64 to, u64 pts, u32 n)
{ (void)from; (void)to; (void)pts; (void)n; return 0; }
static u64 kd_GetKeyState(u64 vk)
{
    vk &= 0xff;
    return kd_keystate[vk] ? 0x8000u : 0;
}
static u64 kd_SetWindowTextW(u64 hwnd, const WCHAR16 *text)
{
    (void)hwnd;
    char *t = text ? w2u(text, -1) : strdup("");
    fprintf(stderr, "[kd] SetWindowTextW('%s')\n", t); free(t);
    return 1;
}
static u64 kd_SetWindowTextA(u64 hwnd, const char *text) { (void)hwnd; (void)text; return 1; }
static u64 kd_GetConsoleWindow(void) { return 0; }
static u64 kd_DwmStub(void) { return 0; }
static u64 kd_SetCursor(u64 cur) { (void)cur; return 0; }
static u64 kd_SetCapture(u64 hwnd) { (void)hwnd; return 0; }
static u64 kd_ReleaseCapture(void) { return 1; }
static u64 kd_wsprintfW(WCHAR16 *out, const WCHAR16 *fmt, ...)
{
    if (out) out[0] = 0;
    (void)fmt;
    return 0;
}
static u64 kd_PostThreadMessageW(u64 tid, u32 msg, u64 wp, u64 lp)
{ (void)tid; kd_push_msg(msg, wp, lp); return 1; }
static u64 kd_SendMessageA(u64 hwnd, u32 msg, u64 wp, u64 lp)
{ return kd_SendMessageW(hwnd, msg, wp, lp); }
static u64 kd_GetWindowLongW(u64 hwnd, int idx) { (void)hwnd; (void)idx; return 0; }
static u64 kd_SetWindowLongW(u64 hwnd, int idx, u64 val) { (void)hwnd; (void)idx; (void)val; return 0; }
static u64 kd_IsWindow(u64 hwnd) { return hwnd == (u64)kd_hwnd; }
static u64 kd_EnumWindows(u64 cb, u64 param)
{
    return cb ? bx_call((void *)cb, 2, (u64)kd_hwnd, param) : 1;
}
static u64 kd_IsIconic(u64 hwnd) { (void)hwnd; return 0; }
static u64 kd_BringWindowToTop(u64 hwnd) { (void)hwnd; return 1; }
static u64 kd_IsDialogMessageW(u64 hwnd, u64 msg) { (void)hwnd; (void)msg; return 0; }
static u64 kd_MsgWaitForMultipleObjectsEx(u64 n, u64 handles, u64 ms, u64 wake, u64 remove)
{ (void)handles; (void)wake; (void)remove; return n == 0 ? kd_WaitForSingleObject(0, ms) : 0; }
static u64 kd_SetLayeredWindowAttributes(u64 hwnd, u64 key, u64 alpha, u64 flags)
{ (void)hwnd; (void)key; (void)alpha; (void)flags; return 1; }
static u64 kd_GetLayeredWindowAttributes(u64 hwnd, u64 key, u64 alpha, u64 flags)
{ (void)hwnd; (void)key; (void)alpha; (void)flags; return 0; }
static u64 kd_SetWindowPlacement(u64 hwnd, u64 wp) { (void)hwnd; (void)wp; return 1; }
static u64 kd_GetWindowPlacement(u64 hwnd, u64 wp) { (void)hwnd; if (wp) memset((void *)wp, 0, 44); return 1; }
static u64 kd_ClipboardStub(u64 a, u64 b, u64 c, u64 d)
{ (void)a; (void)b; (void)c; (void)d; return 0; }
static u64 kd_IntersectRect(u64 out, u64 a, u64 b)
{
    if (!out || !a || !b) return 0;
    const int32_t *p = (const int32_t *)a, *q = (const int32_t *)b;
    int32_t *r = (int32_t *)out;
    r[0] = p[0] > q[0] ? p[0] : q[0]; r[1] = p[1] > q[1] ? p[1] : q[1];
    r[2] = p[2] < q[2] ? p[2] : q[2]; r[3] = p[3] < q[3] ? p[3] : q[3];
    return r[0] < r[2] && r[1] < r[3];
}
static u64 kd_GetAsyncKeyState(u64 vk)
{
    vk &= 0xff;
    return kd_keystate[vk] ? 0x8000u : 0;
}
static u64 kd_GetCursorPos(u64 pt) { if (pt) { *(int32_t *)pt = kd_mouse_x; *(int32_t *)(pt + 4) = kd_mouse_y; } return 1; }
static u64 kd_SetCursorPos(u64 x, u64 y) { kd_mouse_x = (int)x; kd_mouse_y = (int)y; return 1; }
static u64 kd_GetForegroundWindow(void) { return 0x1001; }
static u64 kd_GetActiveWindow(void) { return 0x1001; }
// Unreal compares this with its own process and mutes a game that isn't in front.
static u64 kd_GetWindowThreadProcessId(u64 hwnd, u32 *process)
{
    if (hwnd != (u64)kd_hwnd) { set_last_error(1400); return 0; } // ERROR_INVALID_WINDOW_HANDLE
    if (process) *process = (u32)getpid(); // the same as GetCurrentProcessId
    u32 thread = kd_window_thread;
    return thread ? thread : kd_thread_id();
}
static u64 kd_GetDesktopWindow(void) { return 0x1000; }
static u64 kd_GetDC(u64 hwnd) { (void)hwnd; return 0x2001; }
static u64 kd_ReleaseDC(u64 hwnd, u64 dc) { (void)hwnd; (void)dc; return 1; }
static u64 kd_GetStockObject(int id) { (void)id; return 0x3001; }
static u64 kd_SelectObject(u64 dc, u64 obj) { (void)dc; return obj; }
static u64 kd_DeleteObject(u64 obj) { (void)obj; return 1; }
static u64 kd_GetDeviceCaps(u64 dc, int idx)
{ (void)dc; switch (idx) { case 8: case 118: return 1920; case 10: case 117: return 1080; case 12: return 32; case 14: return 1; case 88: case 90: return 96; case 116: return 60; default: return 0; } }
static u64 kd_GetRgnBox(u64 rgn, u64 rect) { (void)rgn; if (rect) memset((void *)rect, 0, 16); return 1; }
static u64 kd_CreateRectRgnIndirect(u64 rect) { (void)rect; return 0x3002; }
static u64 kd_CombineRgn(u64 dst, u64 a, u64 b, int mode) { (void)dst; (void)a; (void)b; (void)mode; return 1; }
static u64 kd_GetTempPathA(u64 cap, char *buf)
{
    const char *p = "C:\\tmp\\";
    size_t len = strlen(p);
    if (cap) { size_t c = len < cap - 1 ? len : cap - 1; memcpy(buf, p, c); buf[c] = 0; }
    return len;
}
static const char *kd_env_lookup(const char *name)
{
    if (!strcasecmp(name, "USERPROFILE")) return "C:\\Users\\Player";
    if (!strcasecmp(name, "LOCALAPPDATA")) return "C:\\Users\\Player\\AppData\\Local";
    if (!strcasecmp(name, "APPDATA")) return "C:\\Users\\Player\\AppData\\Roaming";
    if (!strcasecmp(name, "USERNAME")) return "Player";
    if (!strcasecmp(name, "HOMEDRIVE")) return "C:";
    if (!strcasecmp(name, "HOMEPATH")) return "\\Users\\Player";
    if (!strcasecmp(name, "TEMP") || !strcasecmp(name, "TMP")) return "C:\\Users\\Player\\AppData\\Local\\Temp";
    if (!strcasecmp(name, "SystemRoot") || !strcasecmp(name, "windir")) return "C:\\Windows";
    if (!strcasecmp(name, "COMPUTERNAME")) return "PORTHUB";
    if (!strcasecmp(name, "ProgramData")) return "C:\\ProgramData";
    if (!strcasecmp(name, "ProgramFiles")) return "C:\\Program Files";
    if (!strcasecmp(name, "OS")) return "Windows_NT";
    return NULL;
}
static u64 kd_GetEnvironmentVariableW(const WCHAR16 *name, WCHAR16 *buf, u64 n)
{
    char *nm = name ? w2u(name, -1) : strdup("");
    const char *v = strncmp(nm, "DXVK_", 5) ? kd_env_lookup(nm) : getenv(nm);
    fprintf(stderr, "[kd] GetEnvironmentVariableW('%s') -> %s\n", nm, v ? v : "(none)");
    free(nm);
    if (!v) { set_last_error(203); return 0; }
    if (buf && n) { u64 w = u2w(v, buf, n - 1); buf[w] = 0; }
    return (u64)strlen(v);
}
static u64 kd_SHGetFolderPathW(u64 hwnd, u64 csidl, u64 tok, u64 flags, u64 buf)
{
    (void)hwnd; (void)tok; (void)flags;
    const char *p = "C:\\Users\\Player\\Documents";
    switch ((u32)csidl & 0xff) {
        case 0x05: p = "C:\\Users\\Player\\Documents"; break;
        case 0x1a: p = "C:\\Users\\Player\\AppData\\Roaming"; break;
        case 0x1c: p = "C:\\Users\\Player\\AppData\\Local"; break;
        case 0x28: p = "C:\\Users\\Player"; break;
        case 0x24: p = "C:\\Windows"; break;
        case 0x25: p = "C:\\Windows\\System32"; break;
        case 0x26: p = "C:\\Program Files"; break;
        case 0x23: p = "C:\\ProgramData"; break;
        case 0x10: p = "C:\\Users\\Player\\Desktop"; break;
    }
    fprintf(stderr, "[kd] SHGetFolderPathW(csidl=0x%llx) -> %s\n", (unsigned long long)csidl, p);
    if (buf) { u16 w = (u16)u2w(p, (WCHAR16 *)buf, 259); ((WCHAR16 *)buf)[w] = 0; }
    return 0;
}
typedef struct { u32 a; u16 b, c; u8 d[8]; } kd_guid_t;
static int kd_guid_eq(const void *id, u32 a, u16 b, u16 c, const u8 d[8])
{
    const kd_guid_t *g = (const kd_guid_t *)id;
    return g && g->a == a && g->b == b && g->c == c && !memcmp(g->d, d, 8);
}
static u64 kd_SHGetKnownFolderPath(const void *id, u64 flags, u64 tok, u64 out)
{
    (void)flags; (void)tok;
    static const struct { u32 a; u16 b, c; u8 d[8]; const char *path; } kf[] = {
        {0xF1B32785,0x6FBA,0x4FCF,{0x9D,0x55,0x7B,0x8E,0x7F,0x15,0x70,0x91},"C:\\Users\\Player\\AppData\\Local"},
        {0x3EB685DB,0x65F9,0x4CF6,{0xA0,0x3A,0xE3,0xEF,0x65,0x72,0x9F,0x3D},"C:\\Users\\Player\\AppData\\Roaming"},
        {0xFDD39AD0,0x238F,0x46AF,{0xAD,0xB4,0x6C,0x85,0x48,0x03,0x69,0xC7},"C:\\Users\\Player\\Documents"},
        {0x4C5C32FF,0xBB9D,0x43B0,{0xB5,0xB4,0x2D,0x72,0xE5,0x4E,0xAA,0xA4},"C:\\Users\\Player\\Saved Games"},
        {0x5E6C858F,0x0E22,0x4760,{0x9A,0xFE,0xEA,0x33,0x17,0xB6,0x71,0x73},"C:\\Users\\Player"},
        {0x374DE290,0x123F,0x4565,{0x91,0x64,0x39,0xC4,0x92,0x5E,0x46,0x7B},"C:\\Users\\Player\\Downloads"},
        {0x62AB5D82,0xFDC1,0x4DC3,{0xA9,0xDD,0x07,0x0D,0x1D,0x49,0x5D,0x97},"C:\\ProgramData"},
        {0xF38BF404,0x1D43,0x42F2,{0x93,0x05,0x67,0xDE,0x0B,0x28,0xFC,0x23},"C:\\Windows"},
    };
    const char *p = "C:\\Users\\Player\\AppData\\Local";
    for (size_t i = 0; i < sizeof kf / sizeof kf[0]; ++i)
        if (kd_guid_eq(id, kf[i].a, kf[i].b, kf[i].c, kf[i].d)) { p = kf[i].path; break; }
    fprintf(stderr, "[kd] SHGetKnownFolderPath({%08x-%04x-%04x-%02x%02x...}) -> %s\n",
            ((const kd_guid_t *)id)->a, ((const kd_guid_t *)id)->b, ((const kd_guid_t *)id)->c,
            ((const kd_guid_t *)id)->d[0], ((const kd_guid_t *)id)->d[1], p);
    if (out) *(u64 *)out = (u64)u2w_dup(p);
    return 0;
}
static u64 kd_CreateFileW(u64 name, u64 access, u64 share, u64 sa, u64 disp, u64 flags, u64 tmpl)
{
    u64 (*fn)(u64, u64, u64, u64, u64, u64, u64) = (void *)find_fn("KERNEL32.dll", "CreateFileW");
    return fn ? fn(name, access, share, sa, disp, flags, tmpl) : ~0ull;
}
static u64 kd_CreateDirectoryW_log(u64 name, u64 sa)
{
    char *raw = name ? w2u((const WCHAR16 *)name, -1) : strdup("(null)");
    fprintf(stderr, "[kd] CreateDirectoryW raw='%s'\n", raw);
    free(raw);
    u64 (*fn)(u64, u64) = (void *)find_fn("KERNEL32.dll", "CreateDirectoryW");
    return fn ? fn(name, sa) : 0;
}
static u64 kd_GetFullPathNameW_real(const WCHAR16 *name, u64 cap, u64 bufaddr, u64 filepart)
{
    char *raw = name ? w2u(name, -1) : strdup("");
    char win[2048];
    for (char *c = raw; *c; ++c) if (*c == '/') *c = '\\';
    if (isalpha((unsigned char)raw[0]) && raw[1] == ':' && (raw[2] == '\\' || raw[2] == 0))
        snprintf(win, sizeof win, "%s", raw);
    else if (raw[0] == '\\')
        snprintf(win, sizeof win, "C:%s", raw);
    else {
        char cwd[1024]; kd_win_cwd(cwd, sizeof cwd);
        size_t cl = strlen(cwd);
        snprintf(win, sizeof win, "%s%s%s", cwd, cl && cwd[cl - 1] == '\\' ? "" : "\\", raw);
    }
    free(raw);
    kd_win_normalize(win);
    size_t len = strlen(win);
    if (filepart && bufaddr && cap > len) {
        const char *slash = strrchr(win, '\\');
        size_t off = slash ? (size_t)(slash - win + 1) : 0;
        *(WCHAR16 **)filepart = (WCHAR16 *)bufaddr + off;
    } else if (filepart) *(u64 *)filepart = 0;
    if (!bufaddr || cap <= len) return len + 1;
    u64 w = u2w(win, (WCHAR16 *)bufaddr, cap);
    ((WCHAR16 *)bufaddr)[w] = 0;
    return len;
}
static u64 kd_GetCurrentDirectoryW_real(u64 cap, u64 bufaddr)
{
    char win[1024]; kd_win_cwd(win, sizeof win);
    size_t len = strlen(win);
    if (!bufaddr || cap <= len) return len + 1;
    u64 w = u2w(win, (WCHAR16 *)bufaddr, cap);
    ((WCHAR16 *)bufaddr)[w] = 0;
    return len;
}
static u64 kd_GetEnvironmentVariableA(const char *name, char *buf, u64 size)
{
    (void)name;
    if (buf && size) buf[0] = 0;
    set_last_error(203); // ERROR_ENVVAR_NOT_FOUND
    return 0;
}
static u64 kd_SetEnvironmentVariableA(const char *name, const char *val)
{ (void)name; (void)val; return 1; }
static u64 kd_GetTempPathA_stub(u64 cap, u64 buf) { return kd_GetTempPathA(cap, (char *)buf); }
static u64 kd_lstrlenA(const char *s) { return s ? strlen(s) : 0; }
static u64 kd_GetVersion(void) { return 0x000A0000; } // Windows 10
static u64 kd_DebugBreak(void) { __builtin_trap(); }
static u64 kd_VerSetConditionMask(u64 mask, u32 type, u8 cond)
{
    (void)type;
    return mask | ((u64)cond << 32);
}
static u64 kd_VerifyVersionInfoW(u64 info, u32 typeMask, u64 condMask) { (void)info; (void)typeMask; (void)condMask; return 1; }
static u64 kd_GetDateFormatW(u64 loc, u64 flags, u64 st, const WCHAR16 *fmt, WCHAR16 *buf, int cch)
{ (void)loc; (void)flags; (void)st; (void)fmt; if (buf && cch > 0) buf[0] = 0; return 0; }
static u64 kd_CreateFileA(const char *name, u64 access, u64 share, u64 sa, u64 disp, u64 flags, u64 tmpl)
{
    if (!name) return ~0ull;
    WCHAR16 *w = u2w_dup(name);
    u64 (*fn)(u64, u64, u64, u64, u64, u64, u64) = (void *)find_fn("KERNEL32.dll", "CreateFileW");
    u64 h = fn ? fn((u64)w, access, share, sa, disp, flags, tmpl) : ~0ull;
    free(w);
    return h;
}
static u64 kd_CreateFileA_stub_unused(void) { return 0; }
static u64 kd_GetCurrentDirectoryA(u64 cap, char *buf)
{
    char win[1024]; kd_win_cwd(win, sizeof win);
    size_t len = strlen(win);
    if (buf && cap) { size_t c = len < cap - 1 ? len : cap - 1; memcpy(buf, win, c); buf[c] = 0; }
    return len;
}
// GameMaker finds a save's path by stepping into AppData\\Local\\<game> first. Before the first save that folder isn't there,
// and the save would end up beside the game's files, so stepping in makes it.
static int enter_dir(const char *path)
{
    if (!chdir(path)) return 1;
    char local[PATH_MAX];
    size_t n = (size_t)snprintf(local, sizeof local, "%s/AppData/Local/", shim_root());
    if (errno != ENOENT || strncmp(path, local, n) || !path[n]) return 0;
    const char *end = strchr(path + n, '/');
    if (end && end[1]) return 0;   // deeper folders are the game's to make
    return !mkdir(path, 0755) && !chdir(path);
}
static u64 kd_SetCurrentDirectoryA(const char *p)
{
    if (!p) return 0;
    WCHAR16 *w = u2w_dup(p);
    char *path = map_path(w);
    int ok = enter_dir(path);
    fprintf(stderr, "[kd] SetCurrentDirectoryA('%s') -> %s (%d)\n", p, path, ok);
    free(w); free(path);
    return ok;
}
static u64 kd_SetCurrentDirectoryW(const WCHAR16 *p)
{
    if (!p) return 0;
    char *path = map_path(p);
    int ok = enter_dir(path);
    free(path);
    return ok;
}
// Games make a path folder by folder and go on past one that is there, so the reason for a failure matters.
static u64 kd_CreateDirectoryA(const char *p, u64 sa)
{
    if (!p) return 0;
    WCHAR16 *w = u2w_dup(p);
    u64 ok = kd_CreateDirectoryW_log((u64)w, sa);
    free(w);
    return ok;
}
static u64 kd_GetSystemDirectoryA(char *buf, u64 size)
{ const char *p = "C:\\Windows\\System32"; if (buf && size) snprintf(buf, size, "%s", p); return strlen(p); }

static u64 kd_GlobalAlloc(u64 flags, u64 bytes) { (void)flags; return (u64)calloc(1, bytes ? bytes : 1); }
static u64 kd_GlobalLock(u64 mem) { return mem; }
static u64 kd_GlobalUnlock(u64 mem) { (void)mem; return 1; }
static u64 kd_CreateProcessW(u64 app, u64 cmd, u64 pa, u64 ta, u64 inherit, u64 flags, u64 env, u64 dir, u64 si, u64 pi)
{ (void)app; (void)cmd; (void)pa; (void)ta; (void)inherit; (void)flags; (void)env; (void)dir; (void)si; (void)pi; return 0; }
static u64 kd_TryEnterCriticalSection(u64 p)
{
    // cs_t layout matches shim_core.c: dbg, lock, rec, owner, sem, spin.
    typedef struct { u64 dbg; int32_t lock; int32_t rec; u64 owner; u64 sem; u64 spin; } cs_t;
    cs_t *c = (cs_t *)p;
    int32_t z = 0;
    if (atomic_compare_exchange_strong((_Atomic int32_t *)&c->lock, &z, 1)) { c->rec = 1; c->owner = (u64)syscall(SYS_gettid); return 1; }
    if (c->owner == (u64)syscall(SYS_gettid)) { c->rec++; return 1; }
    return 0;
}
static u64 kd_GetProcessAffinityMask(u64 h, u64 proc, u64 sys)
{ (void)h; if (proc) *(u64 *)proc = ~0ull; if (sys) *(u64 *)sys = ~0ull; return 1; }
static u64 kd_SetProcessAffinityMask(u64 h, u64 mask) { (void)h; (void)mask; return 1; }
static u64 kd_OpenProcess(u64 access, u64 inherit, u32 pid) { (void)access; (void)inherit; (void)pid; set_last_error(5); return 0; }
static u64 kd_ProcessIdToSessionId(u32 pid, u32 *out) { (void)pid; if (out) *out = 1; return 1; }
static u64 kd_SetThreadContext(u64 h, const void *ctx) { (void)h; (void)ctx; return 0; }
static u64 kd_DeviceIoControl(u64 h, u32 code, u64 in, u32 inlen, u64 out, u32 outlen, u64 bytes, u64 ov)
{ (void)h; (void)code; (void)in; (void)inlen; (void)out; (void)outlen; (void)bytes; (void)ov; set_last_error(1); return 0; }
static u64 kd_WaitForMultipleObjects(u32 n, u64 hs, u64 all, u32 ms)
{
    u64 (*fn)(u64, u64, u64, u64, u64) = (void *)find_fn("KERNEL32.dll", "WaitForMultipleObjectsEx");
    return fn ? fn(n, hs, all, ms, 0) : 0xFFFFFFFF;
}
static u64 kd_CreateEventA(u64 sa, u64 manual, u64 initial, const char *name)
{
    u64 flags = (manual ? 1 : 0) | (initial ? 2 : 0);
    if (!name) return kd_CreateEventExW(sa, 0, flags, 0x1F0003);
    WCHAR16 *w = u2w_dup(name);
    u64 h = kd_CreateEventExW(sa, (u64)w, flags, 0x1F0003);
    free(w); return h;
}
static u64 kd_CreateSemaphoreA(u64 sa, u64 initial, u64 max, const char *name)
{
    if (!name) return kd_CreateSemaphoreExW(sa, initial, max, 0, 0, 0);
    WCHAR16 *w = u2w_dup(name);
    u64 h = kd_CreateSemaphoreExW(sa, initial, max, (u64)w, 0, 0);
    free(w); return h;
}
static u64 kd_GetTempFileNameW(const WCHAR16 *path, const WCHAR16 *prefix, u32 unique, WCHAR16 *out)
{
    (void)path; (void)prefix;
    static u32 counter;
    char name[64]; snprintf(name, sizeof name, "kd%08x.tmp", unique ? unique : ++counter);
    u2w(name, out, 32);
    return 1;
}
// GDI / D3DKMT probes: report "not implemented" so DXVK uses its standard paths.
static u64 kd_DirectInput8Create(u64 inst, u64 version, u64 riid, u64 out, u64 outer)
{
    (void)inst; (void)version; (void)riid; (void)outer;
    fprintf(stderr, "[kd] DirectInput8Create -> E_FAIL (input via Win32 messages)\n");
    if (out) *(u64 *)out = 0;
    return 0x80004005;
}
static u64 kd_D3DKMTStub(void) { return (u64)(int64_t)0xC0000002; }
static u64 kd_CreateCompatibleDC(u64 hdc) { (void)hdc; return 0x2002; }
static u64 kd_DeleteDC(u64 dc) { (void)dc; return 1; }
static u64 kd_AllocateLocallyUniqueId(u64 luid)
{ static _Atomic u64 counter = 1; if (luid) { *(u32 *)luid = (u32)atomic_fetch_add(&counter, 1); *(u32 *)((u8 *)luid + 4) = 0; } return 1; }
static u64 kd_SetupDiGetClassDevsW(u64 a, u64 b, u64 c, u64 d)
{ (void)a; (void)b; (void)c; (void)d; return ~0ull; }
static u64 kd_SetupDiStub0(u64 a, u64 b, u64 c, u64 d, u64 e, u64 f)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return 0; }
static u64 kd_SetupDiStubDevKey(u64 a, u64 b, u64 c, u64 d, u64 e, u64 f)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return ~0ull; }
static u64 kd_ChangeDisplaySettingsExW(u64 dev, u64 mode, u64 hwnd, u64 flags, u64 param)
{ (void)dev; (void)mode; (void)hwnd; (void)flags; (void)param; return 0; }
static u64 kd_GetMenu(u64 hwnd) { (void)hwnd; return 0; }
static u64 kd_GetWindowLongPtrA(u64 hwnd, int idx) { return kd_GetWindowLongPtrW(hwnd, idx); }
static u64 kd_MoveWindow(u64 hwnd, int x, int y, int w, int h, u64 repaint)
{ (void)hwnd; (void)x; (void)y; (void)w; (void)h; (void)repaint; return 1; }
static u64 kd_OffsetRect(u64 rect, int dx, int dy)
{ if (rect) { int32_t *r = (int32_t *)rect; r[0] += dx; r[1] += dy; r[2] += dx; r[3] += dy; } return rect ? 1 : 0; }
static u64 kd_SetRect(u64 rect, int l, int t, int r, int b)
{ if (rect) { int32_t *p = (int32_t *)rect; p[0] = l; p[1] = t; p[2] = r; p[3] = b; } return rect ? 1 : 0; }
static u64 kd_QueryDisplayConfig(u32 flags, u32 *np, u64 paths, u32 *nm, u64 modes, u64 topo)
{ (void)flags; (void)paths; (void)modes; (void)topo; if (np) *np = 0; if (nm) *nm = 0; return 50; }
static u64 kd_GetDisplayConfigBufferSizes(u32 flags, u32 *np, u32 *nm)
{ (void)flags; if (np) *np = 0; if (nm) *nm = 0; return 0; }
static u64 kd_DisplayConfigGetDeviceInfo(u64 info) { (void)info; return 50; }

u64 kd_dxvk_D3D11CreateDevice(u64 adapter, u64 driverType, u64 software, u64 flags,
                              u64 featureLevels, u64 numLevels, u64 sdkVersion,
                              u64 device, u64 featureLevel, u64 context);
static u64 kd_D3D11CreateDevice(u64 adapter, u64 driverType, u64 software, u64 flags,
                                u64 levels, u64 numLevels, u64 sdk, u64 device, u64 feature, u64 ctx)
{
    return kd_dxvk_D3D11CreateDevice(adapter, driverType, software, flags, levels, numLevels, sdk, device, feature, ctx);
}

// Network stubs: games are offline in this runner.
static u64 kd_wsa_noop(u64 a, u64 b, u64 c, u64 d)
{ (void)a; (void)b; (void)c; (void)d; return 0; }
static u64 kd_ws_socket(u64 a, u64 b, u64 c, u64 d)
{ (void)a; (void)b; (void)c; (void)d; return ~0ull; }
static u64 kd_WSAStartup(u64 ver, u64 data)
{ if (data) memset((void *)data, 0, 400); return 0; }
static u64 kd_WSAGetLastError(void) { return 0; }
static u64 kd_InternetOpenA(const char *ua, u64 access, const char *proxy, const char *bypass, u64 flags)
{ (void)ua; (void)access; (void)proxy; (void)bypass; (void)flags; return 0; }
static u64 kd_InternetGetConnectedState(u64 out, u64 reserved)
{ (void)reserved; if (out) *(u32 *)out = 0; return 0; }
static u64 kd_timeBeginPeriod(u64 ms) { (void)ms; return 0; }
static u64 kd_timeEndPeriod(u64 ms) { (void)ms; return 0; }
static u64 kd_timeGetDevCaps(u64 caps, u64 size)
{
    (void)size;
    if (caps) { *(u32 *)caps = 1; *(u32 *)(caps + 4) = 1000; }
    return 0;
}
static u64 kd_joyStub(u64 a, u64 b, u64 c, u64 d)
{ (void)a; (void)b; (void)c; (void)d; return 162; /* JOYERR_UNPLUGGED */ }

// ---------- XInput (backed by the Android gamepad in input.c) ----------
static u64 kd_XInputGetState(u64 idx, u64 out)
{
    kd_pad_state_t s; u32 packet;
    static int logged;
    if (idx != 0 || !out || !kd_pad_snapshot(&s, &packet)) return 1167 /* ERROR_DEVICE_NOT_CONNECTED */;
    if (!logged) { logged = 1; fprintf(stderr, "[kd] XInputGetState -> connected (slot 0)\n"); }
    u8 *o = (u8 *)out;
    *(u32 *)(o + 0) = packet;
    *(u16 *)(o + 4) = s.buttons;
    o[6] = s.lt; o[7] = s.rt;
    *(int16_t *)(o + 8) = s.lx; *(int16_t *)(o + 10) = s.ly;
    *(int16_t *)(o + 12) = s.rx; *(int16_t *)(o + 14) = s.ry;
    return 0;
}
static u64 kd_XInputSetState(u64 idx, u64 vib)
{
    (void)vib;
    kd_pad_state_t s; u32 packet;
    return idx == 0 && kd_pad_snapshot(&s, &packet) ? 0 : 1167;
}
static u64 kd_XInputGetCapabilities(u64 idx, u64 flags, u64 out)
{
    (void)flags;
    kd_pad_state_t s; u32 packet;
    if (idx != 0 || !out || !kd_pad_snapshot(&s, &packet)) return 1167;
    fprintf(stderr, "[kd] XInputGetCapabilities -> connected (slot 0)\n");
    u8 *o = (u8 *)out;
    memset(o, 0, 20);
    o[0] = 1; // XINPUT_DEVTYPE_GAMEPAD
    o[1] = 1; // XINPUT_DEVSUBTYPE_GAMEPAD
    *(u16 *)(o + 2) = 0;
    *(u16 *)(o + 4) = 0xF3FF; // supported buttons
    o[6] = 0xFF; o[7] = 0xFF;
    *(int16_t *)(o + 8) = -64; *(int16_t *)(o + 10) = -64;
    *(int16_t *)(o + 12) = -64; *(int16_t *)(o + 14) = -64;
    return 0;
}
static u64 kd_XInputEnable(u64 enable) { (void)enable; return 0; }
static u64 kd_XInputGetBatteryInformation(u64 idx, u64 devtype, u64 out)
{
    (void)devtype;
    kd_pad_state_t s; u32 packet;
    if (idx != 0 || !out || !kd_pad_snapshot(&s, &packet)) return 1167;
    u8 *o = (u8 *)out;
    o[0] = 1; // BATTERY_TYPE_WIRED
    o[1] = 3; // BATTERY_LEVEL_FULL
    return 0;
}
static u64 kd_XInputGetKeystroke(u64 idx, u64 flags, u64 out)
{
    (void)flags; (void)out;
    kd_pad_state_t s; u32 packet;
    if (idx != 0 || !kd_pad_snapshot(&s, &packet)) return 1167;
    return 4306; // ERROR_EMPTY
}
static u64 kd_XInputGetAudioDeviceIds(u64 idx, u64 render, u64 rcount, u64 capture, u64 ccount)
{
    (void)render; (void)rcount; (void)capture; (void)ccount;
    kd_pad_state_t s; u32 packet;
    if (idx != 0 || !kd_pad_snapshot(&s, &packet)) return 1167;
    return 87; // ERROR_INVALID_PARAMETER (no headset)
}
static bx_import_t kd_xinput_table[] = {
    {"xinput1_4.dll", "XInputGetState", (void *)kd_XInputGetState, 0},
    {"xinput1_4.dll", "XInputGetStateEx", (void *)kd_XInputGetState, 0},
    {"xinput1_4.dll", "XInputSetState", (void *)kd_XInputSetState, 0},
    {"xinput1_4.dll", "XInputGetCapabilities", (void *)kd_XInputGetCapabilities, 0},
    {"xinput1_4.dll", "XInputEnable", (void *)kd_XInputEnable, 0},
    {"xinput1_4.dll", "XInputGetBatteryInformation", (void *)kd_XInputGetBatteryInformation, 0},
    {"xinput1_4.dll", "XInputGetKeystroke", (void *)kd_XInputGetKeystroke, 0},
    {"xinput1_4.dll", "XInputGetAudioDeviceIds", (void *)kd_XInputGetAudioDeviceIds, 0},
    {NULL, NULL, NULL, 0}
};

#define K(n, f) {"KERNEL32.dll", #n, (void *)(f), 0}
#define KAPI(n, f) {"api-ms-win-core-path-l1-1-0.dll", #n, (void *)(f), 0}
#define U(n, f) {"USER32.dll", #n, (void *)(f), 0}
#define G(n, f) {"GDI32.dll", #n, (void *)(f), 0}
#define O(n, f) {"ole32.dll", #n, (void *)(f), 0}
#define A(n, f) {"ADVAPI32.dll", #n, (void *)(f), 0}
#define V(n, f) {"VERSION.dll", #n, (void *)(f), 0}
#define WINM(n, f) {"WINMM.dll", #n, (void *)(f), 0}
#define WS(n, f) {"WS2_32.dll", #n, (void *)(f), 0}
#define NET(n, f) {"WININET.dll", #n, (void *)(f), 0}

bx_import_t kd_imports[] = {
    K(GlobalMemoryStatusEx, win_memory_status), K(GetLocalTime, kd_GetLocalTime),
    K(GetCommandLineA, kd_command_line), K(GetCommandLineW, kd_command_line_w),
    K(LoadLibraryA, kd_LoadLibraryA), K(LoadLibraryW, kd_LoadLibraryW),
    K(GetConsoleWindow, kd_GetConsoleWindow),
    K(CreateEventA, kd_CreateEventA), K(CreateSemaphoreA, kd_CreateSemaphoreA),
    K(CreateFileA, kd_CreateFileA),
    K(DeviceIoControl, kd_DeviceIoControl), K(GetProcessAffinityMask, kd_GetProcessAffinityMask),
    K(SetProcessAffinityMask, kd_SetProcessAffinityMask), K(GetSystemDirectoryA, kd_GetSystemDirectoryA),
    K(OpenProcess, kd_OpenProcess), K(ProcessIdToSessionId, kd_ProcessIdToSessionId),
    K(SetThreadContext, kd_SetThreadContext), K(TryEnterCriticalSection, kd_TryEnterCriticalSection),
    K(WaitForMultipleObjects, kd_WaitForMultipleObjects), K(GetTempFileNameW, kd_GetTempFileNameW),
    K(GetTempPathA, kd_GetTempPathA), K(GetEnvironmentVariableA, kd_GetEnvironmentVariableA),
    K(GetEnvironmentVariableW, kd_GetEnvironmentVariableW),
    K(CreateFileW, kd_CreateFileW), K(CreateDirectoryW, kd_CreateDirectoryW_log),
    K(GetFullPathNameW, kd_GetFullPathNameW_real), K(GetCurrentDirectoryW, kd_GetCurrentDirectoryW_real),
    {"SHELL32.dll", "SHGetFolderPathW", (void *)kd_SHGetFolderPathW, 0},
    {"SHELL32.dll", "CommandLineToArgvW", (void *)kd_command_argv, 0},
    {"SHELL32.dll", "SHGetKnownFolderPath", (void *)kd_SHGetKnownFolderPath, 0},
    U(SetCapture, kd_SetCapture), U(ReleaseCapture, kd_ReleaseCapture),
    K(SetEnvironmentVariableA, kd_SetEnvironmentVariableA), K(lstrlenA, kd_lstrlenA),
    K(GetVersion, kd_GetVersion), K(DebugBreak, kd_DebugBreak),
    K(VerSetConditionMask, kd_VerSetConditionMask), K(VerifyVersionInfoW, kd_VerifyVersionInfoW),
    K(GetDateFormatW, kd_GetDateFormatW), K(GetCurrentDirectoryA, kd_GetCurrentDirectoryA),
    K(SetCurrentDirectoryA, kd_SetCurrentDirectoryA), K(SetCurrentDirectoryW, kd_SetCurrentDirectoryW), K(CreateDirectoryA, kd_CreateDirectoryA),
    K(CreateWaitableTimerW, kd_CreateWaitableTimerW), K(GlobalAlloc, kd_GlobalAlloc),
    K(GlobalLock, kd_GlobalLock), K(GlobalUnlock, kd_GlobalUnlock), K(CreateProcessW, kd_CreateProcessW),
    K(LoadLibraryExA, kd_LoadLibraryExA), K(LoadLibraryExW, kd_LoadLibraryExW),
    K(GetModuleHandleA, kd_GetModuleHandleA), K(GetModuleHandleW, kd_GetModuleHandleW),
    K(DisableThreadLibraryCalls, kd_DisableThreadLibraryCalls), K(RtlPcToFileHeader, kd_RtlPcToFileHeader),
    K(GetModuleHandleExA, kd_GetModuleHandleExA), K(GetModuleHandleExW, kd_GetModuleHandleExW),
    K(GetModuleFileNameA, kd_GetModuleFileNameA), K(GetModuleFileNameW, kd_GetModuleFileNameW),
    K(FreeLibrary, kd_FreeLibrary), K(FreeLibraryAndExitThread, kd_FreeLibraryAndExitThread),
    K(GetProcAddress, kd_GetProcAddress), K(ExitThread, kd_ExitThread),
    K(GetTickCount64, kd_GetTickCount64), K(GetSystemTimePreciseAsFileTime, kd_GetSystemTimePreciseAsFileTime),
    K(FlushProcessWriteBuffers, kd_FlushProcessWriteBuffers),
    K(GetCurrentProcessorNumber, kd_GetCurrentProcessorNumber),
    K(CreateSymbolicLinkW, kd_CreateSymbolicLinkW), K(GetCurrentPackageId, kd_GetCurrentPackageId),
    K(TryAcquireSRWLockExclusive, kd_TryAcquireSRWLockExclusive),
    K(InitializeSRWLock, kd_InitializeSRWLock),
    K(AcquireSRWLockExclusive, kd_AcquireSRWLockExclusive),
    K(ReleaseSRWLockExclusive, kd_ReleaseSRWLockExclusive),
    K(AcquireSRWLockShared, kd_AcquireSRWLockShared),
    K(ReleaseSRWLockShared, kd_ReleaseSRWLockShared),
    K(InitializeConditionVariable, kd_InitializeConditionVariable),
    K(WakeConditionVariable, kd_WakeConditionVariable),
    K(WakeAllConditionVariable, kd_WakeAllConditionVariable),
    K(SleepConditionVariableCS, kd_SleepConditionVariableCS),
    K(SleepConditionVariableSRW, kd_SleepConditionVariableSRW),
    K(QueryPerformanceCounter, kd_QueryPerformanceCounter),
    K(QueryPerformanceFrequency, kd_QueryPerformanceFrequency),
    K(InitOnceExecuteOnce, kd_InitOnceExecuteOnce),
    K(CreateEventExW, kd_CreateEventExW), K(CreateEventExA, kd_CreateEventExA),
    K(CreateSemaphoreExW, kd_CreateSemaphoreExW),
    K(WaitForSingleObject, kd_WaitForSingleObject),
    K(CreateThreadpoolWork, kd_CreateThreadpoolWork), K(SubmitThreadpoolWork, kd_SubmitThreadpoolWork),
    K(CloseThreadpoolWork, kd_CloseThreadpoolWork), K(FreeLibraryWhenCallbackReturns, kd_FreeLibraryWhenCallbackReturns),
    K(CreateThreadpoolTimer, kd_CreateThreadpoolTimer), K(SetThreadpoolTimer, kd_SetThreadpoolTimer),
    K(WaitForThreadpoolTimerCallbacks, kd_WaitForThreadpoolTimerCallbacks),
    K(CloseThreadpoolTimer, kd_CloseThreadpoolTimer),
    K(CreateThreadpoolWait, kd_CreateThreadpoolWait), K(SetThreadpoolWait, kd_SetThreadpoolWait),
    K(CloseThreadpoolWait, kd_CloseThreadpoolWait),
    K(CompareStringEx, kd_CompareStringEx), K(GetLocaleInfoEx, kd_GetLocaleInfoEx),
    K(GetUserDefaultLocaleName, kd_GetUserDefaultLocaleName),
    K(GetUserPreferredUILanguages, kd_GetUserPreferredUILanguages),
    K(GetUserGeoID, kd_GetUserGeoID), K(GetGeoInfoW, kd_GetGeoInfoW),
    K(ResolveLocaleName, kd_ResolveLocaleName), K(LocaleNameToLCID, kd_LocaleNameToLCID),
    K(LCIDToLocaleName, kd_LCIDToLocaleName),
    K(FileTimeToSystemTime, kd_FileTimeToSystemTime),
    K(SystemTimeToTzSpecificLocalTime, kd_SystemTimeToTzSpecificLocalTime),
    K(GetTimeFormatW, kd_GetTimeFormatW), K(ExpandEnvironmentStringsW, kd_ExpandEnvironmentStringsW),
    K(MoveFileA, kd_MoveFileA), K(MoveFileW, kd_MoveFileW), K(MoveFileExW, kd_MoveFileExW),
    K(GetFileSize, kd_GetFileSize), K(GetFileInformationByHandle, kd_GetFileInformationByHandle),
    K(GetFinalPathNameByHandleW, kd_GetFinalPathNameByHandleW), K(GetDriveTypeW, kd_GetDriveTypeW),
    K(PeekNamedPipe, kd_PeekNamedPipe), K(SetErrorMode, kd_SetErrorMode),
    K(SetPriorityClass, kd_SetPriorityClass), K(SetProcessInformation, kd_SetProcessInformation),
    K(SetWaitableTimer, kd_SetWaitableTimer), K(HeapWalk, kd_HeapWalk), K(HeapValidate, kd_HeapValidate),
    K(K32GetProcessMemoryInfo, kd_K32GetProcessMemoryInfo), K(FormatMessageA, kd_FormatMessageA),
    KAPI(PathCchCombine, kd_PathCchCombine),
    O(CoInitialize, kd_CoInitialize), O(CoInitializeEx, kd_CoInitializeEx),
    O(CoCreateInstance, kd_CoCreateInstance), O(CoCreateFreeThreadedMarshaler, kd_CoCreateFreeThreadedMarshaler),
    O(PropVariantClear, kd_PropVariantClear),
    A(RegOpenKeyExW, kd_RegOpenKeyExW), A(RegOpenKeyExA, kd_RegOpenKeyExA),
    A(RegQueryValueExW, kd_RegQueryValueExW), A(RegQueryValueExA, kd_RegQueryValueExA),
    A(RegCloseKey, kd_RegCloseKey), A(RegNotifyChangeKeyValue, kd_RegNotifyChangeKeyValue),
    A(CryptAcquireContextA, kd_CryptAcquireContextA), A(CryptReleaseContext, kd_CryptReleaseContext),
    A(CryptGenRandom, kd_CryptGenRandom),
    V(GetFileVersionInfoSizeW, kd_GetFileVersionInfoSizeW), V(GetFileVersionInfoSizeA, kd_GetFileVersionInfoSizeA),
    V(GetFileVersionInfoW, kd_GetFileVersionInfoW), V(GetFileVersionInfoA, kd_GetFileVersionInfoA),
    V(VerQueryValueW, kd_VerQueryValueW), V(VerQueryValueA, kd_VerQueryValueA),
    {"RPCRT4.dll", "UuidCreate", (void *)kd_UuidCreate, 0},
    {"RPCRT4.dll", "UuidToStringW", (void *)kd_UuidToStringW, 0},
    {"IPHLPAPI.DLL", "NotifyIpInterfaceChange", (void *)kd_NotifyIpInterfaceChange, 0},
    {"IPHLPAPI.DLL", "GetAdaptersAddresses", (void *)kd_GetAdaptersAddresses, 0},
    {"AVRT.dll", "AvSetMmThreadPriority", (void *)kd_AvSetMmThreadPriority, 0},
    {"AVRT.dll", "AvSetMmThreadCharacteristicsA", (void *)kd_AvSetMmThreadCharacteristicsA, 0},
    {"PROPSYS.dll", "PropVariantToInt64", (void *)kd_PropVariantToInt64, 0},
    {"PROPSYS.dll", "PropVariantToUInt32", (void *)kd_PropVariantToUInt32, 0},
    {"COMDLG32.dll", "GetOpenFileNameW", (void *)kd_GetOpenFileNameW, 0},
    {"COMDLG32.dll", "GetSaveFileNameW", (void *)kd_GetSaveFileNameW, 0},
    {"COMCTL32.dll", "InitCommonControlsEx", (void *)kd_InitCommonControlsEx, 0},
    {"gdiplus.dll", "GdiplusStartup", (void *)kd_GdiplusStartup, 0},
    {"gdiplus.dll", "GdiplusShutdown", (void *)kd_GdiplusShutdown, 0},
    {"SHELL32.dll", "ShellExecuteW", (void *)kd_ShellExecuteW, 0},
    {"dwmapi.dll", "DwmSetWindowAttribute", (void *)kd_DwmSetWindowAttribute, 0},
    {"dwmapi.dll", "DwmGetWindowAttribute", (void *)kd_DwmGetWindowAttribute, 0},
    {"dwmapi.dll", "DwmGetCompositionTimingInfo", (void *)kd_DwmGetCompositionTimingInfo, 0},
    {"dwmapi.dll", "DwmEnableMMCSS", (void *)kd_DwmStub, 0},
    {"dinput8.dll", "DirectInput8Create", (void *)kd_DirectInput8Create, 0},
    {"dwmapi.dll", "DwmExtendFrameIntoClientArea", (void *)kd_DwmStub, 0},
    {"dwmapi.dll", "DwmFlush", (void *)kd_DwmStub, 0},
    {"dwmapi.dll", "DwmIsCompositionEnabled", (void *)kd_DwmStub, 0},
    {"IMM32.dll", "ImmSetCompositionWindow", (void *)kd_ImmStub, 0},
    {"IMM32.dll", "ImmGetContext", (void *)kd_ImmStub, 0},
    {"IMM32.dll", "ImmReleaseContext", (void *)kd_ImmStub, 0},
    {"IMM32.dll", "ImmSetCandidateWindow", (void *)kd_ImmStub, 0},
    {"IMM32.dll", "ImmAssociateContext", (void *)kd_ImmStub, 0},
    U(GetKeyState, kd_GetKeyState), U(GetAsyncKeyState, kd_GetAsyncKeyState),
    U(RegisterClassExW, kd_RegisterClassExW), U(RegisterClassW, kd_RegisterClassW),
    U(CreateWindowExW, kd_CreateWindowExW),
    U(PeekMessageW, kd_PeekMessageW), U(DefWindowProcW, kd_DefWindowProcW), U(DefWindowProcA, kd_DefWindowProcA),
    U(AdjustWindowRectEx, kd_AdjustWindowRectEx),
    U(LoadImageW, kd_LoadImageW), U(LoadImageA, kd_LoadImageA),
    U(LoadCursorW, kd_LoadCursorW), U(LoadCursorA, kd_LoadCursorA),
    U(ShowWindow, kd_ShowWindow), U(DestroyWindow, kd_DestroyWindow), U(UpdateWindow, kd_UpdateWindow),
    U(InvalidateRect, kd_InvalidateRect), U(TranslateMessage, kd_TranslateMessage),
    U(DispatchMessageW, kd_DispatchMessageW), U(PostMessageW, kd_PostMessageW),
    U(SendMessageW, kd_SendMessageW), U(SetWindowPos, kd_SetWindowPos),
    U(GetWindowLongPtrW, kd_GetWindowLongPtrW), U(SetWindowLongPtrW, kd_SetWindowLongPtrW),
    U(IsWindowVisible, kd_IsWindowVisible), U(SetForegroundWindow, kd_SetForegroundWindow),
    U(SetFocus, kd_SetFocus), U(ClientToScreen, kd_ClientToScreen), U(ScreenToClient, kd_ScreenToClient),
    U(MapWindowPoints, kd_MapWindowPoints),
    U(SetWindowTextW, kd_SetWindowTextW), U(SetWindowTextA, kd_SetWindowTextA),
    U(GetConsoleWindow, kd_GetConsoleWindow), U(SetCursor, kd_SetCursor),
    U(wsprintfW, kd_wsprintfW), U(PostThreadMessageW, kd_PostThreadMessageW),
    U(SendMessageA, kd_SendMessageA), U(GetWindowLongW, kd_GetWindowLongW), U(SetWindowLongW, kd_SetWindowLongW),
    U(IsWindow, kd_IsWindow), U(EnumWindows, kd_EnumWindows), U(IsIconic, kd_IsIconic),
    U(BringWindowToTop, kd_BringWindowToTop), U(IsDialogMessageW, kd_IsDialogMessageW),
    U(MsgWaitForMultipleObjectsEx, kd_MsgWaitForMultipleObjectsEx),
    U(SetLayeredWindowAttributes, kd_SetLayeredWindowAttributes),
    U(GetLayeredWindowAttributes, kd_GetLayeredWindowAttributes),
    U(SetWindowPlacement, kd_SetWindowPlacement), U(GetWindowPlacement, kd_GetWindowPlacement),
    U(OpenClipboard, kd_ClipboardStub), U(CloseClipboard, kd_ClipboardStub),
    U(EmptyClipboard, kd_ClipboardStub), U(SetClipboardData, kd_ClipboardStub),
    U(GetClipboardData, kd_ClipboardStub), U(IsClipboardFormatAvailable, kd_ClipboardStub),
    U(IntersectRect, kd_IntersectRect),
    U(GetCursorPos, kd_GetCursorPos), U(SetCursorPos, kd_SetCursorPos),
    U(GetForegroundWindow, kd_GetForegroundWindow), U(GetActiveWindow, kd_GetActiveWindow),
    U(GetWindowThreadProcessId, kd_GetWindowThreadProcessId),
    U(GetDesktopWindow, kd_GetDesktopWindow), U(GetDC, kd_GetDC), U(ReleaseDC, kd_ReleaseDC),
    G(GetStockObject, kd_GetStockObject), G(SelectObject, kd_SelectObject),
    G(DeleteObject, kd_DeleteObject), G(GetDeviceCaps, kd_GetDeviceCaps),
    G(GetRgnBox, kd_GetRgnBox), G(CreateRectRgnIndirect, kd_CreateRectRgnIndirect),
    G(CombineRgn, kd_CombineRgn), G(CreateCompatibleDC, kd_CreateCompatibleDC), G(DeleteDC, kd_DeleteDC),
    G(D3DKMTCloseAdapter, kd_D3DKMTStub), G(D3DKMTCreateDCFromMemory, kd_D3DKMTStub),
    G(D3DKMTCreateDevice, kd_D3DKMTStub), G(D3DKMTCreateKeyedMutex2, kd_D3DKMTStub),
    G(D3DKMTDestroyAllocation, kd_D3DKMTStub), G(D3DKMTDestroyDCFromMemory, kd_D3DKMTStub),
    G(D3DKMTDestroyDevice, kd_D3DKMTStub), G(D3DKMTDestroyKeyedMutex, kd_D3DKMTStub),
    G(D3DKMTDestroySynchronizationObject, kd_D3DKMTStub), G(D3DKMTEscape, kd_D3DKMTStub),
    G(D3DKMTOpenAdapterFromLuid, kd_D3DKMTStub), G(D3DKMTOpenKeyedMutex, kd_D3DKMTStub),
    G(D3DKMTOpenResource2, kd_D3DKMTStub), G(D3DKMTOpenResourceFromNtHandle, kd_D3DKMTStub),
    G(D3DKMTOpenSyncObjectFromNtHandle, kd_D3DKMTStub), G(D3DKMTOpenSynchronizationObject, kd_D3DKMTStub),
    G(D3DKMTQueryResourceInfo, kd_D3DKMTStub), G(D3DKMTQueryResourceInfoFromNtHandle, kd_D3DKMTStub),
    G(D3DKMTShareObjects, kd_D3DKMTStub),
    A(AllocateLocallyUniqueId, kd_AllocateLocallyUniqueId),
    {"SETUPAPI.dll", "SetupDiGetClassDevsW", (void *)kd_SetupDiGetClassDevsW, 0},
    {"SETUPAPI.dll", "SetupDiEnumDeviceInterfaces", (void *)kd_SetupDiStub0, 0},
    {"SETUPAPI.dll", "SetupDiGetDeviceInterfaceDetailW", (void *)kd_SetupDiStub0, 0},
    {"SETUPAPI.dll", "SetupDiOpenDevRegKey", (void *)kd_SetupDiStubDevKey, 0},
    U(ChangeDisplaySettingsExW, kd_ChangeDisplaySettingsExW), U(GetMenu, kd_GetMenu),
    U(GetWindowLongPtrA, kd_GetWindowLongPtrA), U(MoveWindow, kd_MoveWindow),
    U(OffsetRect, kd_OffsetRect), U(SetRect, kd_SetRect),
    U(QueryDisplayConfig, kd_QueryDisplayConfig), U(GetDisplayConfigBufferSizes, kd_GetDisplayConfigBufferSizes),
    U(DisplayConfigGetDeviceInfo, kd_DisplayConfigGetDeviceInfo),
    NET(InternetOpenA, kd_InternetOpenA), NET(InternetGetConnectedState, kd_InternetGetConnectedState),
    {"WININET.dll", "InternetReadFile", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "InternetSetOptionA", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "InternetCloseHandle", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "HttpSendRequestA", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "HttpQueryInfoA", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "InternetConnectA", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "InternetCanonicalizeUrlA", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "HttpOpenRequestA", (void *)kd_wsa_noop, 0},
    {"WININET.dll", "InternetCrackUrlA", (void *)kd_wsa_noop, 0},
    WINM(timeBeginPeriod, kd_timeBeginPeriod), WINM(timeEndPeriod, kd_timeEndPeriod),
    WINM(timeGetDevCaps, kd_timeGetDevCaps), WINM(joyGetPosEx, kd_joyStub), WINM(joyGetPos, kd_joyStub),
    WS(WSAStartup, kd_WSAStartup), WS(WSAGetLastError, kd_WSAGetLastError),
    WS(socket, kd_ws_socket), WS(closesocket, kd_wsa_noop), WS(connect, kd_ws_socket),
    WS(select, kd_ws_socket), WS(getaddrinfo, kd_ws_socket), WS(freeaddrinfo, kd_wsa_noop),
    WS(inet_ntop, kd_wsa_noop), WS(getnameinfo, kd_ws_socket), WS(WSAAddressToStringA, kd_ws_socket),
    WS(inet_pton, kd_ws_socket),
    // ws2_32 ordinal imports (not called during startup; succeed/fail cleanly)
    WS(#1, kd_ws_socket), WS(#2, kd_ws_socket), WS(#3, kd_wsa_noop), WS(#4, kd_ws_socket),
    WS(#5, kd_ws_socket), WS(#7, kd_ws_socket), WS(#9, kd_ws_socket), WS(#10, kd_ws_socket),
    WS(#13, kd_ws_socket), WS(#15, kd_ws_socket), WS(#16, kd_ws_socket), WS(#17, kd_ws_socket),
    WS(#18, kd_ws_socket), WS(#19, kd_ws_socket), WS(#20, kd_ws_socket), WS(#21, kd_wsa_noop),
    WS(#23, kd_ws_socket), WS(#151, kd_wsa_noop),
    {"d3d11.dll", "D3D11CreateDevice", (void *)kd_D3D11CreateDevice, 0},
    {"dbghelp.dll", "MiniDumpWriteDump", (void *)kd_wsa_noop, 0},
    {0}
};
