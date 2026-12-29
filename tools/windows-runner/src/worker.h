#pragma once
#include <stdint.h>
#include <time.h>

_Noreturn void kd_exit_thread(uint64_t code);
int kd_spawn_callback(void *(*fn)(void *), void *arg);

uint64_t kd_CreateThreadpoolWork(uint64_t callback, uint64_t ctx, uint64_t env);
uint64_t kd_SubmitThreadpoolWork(uint64_t work);
uint64_t kd_CloseThreadpoolWork(uint64_t work);
uint64_t kd_CreateThreadpoolTimer(uint64_t callback, uint64_t ctx, uint64_t env);
uint64_t kd_SetThreadpoolTimer(uint64_t timer, uint64_t due_ft, uint64_t period_ms, uint64_t window);
uint64_t kd_WaitForThreadpoolTimerCallbacks(uint64_t timer, uint64_t cancel);
uint64_t kd_CloseThreadpoolTimer(uint64_t timer);

static inline void kd_ts_add_ns(struct timespec *ts, int64_t ns)
{
    ts->tv_sec += ns / 1000000000ll;
    ts->tv_nsec += (long)(ns % 1000000000ll);
    if (ts->tv_nsec >= 1000000000L) { ts->tv_sec++; ts->tv_nsec -= 1000000000L; }
    if (ts->tv_nsec < 0) { ts->tv_sec--; ts->tv_nsec += 1000000000L; }
}
