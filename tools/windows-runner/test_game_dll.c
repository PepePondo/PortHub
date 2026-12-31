// Linux host test. The fixtures contain PE metadata only. No guest code runs.
#include "src/game_dll.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static uint8_t *registered[2];
static int registrations, callbacks, calls, reject;
static uint32_t notification = 1;
static int unwind_images;

int seh_add_image(const pe_image_t *img)
{
    assert(img->base && img->size == 0x2000 && registrations == unwind_images);
    ++unwind_images;
    return 0;
}

void RecordEnvMappings(uintptr_t p, size_t n, int fd) { (void)p; (void)n; (void)fd; }
void ParseVolatileMetadata(char *path, void *image) { assert(path && *(uint16_t *)image == 0x5a4d); }
int VolatileRangesContains(uintptr_t p) { (void)p; return 0; }
void bx_register_code(void *p, size_t n, int prot) { (void)p; (void)n; (void)prot; }
void *kd_import_override(const char *dll, const char *name)
{ (void)dll; (void)name; return NULL; }
bx_import_t *shim_lookup(const char *dll, const char *name)
{ (void)dll; (void)name; abort(); }
void *bx_import_bridge(bx_import_t *im) { (void)im; abort(); }
int kd_reserved_library(const char *name) { return !strcasecmp(name, "kernel32.dll"); }

void shim_add_image(uint8_t *base, size_t size, uint32_t tls)
{
    assert(size == 0x2000 && registrations < 2 && tls == 0x1300);
    registered[registrations++] = base;
}
void shim_call_image_callbacks(uint8_t *base, uint32_t reason)
{
    assert(reason == notification && callbacks == calls && callbacks < registrations);
    assert(registered[reason == 3 ? 1 - callbacks : callbacks] == base);
    ++callbacks;
}
uint64_t bx_call(void *fn, int nargs, ...)
{
    assert(nargs == 3 && callbacks == calls + 1);
    va_list ap;
    va_start(ap, nargs);
    uint8_t *base = (uint8_t *)va_arg(ap, uint64_t);
    assert(va_arg(ap, uint64_t) == notification && va_arg(ap, uint64_t) == 0);
    va_end(ap);
    assert(registered[notification == 3 ? 1 - calls : calls] == base && fn == base + 0x1400);
    ++calls;
    return !reject;
}

static void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, sizeof v); }
static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, sizeof v); }
static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, sizeof v); }

static void fixture(const char *path, const char *dependency, const char *import, int dll)
{
    uint8_t file[0x1200] = {0};
    uint8_t *nt = file + 0x40, *opt = nt + 24, *dirs = opt + 112;
    uint8_t *section = opt + 240, *data = file + 0x200;
    put16(file, 0x5a4d); put32(file + 60, 0x40);
    put32(nt, 0x4550); put16(nt + 4, 0x8664); put16(nt + 6, 1);
    put16(nt + 20, 240); put16(nt + 22, dll ? 0x2002 : 2);
    put16(opt, 0x20b); put32(opt + 16, 0x1400);
    put32(opt + 56, 0x2000); put32(opt + 60, 0x200); put32(opt + 108, 16);
    put32(section + 8, 0x1000); put32(section + 12, 0x1000);
    put32(section + 16, 0x1000); put32(section + 20, 0x200);
    put32(section + 36, 0xc0000040);
    // Base 7, named entry, zero slot and forwarded export.
    put32(dirs, 0x1000); put32(dirs + 4, 0x100);
    put32(data + 16, 7); put32(data + 20, 3); put32(data + 24, 1);
    put32(data + 28, 0x1040); put32(data + 32, 0x1050); put32(data + 36, 0x1060);
    put32(data + 0x40, 0x1500); put32(data + 0x48, 0x1080); put32(data + 0x50, 0x1070);
    strcpy((char *)data + 0x70, "Create");
    strcpy((char *)data + 0x80, "Other.Create");
    if (dependency) {
        put32(dirs + 8, 0x1100); put32(dirs + 12, 40);
        put32(data + 0x100, 0x1160); put32(data + 0x10c, 0x1140); put32(data + 0x110, 0x1180);
        strcpy((char *)data + 0x140, dependency);
        put64(data + 0x160, 0x11a0); put64(data + 0x168, (1ULL << 63) | 7);
        strcpy((char *)data + 0x1a2, import);
    }
    put32(dirs + 40, 0x1200); put32(dirs + 44, 12);
    put32(data + 0x200, 0x1000); put32(data + 0x204, 12);
    put16(data + 0x208, 0xa310); // TLS index address
    put32(dirs + 72, 0x1300); put32(dirs + 76, 40);
    put64(data + 0x310, 0x1350);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(file, 1, sizeof file, f) == sizeof file && !fclose(f));
}

// Each launch gets its own registry, just like a game process.
static void expect_failure(const char *list, int during_attach)
{
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        int rc = kd_libraries_prepare(".", list);
        if (during_attach) {
            assert(!rc);
            assert(!kd_libraries_register());
            reject = 1;
            rc = kd_libraries_attach();
            assert(calls == 1);
        }
        _exit(rc == -1 ? 0 : 1);
    }
    int status;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

int main(void)
{
    char tmp[] = "/tmp/porthub-dll-XXXXXX";
    assert(mkdtemp(tmp) && !chdir(tmp) && !mkdir("Shared Files", 0700));
    const char *list = "Client.dll|Shared Files/Core.dll";
    fixture("Shared Files/Core.dll", NULL, NULL, 1);
    fixture("Client.dll", "CORE.dll", "Create", 1);
    fixture("kernel32.dll", NULL, NULL, 1);
    assert(!symlink("Shared Files/Core.dll", "Link.dll") && !symlink("Shared Files", "Link"));
    expect_failure("Link.dll", 0);
    expect_failure("Link/Core.dll", 0);
    expect_failure("Shared Files/../Shared Files/Core.dll", 0);
    expect_failure("kernel32.dll", 0);
    expect_failure("Shared Files/Core.dll|Shared Files/Core.dll", 0);
    expect_failure("Absent.dll", 0);
    expect_failure("Shared Files/Core.dll|", 0);
    expect_failure(list, 1);
    fixture("Bad.dll", "Core.dll", "Missing", 1);
    expect_failure("Bad.dll|Shared Files/Core.dll", 0);
    fixture("Bad.dll", "Bad.dll", "Create", 1);
    expect_failure("Bad.dll", 0);
    fixture("Bad.dll", NULL, NULL, 0);
    expect_failure("Bad.dll", 0);
    fixture("Bad.dll", NULL, NULL, 1);
    assert(!truncate("Bad.dll", 0x300));
    expect_failure("Bad.dll", 0);

    assert(!kd_libraries_prepare(".", "") && !kd_libraries_prepare(".", list));
    uint8_t *core = kd_library_handle("C:\\Game\\Shared Files\\CORE.dll");
    uint8_t *client = kd_library_handle("Client");
    assert(core && client && core != client && !kd_library_handle("Unknown.dll"));
    assert(!strcmp(kd_library_path(core), "C:\\Game\\Shared Files\\Core.dll"));
    assert(kd_library_containing((uintptr_t)core + 0x1450) == core);
    assert(kd_library_containing((uintptr_t)core - 1) != core);
    pe_image_t *img = kd_library_image(core);
    assert(pe_export(img, "Create") == core + 0x1500 && !pe_export(img, "create"));
    assert(pe_export(img, (const char *)7) == core + 0x1500);
    assert(!pe_export(img, "#6") && !pe_export(img, "#8") && !pe_export(img, "#9"));
    assert(!pe_export(img, "#65536") && !pe_export(img, "#10"));
    pe_image_t invalid = *img;
    invalid.export_rva = UINT32_MAX;
    assert(!pe_export(&invalid, "Create"));
    void *target = NULL;
    assert(!kd_library_import("Other.dll", "Create", &target) && !target);
    assert(*(uint64_t *)(client + 0x1180) == (uintptr_t)core + 0x1500);
    assert(*(uint64_t *)(client + 0x1188) == (uintptr_t)core + 0x1500);
    assert(*(uint64_t *)(core + 0x1310) == (uintptr_t)core + 0x1350);
    assert(!kd_libraries_register() && unwind_images == 2);
    assert(registrations == 2 && registered[0] == core && registered[1] == client);
    assert(!kd_libraries_attach() && calls == 2);
    kd_loader_enter();
    assert(!kd_disable_thread_calls(core) && !kd_disable_thread_calls(NULL));
    for (notification = 2; notification <= 3; ++notification) {
        calls = callbacks = 0;
        kd_libraries_thread(notification);
        assert(calls == 2);
    }
    // Simulate a library without static TLS requesting the opt-out.
    kd_library_image(client)->tls_rva = 0;
    assert(kd_disable_thread_calls(client));
    calls = callbacks = 0;
    notification = 2;
    kd_libraries_thread(2);
    assert(calls == 1);
    kd_loader_leave();
    assert(!unlink("Link") && !unlink("Link.dll") && !unlink("Client.dll") && !unlink("Bad.dll"));
    assert(!unlink("kernel32.dll") && !unlink("Shared Files/Core.dll") && !rmdir("Shared Files"));
    assert(!chdir("/") && !rmdir(tmp));
    puts("Game DLL startup tests passed");
    return 0;
}
