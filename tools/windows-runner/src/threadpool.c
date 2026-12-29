#include "shim.h"
#include "worker.h"
#include <errno.h>
#include <stdatomic.h>

// Minimal threadpool wrappers. Work items really run; timers run on a detached
// pthread. Enough for UCRT's internal threadpool usage.
typedef struct { u64 callback, ctx; atomic_uint refs; } tp_work;
u64 kd_CreateThreadpoolWork(u64 callback, u64 ctx, u64 env)
{
    (void)env;
    tp_work *w = calloc(1, sizeof *w);
    if (!w) return 0;
    w->callback = callback; w->ctx = ctx;
    atomic_init(&w->refs, 1);
    return (u64)w;
}
static void release_work(void *arg)
{
    tp_work *w = arg;
    if (atomic_fetch_sub(&w->refs, 1) == 1) free(w);
}
static void *work_tramp(void *arg)
{
    tp_work *w = arg;
    pthread_cleanup_push(release_work, w);
    bx_call((void *)w->callback, 3, (u64)0, w->ctx, (u64)w);
    pthread_cleanup_pop(1);
    return NULL;
}
u64 kd_SubmitThreadpoolWork(u64 work)
{
    tp_work *w = (tp_work *)work;
    if (!w) return 0;
    atomic_fetch_add(&w->refs, 1);
    if (kd_spawn_callback(work_tramp, w)) { release_work(w); return 0; }
    return 1;
}
u64 kd_CloseThreadpoolWork(u64 work) { if (work) release_work((void *)work); return 0; }

typedef struct {
    u64 callback, ctx, timer;
    pthread_mutex_t lock;
    pthread_cond_t cv;
    int stop, has_timer, running;
    struct timespec due;
    u32 period_ms;
} tp_timer;
static void *timer_tramp(void *arg)
{
    tp_timer *t = arg;
    pthread_mutex_lock(&t->lock);
    while (!t->stop) {
        if (!t->has_timer) { pthread_cond_wait(&t->cv, &t->lock); continue; }
        struct timespec due = t->due;
        int rc = pthread_cond_timedwait(&t->cv, &t->lock, &due);
        if (rc != ETIMEDOUT || t->stop || !t->has_timer ||
            t->due.tv_sec != due.tv_sec || t->due.tv_nsec != due.tv_nsec) continue;
        if (t->period_ms) {
            clock_gettime(CLOCK_REALTIME, &t->due);
            kd_ts_add_ns(&t->due, (int64_t)t->period_ms * 1000000);
        } else t->has_timer = 0;
        t->running = 1;
        pthread_mutex_unlock(&t->lock);
        bx_call((void *)t->callback, 3, (u64)0, t->ctx, t->timer);
        pthread_mutex_lock(&t->lock);
        t->running = 0;
        pthread_cond_broadcast(&t->cv);
    }
    pthread_mutex_unlock(&t->lock);
    pthread_cond_destroy(&t->cv);
    pthread_mutex_destroy(&t->lock);
    free(t);
    return NULL;
}
u64 kd_CreateThreadpoolTimer(u64 callback, u64 ctx, u64 env)
{
    (void)env;
    tp_timer *t = calloc(1, sizeof *t);
    if (!t) return 0;
    t->callback = callback; t->ctx = ctx; t->timer = (u64)t;
    pthread_mutex_init(&t->lock, NULL);
    pthread_cond_init(&t->cv, NULL);
    if (kd_spawn_callback(timer_tramp, t)) {
        pthread_cond_destroy(&t->cv);
        pthread_mutex_destroy(&t->lock);
        free(t);
        return 0;
    }
    return (u64)t;
}
u64 kd_SetThreadpoolTimer(u64 timer, u64 due_ft, u64 period_ms, u64 window)
{
    (void)window;
    tp_timer *t = (tp_timer *)timer;
    if (!t) return 0;
    pthread_mutex_lock(&t->lock);
    if (!due_ft) { t->has_timer = 0; }
    else {
        // Negative FILETIME is relative in 100 ns units. NULL cancels.
        u64 ft = *(u64 *)due_ft;
        if ((int64_t)ft < 0) {
            clock_gettime(CLOCK_REALTIME, &t->due);
            u64 ticks = 0 - ft;
            t->due.tv_sec += ticks / 10000000;
            kd_ts_add_ns(&t->due, (ticks % 10000000) * 100);
        } else {
            u64 ticks = ft > 116444736000000000ull ? ft - 116444736000000000ull : 0;
            t->due.tv_sec = ticks / 10000000;
            t->due.tv_nsec = (ticks % 10000000) * 100;
        }
        t->period_ms = (u32)period_ms;
        t->has_timer = 1;
    }
    pthread_cond_signal(&t->cv);
    pthread_mutex_unlock(&t->lock);
    return 0;
}
u64 kd_WaitForThreadpoolTimerCallbacks(u64 timer, u64 cancel)
{
    (void)cancel; // Single worker, no queued callbacks.
    tp_timer *t = (tp_timer *)timer;
    if (!t) return 0;
    pthread_mutex_lock(&t->lock);
    while (t->running) pthread_cond_wait(&t->cv, &t->lock);
    pthread_mutex_unlock(&t->lock);
    return 0;
}
u64 kd_CloseThreadpoolTimer(u64 timer)
{
    tp_timer *t = (tp_timer *)timer;
    if (!t) return 0;
    pthread_mutex_lock(&t->lock); t->stop = 1; pthread_cond_signal(&t->cv); pthread_mutex_unlock(&t->lock);
    return 0;
}
