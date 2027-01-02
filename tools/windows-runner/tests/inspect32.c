// Offline inspection only. Never jump to the image or load a DLL.
#include "../src/pe32.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// Use exactly the runner's declarations without linking Android code.
// Never call any adapter, load a library or dereference an IAT address.
#define user32_guest unused_adapter
#define guest32_exception unused_adapter
#define guest32_services unused_adapter
#define guest32_sync unused_adapter
#define guest32_gdi unused_adapter
#define guest32_memory unused_adapter
#define guest32_basic unused_adapter
#define guest32_registry unused_adapter
#define guest32_common unused_adapter
#define guest32_files unused_adapter
#define guest32_profile unused_adapter
#define guest32_paths unused_adapter
#define guest32_handles unused_adapter
#define guest32_runtime unused_adapter
#define guest32_calendar unused_adapter
#define guest32_crt unused_adapter
#define guest32_math unused_adapter
#define guest32_vararg unused_adapter
#define guest32_jump unused_adapter
#define guest32_temp unused_adapter
#define guest32_frames unused_adapter
#define guest32_heap unused_adapter
#define guest32_startup unused_adapter
#define guest32_environment unused_adapter
#define guest32_module unused_adapter
#define guest32_di unused_adapter
#define guest32_winsock unused_adapter
#define guest32_ds_enum unused_adapter
#define guest32_ds unused_adapter
#define guest32_dx unused_adapter
#define guest32_wave unused_adapter
#include "../src/api32.inc"
uint32_t unused_adapter(const char *name,const uint32_t *args) { abort(); }

static unsigned imports, known;
static int list;

static uint32_t count_import(const char *dll, const char *name)
{
    if (list) {
        unsigned i;
        for (i=0;i<COUNT;i++) {
            if (api[i].dll && !_stricmp(api[i].dll,dll) && !strcmp(api[i].name,name)) {
                if (!strcmp(name,"WinHelpA") && !_stricmp(dll,"user32.dll"))
                    puts("declared, returns ERROR_NOT_SUPPORTED: USER32.dll!WinHelpA");
                if (!_stricmp(dll,"winspool.drv"))
                    printf("declared, no printers available: WINSPOOL.DRV!%s\n",name);
                if (!_stricmp(dll,"kernel32.dll") && (strstr(name,"Console") ||
                    !strncmp(name,"CreateProcess",13) || !strcmp(name,"Beep") ||
                    !strcmp(name,"SetLocalTime") || !strcmp(name,"OutputDebugStringA")))
                    printf("declared, unavailable in GUI runner: %s!%s\n",dll,name);
                if (!_stricmp(dll,"msvcrt.dll") && !strcmp(name,"__CxxFrameHandler"))
                    puts("declared, unwind only (no typed catches): msvcrt.dll!__CxxFrameHandler");
                known++;
                break;
            }
        }
        if (i==COUNT) printf("not declared: %.80s!%.128s\n",dll,name);
    }
    // An index in the disposable IAT, not a callable address.
    return ++imports;
}

int main(int argc, char **argv)
{
    if (argc==3 && !strcmp(argv[1],"--imports")) { list=1; argv++; argc--; }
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
    if (list && valid) printf("%u/%u static imports declared, %u need library or runtime resolution\n",
                             known,imports,imports-known);
    VirtualFree(data, 0, MEM_RELEASE);
    free(file);
    return valid ? 0 : 5;
}
