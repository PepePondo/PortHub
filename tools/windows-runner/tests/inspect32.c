// Offline inspection only. Never jump to the image or load a DLL.
#include "../src/pe32.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static unsigned imports;
static uint32_t count_import(const char *dll, const char *name)
{
    (void)dll;
    (void)name;
    // An index in the disposable IAT, not a callable address.
    return ++imports;
}

int main(int argc, char **argv)
{
    if (argc != 2 || sizeof(void *) != 8) return 1;
    FILE *f = fopen(argv[1], "rb");
    if (!f || fseek(f, 0, SEEK_END)) return 2;
    long n = ftell(f);
    if (n <= 0 || n > 512 * 1024 * 1024) return 2;
    rewind(f);
    uint8_t *file = malloc(n);
    if (!file || fread(file, 1, n, f) != (size_t)n) return 2;
    fclose(f);
    pe32_info p;
    if (pe32_read(file, n, &p) != 1) return 3;
    if (p.preferred < 65536 || p.preferred > 0x80000000u - p.size) return 4;
    uint8_t *data = VirtualAlloc((void *)(uintptr_t)p.preferred, p.size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!data || (uintptr_t)data != p.preferred) return 4;
    int valid = pe32_map(file, n, data, p.size, count_import);
    printf("PE32 mapping %s, %u imports inspected, relocations %s\n",
           valid ? "passed" : "failed", imports, p.reloc_size ? "present" : "absent");
    VirtualFree(data, 0, MEM_RELEASE);
    free(file);
    return valid ? 0 : 5;
}
