// Win64 reservations start on 64 KiB boundaries. Protect, discard and
// recommit in host pages, including on Android devices with 16 KiB pages.
#include "win_memory.h"
#include <pthread.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <stdlib.h>
#include <unistd.h>

enum { COMMIT = 0x1000, RESERVE = 0x2000, DECOMMIT = 0x4000, RELEASE = 0x8000 };
enum { GRANULARITY = 65536, NO_MEMORY = 8, INVALID_PARAMETER = 87, INVALID_ADDRESS = 487 };
typedef struct { u64 base, end; } region;
static region *regions;
static size_t count, capacity;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

static u64 fail(u32 e) { set_last_error(e); return 0; }

// First reservation with an end above addr. Also the insertion point in a gap.
static size_t search(u64 addr)
{
    size_t lo = 0, hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (regions[mid].end <= addr) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

void win_query_reservation(u64 addr, u64 *base, u64 *end)
{
    // VirtualQuery may be running while other threads are suspended. Fall
    // back to the kernel mapping if the reservation list is being updated.
    if (pthread_mutex_trylock(&mutex)) return;
    size_t i = search(addr);
    if (i < count && regions[i].base <= addr) {
        *base = regions[i].base;
        if (*end > regions[i].end) *end = regions[i].end;
    }
    pthread_mutex_unlock(&mutex);
}

static int span(u64 addr, u64 size, u64 page, u64 align, region *r)
{
    if (!size || size > UINT64_MAX - (page - 1) || addr > UINT64_MAX - (page - 1) - size)
        return 0;
    r->base = addr & -align;
    r->end = (addr + size + page - 1) & -page;
    return 1;
}

static u64 reserve(region r, int prot, u64 page)
{
    u64 size = r.end - r.base;
    u64 extra = r.base ? 0 : GRANULARITY - page;
    if (size > SIZE_MAX - extra) return fail(NO_MEMORY);
    // An explicit address is a hint only. Never replace an existing mapping.
    void *raw = mmap((void *)r.base, size + extra, prot,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (raw == MAP_FAILED) return fail(NO_MEMORY);
    if (r.base && r.base != (u64)raw) {
        munmap(raw, size);
        return fail(INVALID_ADDRESS);
    }
    u64 prefix = -(u64)raw & (GRANULARITY - 1);
    if (prefix) munmap(raw, prefix);
    r.base = (u64)raw + prefix;
    r.end = r.base + size;
    if (extra > prefix) munmap((void *)r.end, extra - prefix);

    if (count == capacity) {
        size_t next = capacity ? capacity * 2 : 256;
        region *p = realloc(regions, next * sizeof *p);
        if (!p) {
            munmap((void *)r.base, size);
            return fail(NO_MEMORY);
        }
        regions = p;
        capacity = next;
    }
    size_t i = search(r.base);
    memmove(regions + i + 1, regions + i, (count - i) * sizeof r);
    regions[i] = r;
    ++count;
    return r.base;
}

u64 win_alloc(u64 addr, u64 size, u32 type, int prot)
{
    region r;
    u64 page = sysconf(_SC_PAGESIZE);
    int fresh = !addr || (type & RESERVE);
    if (!(type & (RESERVE | COMMIT)) || page > GRANULARITY ||
        !span(addr, size, page, fresh ? GRANULARITY : page, &r))
        return fail(INVALID_PARAMETER);
    if (addr && !r.base) return fail(INVALID_ADDRESS);
    if (!(type & COMMIT)) prot = PROT_NONE;
    pthread_mutex_lock(&mutex);
    u64 base = 0;
    if (fresh) base = reserve(r, prot, page);
    else {
        size_t i = search(r.base);
        if (i < count && regions[i].base <= r.base && regions[i].end >= r.end &&
            !mprotect((void *)r.base, r.end - r.base, prot)) base = r.base;
        else set_last_error(INVALID_ADDRESS);
    }
    pthread_mutex_unlock(&mutex);
    if (base && (prot & PROT_EXEC)) bx_register_code((void *)base, r.end - r.base, prot);
    return base;
}

u64 win_free(u64 addr, u64 size, u32 type)
{
    if ((type != DECOMMIT && type != RELEASE) || (type == RELEASE && size))
        return fail(INVALID_PARAMETER);
    u64 page = sysconf(_SC_PAGESIZE);
    int ok = 0;
    pthread_mutex_lock(&mutex);
    size_t i = search(addr);
    if (i < count && regions[i].base <= addr) {
        region r = regions[i];
        if (type == RELEASE) {
            if (addr == r.base && !munmap((void *)addr, r.end - addr)) {
                --count;
                memmove(regions + i, regions + i + 1, (count - i) * sizeof r);
                ok = 1;
            }
        } else if ((!size && addr == r.base) ||
                   (span(addr, size, page, page, &r) && r.end <= regions[i].end)) {
            ok = !madvise((void *)r.base, r.end - r.base, MADV_DONTNEED) &&
                 !mprotect((void *)r.base, r.end - r.base, PROT_NONE);
        }
    }
    pthread_mutex_unlock(&mutex);
    return ok ? 1 : fail(INVALID_ADDRESS);
}

// Win64 PROCESS_MEMORY_COUNTERS, followed by the EX-only PrivateUsage.
typedef struct {
    u32 cb, faults;
    u64 peak_rss, rss, paged_peak, paged, nonpaged_peak, nonpaged;
    u64 commit, peak_commit, private_bytes;
} process_memory;
_Static_assert(offsetof(process_memory, private_bytes) == 72 && sizeof(process_memory) == 80,
               "Win64 process memory counter layout");

u64 win_process_memory(u64 process, void *out, u32 size)
{
    if (process != (u64)-1) return fail(ERROR_INVALID_HANDLE);
    if (!out) return fail(INVALID_PARAMETER);
    u32 basic = offsetof(process_memory, private_bytes);
    if (size < basic) return fail(ERROR_INSUFFICIENT_BUFFER);
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) return fail(ERROR_NOT_SUPPORTED);
    FILE *fp = fopen("/proc/self/status", "r");
    if (!fp) return fail(ERROR_NOT_SUPPORTED);
    char line[192];
    unsigned long long rss = 0, anon = 0, swap = 0;
    while (fgets(line, sizeof line, fp)) {
        if (!strncmp(line, "VmRSS:", 6)) rss = strtoull(line + 6, NULL, 10);
        else if (!strncmp(line, "RssAnon:", 8)) anon = strtoull(line + 8, NULL, 10);
        else if (!strncmp(line, "VmSwap:", 7)) { swap = strtoull(line + 7, NULL, 10); break; }
    }
    fclose(fp);
    if (!rss) return fail(ERROR_NOT_SUPPORTED);

    // Virtual reservations and mapped game files aren't private commit.
    // Android exposes anonymous RAM and private swap, but no commit peak.
    u64 commit = (anon + swap) * 1024;
    static u64 high;
    u64 peak = __atomic_load_n(&high, __ATOMIC_RELAXED);
    while (peak < commit && !__atomic_compare_exchange_n(&high, &peak, commit, 0,
                                                         __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
    process_memory info = {
        .cb = size >= sizeof info ? sizeof info : basic,
        .faults = (u32)(usage.ru_minflt + usage.ru_majflt),
        .rss = rss * 1024, .peak_rss = (u64)usage.ru_maxrss * 1024,
        .commit = commit, .private_bytes = commit, .peak_commit = peak > commit ? peak : commit
    };
    if (info.peak_rss < info.rss) info.peak_rss = info.rss;
    memcpy(out, &info, info.cb);
    return 1;
}

typedef struct { unsigned long long total, avail, swap, free_swap; } memory_kb;
static int read_memory(memory_kb *m)
{
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp) return 0;
    char line[192];
    int found = 0;
    while (fgets(line, sizeof line, fp)) {
        if (sscanf(line, "MemTotal: %llu", &m->total) == 1) continue;
        if (sscanf(line, "MemAvailable: %llu", &m->avail) == 1) { found = 1; continue; }
        if (sscanf(line, "SwapTotal: %llu", &m->swap) == 1) continue;
        if (sscanf(line, "SwapFree: %llu", &m->free_swap) == 1) break;
    }
    fclose(fp);
    return found && m->total && m->avail <= m->total && m->free_swap <= m->swap;
}

// Use Droid Deck's low-memory floor on the cache worker only. A missing
// MemAvailable estimate shouldn't prevent a cache write on older systems.
int win_memory_pressure(size_t extra)
{
    memory_kb m = {0};
    if (!read_memory(&m)) return 0;
    u64 floor_kb = m.total / 8;
    if (floor_kb < 640 * 1024) floor_kb = 640 * 1024;
    if (floor_kb > 2048 * 1024) floor_kb = 2048 * 1024;
    return m.avail <= floor_kb || extra > (m.avail - floor_kb) * 1024;
}

u64 win_memory_status(u32 *out)
{
    if (!out || out[0] != 64) return fail(INVALID_PARAMETER);
    // Android has no per-process Windows commit limit. Approximate it with
    // RAM plus swap, and subtract this process's mappings for virtual space.
    memory_kb m = {0};
    if (!read_memory(&m)) return fail(ERROR_NOT_SUPPORTED);
    unsigned long long pages = 0;
    FILE *fp = fopen("/proc/self/statm", "r");
    if (!fp) return fail(ERROR_NOT_SUPPORTED);
    int read_pages = fscanf(fp, "%llu", &pages);
    fclose(fp);
    if (read_pages != 1) return fail(ERROR_NOT_SUPPORTED);
    u64 space = WIN_HIGH - WIN_LOW + 1, used = pages * sysconf(_SC_PAGESIZE);
    u64 values[] = {m.total * 1024, m.avail * 1024, (m.total + m.swap) * 1024,
                    (m.avail + m.free_swap) * 1024, space, used < space ? space - used : 0, 0};
    out[1] = (u32)((m.total - m.avail) * 100 / m.total);
    memcpy(out + 2, values, sizeof values);
    return 1;
}
