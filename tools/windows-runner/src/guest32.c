// Opt-in i386 interpreter probe. Keep the normal Box64 x64 bootstrap and bridge format.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "core.h"
#include "debug.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "box64context.h"
#include "bridge.h"
#include "tools/bridge_private.h"
#include "regs.h"
#include "box64cpu.h"
#include "bx.h"
#include "pe32.h"

#define STACK_SIZE (2u << 20)
static uint8_t *stack;
static onebridge_t *gates;

// Each listed function accepts only DWORDs, guest buffers or small handle
// table indices. A native pointer or a 64-bit result needs its own adapter.
#define IMPORTS(X) \
    X(GetStdHandle, 1) \
    X(WriteFile, 5) \
    X(ReadFile, 5) \
    X(CloseHandle, 1) \
    X(GetCurrentThreadId, 0) \
    X(GetCurrentProcessId, 0) \
    X(GetLastError, 0) \
    X(SetLastError, 1) \
    X(ExitProcess, 1)

typedef struct {
    const char *name;
    unsigned words;
    void *fn;
} entry32;
#define DESCRIBE(name, n) {#name, n, NULL},
static entry32 api[] = { IMPORTS(DESCRIBE) };
#define COUNT (sizeof api / sizeof api[0])

static void invoke(void *context, void *data)
{
    x64emu_t *emu = context;
    entry32 *call = data;
    uintptr_t sp = R_ESP;
    size_t bytes = (call->words + 1) * 4;
    if (sp < (uintptr_t)stack || sp > (uintptr_t)stack + STACK_SIZE - bytes) {
        fprintf(stderr, "[i386] invalid stack for %s\n", call->name);
        R_RAX = 3;
        emu->quit = 1;
        return;
    }
    uint32_t a[5] = {0};
    memcpy(a, (void *)(sp + 4), bytes - 4);
    typedef uint64_t u;
    u result;
    switch (call->words) {
    case 0: result = ((u (*)(void))call->fn)(); break;
    case 1: result = ((u (*)(u))call->fn)(a[0]); break;
    case 5: result = ((u (*)(u,u,u,u,u))call->fn)(a[0],a[1],a[2],a[3],a[4]); break;
    default: abort();
    }
    R_RAX = (uint32_t)result;
}

static uint32_t bind32(const char *dll, const char *name)
{
    if (!strcasecmp(dll, "kernel32.dll")) {
        for (size_t i = 0; i < COUNT; i++) {
            entry32 *call = &api[i];
            if (strcmp(call->name, name)) continue;
            if (!call->fn) {
                bx_import_t *im = shim_lookup(dll, name);
                if (!im || !im->fn) break;
                call->fn = im->fn;
                // Keep Box64's native wrapper and opaque data full-width in
                // the gate. Only its low address goes into the guest IAT.
                void *gate = bx_bridge_cb(invoke, call, call->name);
                if (!gate) return 0;
                memcpy(&gates[i], gate, sizeof *gates);
                if (call->words) {
                    gates[i].C3 = 0xc2;
                    gates[i].N = 4 * call->words;
                }
            }
            return (uint32_t)(uintptr_t)&gates[i];
        }
    }
    fprintf(stderr, "[i386] unsupported %.64s!%.96s\n", dll, name);
    return 0;
}

static void *low(uint32_t hint, size_t size)
{
    // No MAP_FIXED. Reject a high mapping even if the kernel accepted the hint.
    for (unsigned i = 0; i < 64; ++i) {
        uintptr_t addr = i ? i * 0x01000000u : hint;
        if (addr < 65536 || addr > 0x80000000u - size) continue;
        void *p = mmap((void *)addr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) continue;
        if ((uintptr_t)p >= 65536 && (uintptr_t)p <= 0x80000000u - size) return p;
        munmap(p, size);
    }
    return NULL;
}

// One launch per Android process, as for the x64 runner.
static int enter32(uint8_t *image, const pe32_info *p, size_t page)
{
    uint8_t *teb = low(0x60000000, page * 2);
    if (!teb || (COUNT + 1) * sizeof *gates > page) return 3;
    memcpy(&gates[COUNT], (void *)bx_exit_bridge(), sizeof *gates);
    if (mprotect(gates, page, PROT_READ)) return 3;
    // Interpreter reads guest instructions as data. Never grant native execute.
    bx_register_code(gates, page, PROT_READ | PROT_EXEC);
    bx_register_code(image, p->size, PROT_READ | PROT_WRITE | PROT_EXEC);
    shim_thread_attach(1);
    x64emu_t *emu = bx_current_emu();
    uint32_t *t = (uint32_t *)teb;
    uintptr_t top = (uintptr_t)stack + STACK_SIZE;
    t[0] = UINT32_MAX;
    t[1] = top;
    t[2] = (uintptr_t)stack;
    t[6] = (uintptr_t)teb;
    t[8] = getpid();
    t[9] = gettid();
    t[12] = (uintptr_t)(teb + page);
    ((uint32_t *)(teb + page))[2] = (uintptr_t)image;
    emu->segs[_FS] = 0;
    emu->segs_offs[_FS] = (uintptr_t)teb;
    R_CS = 0x23;
    R_RSP = top - 4;
    *(uint32_t *)R_RSP = (uintptr_t)&gates[COUNT];
    R_RIP = (uintptr_t)image + p->entry;
    emu->quit = 0;
    emu->df = d_none;
    fprintf(stderr, "[i386] entering PE32 interpreter\n");
    EmuRun(emu, 0, 0);
    return (int)R_EAX;
}

// -1 delegates an AMD64 image to the unmodified PE32+ loader.
int try_pe32(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 3;
    struct stat st;
    if (fstat(fd, &st) || st.st_size <= 0) { close(fd); return 3; }
    uint8_t *file = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (file == MAP_FAILED) return 3;
    pe32_info p;
    int kind = pe32_read(file, st.st_size, &p);
    if (kind != 1) {
        munmap(file, st.st_size);
        return kind == 0 ? -1 : 3;
    }
    size_t page = getpagesize();
    uint8_t *image = low(p.preferred, p.size);
    stack = low(0x50000000, STACK_SIZE);
    gates = low(0x40000000, page);
    int ok = image && stack && gates && pe32_map(file, st.st_size, image, p.size, bind32);
    munmap(file, st.st_size);
    if (!ok) { fprintf(stderr, "[i386] image rejected\n"); return 3; }
    int status = enter32(image, &p, page);
    return status == -1 ? 255 : status;
}
