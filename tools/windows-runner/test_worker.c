// Run the Windows thread shim with real pthreads and mock only guest code.
#include "src/shim_core.c"
#include <assert.h>
#include <stdarg.h>

static pthread_mutex_t loader = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local int phase;
static atomic_int finished;
static _Alignas(16) uint8_t image[256];
static int entry, tls;
static u64 callbacks[] = {(u64)&tls, 0};

void kd_loader_enter(void) { pthread_mutex_lock(&loader); }
void kd_loader_leave(void) { pthread_mutex_unlock(&loader); }
pe_image_t *kd_library_image(void *handle) { (void)handle; return NULL; }
void shim_note_stack(void *lo, void *hi) { assert(lo && hi); }
void *bx_current_emu(void) { return &phase; }
void bx_set_gs(void *p) { assert(p == cur_teb()); }
void bx_main_stack(void **lo, void **hi) { *lo = image; *hi = image + sizeof image; }
void bx_thread_setup_on(void *lo, size_t size) { assert(lo && size); }
void bx_thread_setup(size_t size, void **lo, void **hi)
{
    if (!*lo) *lo = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    *hi = (char*)*lo + size;
}
int bx_suspend_regs(void *uc, u64 *regs, u64 *rip, u64 *rsp, u64 sp)
{ (void)uc; (void)regs; (void)rip; (void)rsp; (void)sp; abort(); }
void bx_get_regs(void *emu, u64 *regs, u64 *rip)
{ (void)emu; (void)regs; (void)rip; abort(); }

static u32 *thread_data(void)
{
    teb_t *t = cur_teb();
    assert(t && t->self == (u64)t && t->tid == gettid_() && t->tls_pointer);
    return (u32*)((u64*)t->tls_pointer)[0];
}
void kd_libraries_thread(u32 reason)
{
    if (reason == 2) {
        assert(!phase && *thread_data() == 42);
        phase = 1;
    } else {
        assert(reason == 3 && phase == 4 && *thread_data() == 99);
        phase = 5;
        atomic_fetch_add(&finished, 1);
    }
}
static void *run_worker(void *arg)
{
    assert(phase == 2 && *thread_data() == 42);
    *thread_data() = 99;
    phase = 3;
    if (arg) kd_exit_thread(87);
    return (void*)23;
}
u64 bx_call(void *fn, int nargs, ...)
{
    va_list ap;
    va_start(ap, nargs);
    u64 arg = va_arg(ap, u64);
    if (fn == &entry) {
        assert(nargs == 1);
        va_end(ap);
        return (u64)run_worker((void*)arg);
    }
    assert(fn == &tls && nargs == 3 && arg == (u64)image);
    u64 reason = va_arg(ap, u64);
    assert((reason == 2 && phase == 1) || (reason == 3 && phase == 3));
    ++phase;
    va_end(ap);
    return 0;
}

int main(void)
{
    alarm(15);
    u64 *dir = (u64*)(image + 64);
    dir[0] = (u64)image;
    dir[1] = dir[0] + 4;
    dir[2] = (u64)(image + 128);
    dir[3] = (u64)callbacks;
    *(u32*)image = 42;
    shim_set_image(image, sizeof image, 64);
    shim_thread_attach(1);
    *thread_data() = 71;
    for (u64 explicit_exit = 0; explicit_exit <= 1; ++explicit_exit) {
        u32 id = 0, code = 0;
        kd_loader_enter();
        u64 h = CreateThread(0, 0, (u64)&entry, explicit_exit, 4, (u64)&id);
        assert(h && id && ResumeThread(h) == 1);
        assert(GetExitCodeThread(h, (u64)&code) && code == 259);
        kd_loader_leave();
        assert(WaitForSingleObjectEx(h, 5000, 0) == 0);
        assert(GetExitCodeThread(h, (u64)&code) && code == (explicit_exit ? 87 : 23));
        assert(atomic_load(&finished) == (int)explicit_exit + 1);
        h_close(h);
    }
    pthread_t chore;
    assert(!shim_spawn(run_worker, NULL, &chore) && !pthread_join(chore, NULL));
    assert(!kd_spawn_callback(run_worker, NULL));
    while (atomic_load(&finished) < 4) sched_yield();
    assert(!phase && *thread_data() == 71);
    puts("Guest worker lifecycle tests passed");
    return 0;
}
