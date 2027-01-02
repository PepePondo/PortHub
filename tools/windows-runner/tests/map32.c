// 32-bit Windows only. Run only on the self-built fixtures in this directory.
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/pe32.h"

static uint32_t resolve(const char *dll, const char *name)
{
    if (_stricmp(dll, "kernel32.dll")) return 0;
    return (uintptr_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), name);
}

static uint32_t reject(const char *dll, const char *name) { return 0; }

int main(int argc, char **argv)
{
    assert(argc == 2 && sizeof(void *) == 4);
    FILE *f = fopen(argv[1], "rb");
    assert(f);
    static uint8_t file[65536];
    size_t length = fread(file, 1, sizeof file, f);
    assert(feof(f));
    fclose(f);
    pe32_info p;
    assert(pe32_read(file, length, &p) == 1);
    for (size_t n = 0; n < p.table + 40 * p.count; n++)
        assert(pe32_read(file, n, &p) == -1);
    uint8_t *base = VirtualAlloc(NULL, p.size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(base && (uintptr_t)base != p.preferred);
    assert(!pe32_map(file, length, base, p.size - 1, resolve));
    assert(!pe32_map(file, p.headers, base, p.size, resolve));
    assert(!pe32_map(file, length, base, p.size, reject));
    memset(base, 0, p.size);
    uint8_t save[4];
    memcpy(save, file + p.table + 20, 4);
    memset(file + p.table + 20, 0xff, 4);
    assert(!pe32_map(file, length, base, p.size, resolve));
    memcpy(file + p.table + 20, save, 4);
    memset(base, 0, p.size);
    assert(pe32_map(file, length, base, p.size, resolve));
    DWORD old;
    // The three fixtures have a single code page and separate writable data.
    assert(VirtualProtect(base + (p.entry & ~4095u), 4096, PAGE_EXECUTE_READ, &old));
    assert(FlushInstructionCache(GetCurrentProcess(), base, p.size));
    ((void (*)(void))(base + p.entry))();
    return 99; // all fixtures call ExitProcess
}
