// Developer build only. The Windows entry thread and presenter may differ.
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

typedef struct x64emu_s x64emu_t;
typedef struct dynablock_s dynablock_t;
dynablock_t *__real_DBGetBlock(x64emu_t *, uintptr_t, int, int);
dynablock_t *__real_FillBlock64(uintptr_t, int, int, int, int);

static _Thread_local int entry_thread;
static clockid_t entry_clock;
static _Atomic int ready;
static _Atomic uint64_t requests, lookup_ns, fills, fill_ns, worker_fills;

static uint64_t now_ns(clockid_t clock)
{
    struct timespec t;
    if (clock_gettime(clock, &t)) return 0;
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

// Box64's direct jumps between translated blocks never enter DBGetBlock.
// Its slow path can call FillBlock64, so these times overlap.
dynablock_t *__wrap_DBGetBlock(x64emu_t *emu, uintptr_t pc, int create, int is32)
{
    if (!entry_thread) return __real_DBGetBlock(emu, pc, create, is32);
    uint64_t start = now_ns(CLOCK_MONOTONIC);
    dynablock_t *block = __real_DBGetBlock(emu, pc, create, is32);
    lookup_ns += now_ns(CLOCK_MONOTONIC) - start;
    ++requests;
    return block;
}

dynablock_t *__wrap_FillBlock64(uintptr_t pc, int is32, int limit, int fresh, int noalt)
{
    uint64_t start = entry_thread ? now_ns(CLOCK_MONOTONIC) : 0;
    dynablock_t *block = __real_FillBlock64(pc, is32, limit, fresh, noalt);
    if (entry_thread) {
        fill_ns += now_ns(CLOCK_MONOTONIC) - start;
        ++fills;
    } else ++worker_fills;
    return block;
}

static uint64_t last_cpu;

void jit_profile_start(void)
{
    if (pthread_getcpuclockid(pthread_self(), &entry_clock)) return;
    last_cpu = now_ns(entry_clock);
    worker_fills = 0;
    entry_thread = 1;
    ready = 1;
}

void jit_profile_frame(unsigned frame, double wall_ms)
{
    if (!ready) return;
    uint64_t cpu = now_ns(entry_clock);
    if (!cpu) return;
    unsigned long long calls = atomic_exchange(&requests, 0);
    unsigned long long builds = atomic_exchange(&fills, 0);
    unsigned long long others = atomic_exchange(&worker_fills, 0);
    double lookup = atomic_exchange(&lookup_ns, 0) / 1e6;
    double build = atomic_exchange(&fill_ns, 0) / 1e6;
    if (frame > 1 && wall_ms >= 500.0)
        fprintf(stderr, "[jit] frame %u wall %.1fms main CPU %.1fms lookup %llu/%.1fms "
                "fill %llu/%.1fms other fills %llu\n", frame, wall_ms,
                (cpu - last_cpu) / 1e6, calls, lookup, builds, build, others);
    last_cpu = cpu;
}
