// What GameMaker and DXVK 1.10.3 need beyond the other tables: the old msvcrt names, and a few
// Windows functions that can safely do nothing here (dialogs, hooks, raw input, Media Foundation).
#define _GNU_SOURCE
#include "shim.h"
#include <pthread.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

// msvcrt's stdin, stdout and stderr are the first three entries of one array of 48-byte FILEs.
static uint8_t iob[3][48];
static void *iob_func(void) { return iob; }
static FILE *real(void *f)
{
    if ((uint8_t *)f == iob[0]) return stdin;
    if ((uint8_t *)f == iob[1] || (uint8_t *)f == iob[2]) return stderr;
    return f;
}
static size_t x_fwrite(const void *p, size_t s, size_t n, void *f) { return fwrite(p, s, n, real(f)); }
static size_t x_fread(void *p, size_t s, size_t n, void *f) { return fread(p, s, n, real(f)); }
static int x_fputs(const char *s, void *f) { return fputs(s, real(f)); }
static int x_fputc(int c, void *f) { return fputc(c, real(f)); }
static int x_getc(void *f) { return fgetc(real(f)); }
static int x_ungetc(int c, void *f) { return ungetc(c, real(f)); }
static int x_fflush(void *f) { return fflush(f ? real(f) : NULL); }
static int x_fileno(void *f) { return fileno(real(f)); }
static int x_setvbuf(void *f, char *b, int m, size_t n) { (void)f; (void)b; (void)m; (void)n; return 0; }
static int x_fgetpos(void *f, int64_t *p) { *p = ftello(real(f)); return *p < 0; }
static int x_fsetpos(void *f, const int64_t *p) { return fseeko(real(f), *p, SEEK_SET); }
static int x_text(void *f, const char *fmt) { return fputs(fmt, real(f)); }   // only used for last words
static int x_printf(const char *fmt) { return fputs(fmt, stderr); }
static int64_t x_filelengthi64(int fd) { off_t at = lseek(fd, 0, SEEK_CUR), n = lseek(fd, 0, SEEK_END); lseek(fd, at, SEEK_SET); return n; }

static pthread_mutex_t locks[64];
static void __attribute__((constructor)) make_locks(void)
{
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    for (int i = 0; i < 64; ++i) pthread_mutex_init(&locks[i], &a);
}
static void x_lock(u32 i) { pthread_mutex_lock(&locks[i & 63]); }
static void x_unlock(u32 i) { pthread_mutex_unlock(&locks[i & 63]); }
static void x_amsg_exit(int n) { fprintf(stderr, "[windows] runtime error %d\n", n); _Exit(17); }
static char *x_ultoa(u32 v, char *out, int radix)
{
    char tmp[33]; int n = 0;
    do { int d = v % (u32)radix; tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= (u32)radix; } while (v);
    for (int i = 0; i < n; ++i) out[i] = tmp[n - 1 - i];
    out[n] = 0;
    return out;
}
static u64 zero(void) { return 0; }

// Interlocked singly linked lists. The x64 header is a 16-bit depth and
// 48-bit sequence, then the first entry. Windows swaps both halves at once.
typedef struct { u64 state, first; } slist;
static pthread_mutex_t slist_lock = PTHREAD_MUTEX_INITIALIZER;
static u64 slist_state(u64 state, int depth) { return ((state >> 16) + 1) << 16 | (uint16_t)depth; }
static void x_slist_init(slist *l) { l->state = l->first = 0; }
static u64 x_slist_push(slist *l, u64 *entry)
{
    pthread_mutex_lock(&slist_lock);
    u64 old = l->first;
    *entry = old;
    l->first = (u64)entry;
    l->state = slist_state(l->state, (uint16_t)l->state + 1);
    pthread_mutex_unlock(&slist_lock);
    return old;
}
static u64 x_slist_pop(slist *l)
{
    pthread_mutex_lock(&slist_lock);
    u64 entry = l->first;
    if (entry) {
        l->first = *(u64 *)entry;
        l->state = slist_state(l->state, (uint16_t)l->state - 1);
    }
    pthread_mutex_unlock(&slist_lock);
    return entry;
}
static u64 x_slist_flush(slist *l)
{
    pthread_mutex_lock(&slist_lock);
    u64 entry = l->first;
    l->first = 0;
    l->state = slist_state(l->state, 0);
    pthread_mutex_unlock(&slist_lock);
    return entry;
}
static u64 x_slist_depth(slist *l)
{
    pthread_mutex_lock(&slist_lock);
    u64 depth = (uint16_t)l->state;
    pthread_mutex_unlock(&slist_lock);
    return depth;
}

// Eight processors, as in GetSystemInfo: one core each, in one package, NUMA node and group. Unreal
// counts its cores here. With none it starts no render thread, but its workers still run side by side
// and each one takes itself for the render thread.
static u64 x_processors(u32 wanted, uint8_t *out, u32 *size)
{
    enum { CORE, NODE, CACHE, PACKAGE, GROUP, ALL = 0xffff, CPUS = 8 };
    if (!size || (wanted > GROUP && wanted != ALL)) { set_last_error(87); return 0; }
    if (wanted == CACHE) { set_last_error(50); return 0; } // Unknown here.
    static const uint8_t kinds[] = {CORE, NODE, PACKAGE, GROUP};
    u32 need = 0;
    for (int pass = 0; pass < 2; ++pass) {
        u32 at = 0;
        for (int k = 0; k < 4; ++k) {
            u32 kind = kinds[k], bytes = kind == GROUP ? 80 : 48;
            if (wanted != ALL && wanted != kind) continue;
            for (int i = 0; i < (kind == CORE ? CPUS : 1); ++i, at += bytes) {
                if (!pass) continue;
                uint8_t *p = out + at;
                memset(p, 0, bytes);
                ((u32 *)p)[0] = kind; ((u32 *)p)[1] = bytes;
                if (kind == GROUP) {
                    *(uint16_t *)(p + 8) = *(uint16_t *)(p + 10) = 1;  // groups: most, active
                    p[32] = p[33] = CPUS;                              // processors: most, active
                    *(u64 *)(p + 72) = (1u << CPUS) - 1;
                } else {
                    *(uint16_t *)(p + 30) = 1;                         // one group mask follows
                    *(u64 *)(p + 32) = kind == CORE ? 1u << i : (1u << CPUS) - 1;
                }
            }
        }
        if (pass) break;
        need = at;
        u32 room = *size;
        *size = need;
        if (!out || room < need) { set_last_error(122); return 0; }
    }
    return 1;
}
// Android decides where threads run. The answer is the mask from before: every processor.
static u64 x_thread_affinity(u64 thread, u64 mask)
{
    (void)thread;
    if (!(mask & 0xff)) { set_last_error(87); return 0; }
    return 0xff;
}

// FILETIMEs count 100 ns. The runner is the only process a game can ask about.
static u64 ticks(struct timeval t) { return (u64)t.tv_sec * 10000000 + (u64)t.tv_usec * 10; }
static u64 process_start;
static void __attribute__((constructor)) remember_start(void)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    process_start = ((u64)t.tv_sec + 11644473600ull) * 10000000 + (u64)t.tv_nsec / 100;
}
static u64 x_process_times(u64 process, u64 *created, u64 *ended, u64 *kernel, u64 *user)
{
    struct rusage r;
    if (process != (u64)-1 || !created || !ended || !kernel || !user || getrusage(RUSAGE_SELF, &r)) return 0;
    *created = process_start; *ended = 0; *kernel = ticks(r.ru_stime); *user = ticks(r.ru_utime);
    return 1;
}
static u64 one(void) { return 1; }
static u64 fail(void) { return 0x80004001; }                                   // E_NOTIMPL
// GameMaker shows an error in a dialog. Let it fill the dialog in, and put the text in the log.
static u64 x_dialog_text(u64 dialog, u32 item, const WCHAR16 *text)
{
    char *t = text ? w2u(text, -1) : strdup("");
    (void)dialog; fprintf(stderr, "[game error] %u: %s\n", item, t); free(t); return 1;
}
static u64 x_dialog_textA(u64 dialog, u32 item, const char *text)
{ (void)dialog; fprintf(stderr, "[game error] %u: %s\n", item, text ? text : ""); return 1; }
static u64 x_dialog(u64 instance, u64 template, u64 parent, u64 proc, u64 param)
{
    (void)instance; (void)template; (void)parent;
    if (proc) bx_call((void *)proc, 4, (u64)0xd1a, (u64)0x110 /* WM_INITDIALOG */, (u64)0, param);
    return 0;
}
static u64 x_message(u64 w, const WCHAR16 *text, const WCHAR16 *title, u32 type)
{
    (void)w; (void)type;
    char *a = text ? w2u(text, -1) : strdup(""), *b = title ? w2u(title, -1) : strdup("");
    fprintf(stderr, "[windows] message box: %s: %s\n", b, a);
    free(a); free(b);
    return 1;
}
static u64 x_messageA(u64 w, const char *text, const char *title, u32 type)
{ (void)w; (void)type; fprintf(stderr, "[windows] message box: %s: %s\n", title ? title : "", text ? text : ""); return 1; }
static u64 x_raw_list(u64 list, u32 *n, u32 size) { (void)list; (void)size; if (n) *n = 0; return 0; }
u64 holo_modesA(const char *device, u32 index, uint8_t *mode);

#define C(n, f) {"msvcrt.dll", n, (void *)(f), 0}
#define K(n, f) {"KERNEL32.dll", n, (void *)(f), 0}
#define U(n, f) {"USER32.dll", n, (void *)(f), 0}
#define M(n) {"MF.dll", n, (void *)fail, 0}, {"MFPlat.DLL", n, (void *)fail, 0}
bx_import_t more_shims[] = {
    C("__iob_func", iob_func), C("fwrite", x_fwrite), C("fread", x_fread), C("fputs", x_fputs), C("fputc", x_fputc),
    C("putc", x_fputc), C("getc", x_getc), C("ungetc", x_ungetc), C("fflush", x_fflush), C("_fileno", x_fileno),
    C("setvbuf", x_setvbuf), C("fgetpos", x_fgetpos), C("fsetpos", x_fsetpos), C("fprintf", x_text), C("vfprintf", x_text),
    C("printf", x_printf), C("_filelengthi64", x_filelengthi64), C("_lock", x_lock), C("_unlock", x_unlock),
    C("_amsg_exit", x_amsg_exit), C("_ultoa", x_ultoa), C("___lc_codepage_func", zero), C("__setusermatherr", zero),
    C("signal", zero), C("_setjmp", zero), C("_close", close),
    K("AddVectoredExceptionHandler", one), K("RemoveVectoredExceptionHandler", one), K("GetHandleInformation", zero),
    K("IsDBCSLeadByteEx", zero), K("GetProcessTimes", x_process_times),
    K("GetLogicalProcessorInformationEx", x_processors), K("SetThreadAffinityMask", x_thread_affinity),
    K("InitializeSListHead", x_slist_init), K("InterlockedPushEntrySList", x_slist_push),
    K("InterlockedPopEntrySList", x_slist_pop), K("InterlockedFlushSList", x_slist_flush),
    K("QueryDepthSList", x_slist_depth),
    U("MessageBoxW", x_message), U("MessageBoxA", x_messageA), U("GetRawInputDeviceList", x_raw_list),
    U("GetRawInputDeviceInfoA", zero), U("GetFocus", one), U("EnumDisplaySettingsA", holo_modesA),
    U("SetWindowsHookExW", one), U("UnhookWindowsHookEx", one), U("CallNextHookEx", zero), U("FindWindowA", zero),
    U("FindWindowExA", zero), U("SetParent", zero), U("keybd_event", zero), U("GetDlgItem", zero), U("EndDialog", zero),
    U("SetDlgItemTextW", x_dialog_text), U("SetDlgItemTextA", x_dialog_textA), U("GetDlgItemTextW", zero), U("DialogBoxParamW", x_dialog),
    U("CreateDialogParamW", zero), U("DrawTextW", zero),
    M("MFCreateMediaType"), M("MFCreateSourceResolver"), M("MFCreateMediaSession"), M("MFCreateTopology"),
    M("MFCreateTopologyNode"), M("MFGetService"), M("MFCreateAudioRendererActivate"), M("MFCreateSampleGrabberSinkActivate"),
    {0}
};
