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
static _Atomic uint64_t reads, read_bytes, read_ns, read_cpu_ns, slow_reads, slow_read_ns;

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

// Measure only the Windows entry thread. The presenter can sample from
// another thread, so publish totals rather than thread-local counters.
static _Thread_local uint64_t read_start, read_cpu_start;

void jit_profile_read_start(void)
{
    if (!entry_thread) return;
    read_cpu_start = now_ns(CLOCK_THREAD_CPUTIME_ID);
    read_start = now_ns(CLOCK_MONOTONIC);
}

void jit_profile_read_end(uint32_t bytes)
{
    if (!entry_thread) return;
    uint64_t end = now_ns(CLOCK_MONOTONIC);
    uint64_t cpu = now_ns(CLOCK_THREAD_CPUTIME_ID);
    if (read_start && end >= read_start) {
        uint64_t elapsed = end - read_start;
        read_ns += elapsed;
        if (elapsed >= 1000000) {
            ++slow_reads;
            slow_read_ns += elapsed;
        }
    }
    if (read_cpu_start && cpu >= read_cpu_start) read_cpu_ns += cpu - read_cpu_start;
    read_bytes += bytes;
    ++reads;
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
    unsigned long long calls_read = atomic_exchange(&reads, 0);
    unsigned long long slow = atomic_exchange(&slow_reads, 0);
    double slow_ms = atomic_exchange(&slow_read_ns, 0) / 1e6;
    double mib = atomic_exchange(&read_bytes, 0) / 1048576.0;
    double read_ms = atomic_exchange(&read_ns, 0) / 1e6;
    double read_cpu_ms = atomic_exchange(&read_cpu_ns, 0) / 1e6;
    if (frame > 1 && wall_ms >= 500.0)
        fprintf(stderr, "[jit] frame %u wall %.1fms main CPU %.1fms lookup %llu/%.1fms "
                "fill %llu/%.1fms other fills %llu reads %llu/%.1fMiB/%.1fms (CPU %.1fms) "
                "slow reads %llu/%.1fms\n",
                frame, wall_ms, (cpu - last_cpu) / 1e6, calls, lookup, builds, build, others,
                calls_read, mib, read_ms, read_cpu_ms, slow, slow_ms);
    last_cpu = cpu;
}
