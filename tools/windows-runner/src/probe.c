// Starts Box64 inside the game's Android process, loads the game's Windows x64 program and enters it.
// First written by santigt11 for Keep Driving (PepePondo/PortHub PR 30).
#define _GNU_SOURCE
#include "shim.h"
#include "startup.h"
#include "game_dll.h"
#include "wsi.h"
#include <unistd.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <sched.h>
#include <sys/stat.h>

extern bx_import_t hades_crt[], hades_math[], hades_platform[], hades_jump[];
extern bx_import_t hades_extra[], hades_kernel[], hades_display[], hades_stdio[];
extern bx_import_t kd_imports[], more_shims[];
extern bx_import_t kd_crt_table[], win_mf_imports[], win_dxgi_imports[], win_xaudio_imports[];
extern bx_import_t *kd_xinput_import(const char *dll, const char *name);

// embed.c (shared with PortHub's IL2CPP loader) asks for IL2CPP loader options; there are none here.
const char* loader_cfg(const char* key)
{
    (void)key;
    return NULL;
}

void shim_note_image(uint8_t *, size_t);
void kd_set_image(uint8_t *, size_t);
int kd_probe(int argc, char **argv);

void win_init_leaf_imports(void);

static bx_import_t *const tables[] = {
    more_shims, kd_imports, kd_crt_table, win_mf_imports, win_dxgi_imports, win_xaudio_imports,
    hades_stdio, hades_display, hades_extra, hades_kernel, hades_jump,
    hades_crt, hades_math, hades_platform, shim_seh_table, shim_core_table,
    shim_misc_table, shim_extra_table
};

int kd_reserved_library(const char *name)
{
    if (!strncasecmp(name, "api-ms-", 7) || !strncasecmp(name, "ext-ms-", 7) ||
        !strncasecmp(name, "steam_api", 9) || !strncasecmp(name, "vcruntime", 9) ||
        !strcasecmp(name, "vulkan-1.dll") || !strcasecmp(name, "dxgi.dll") ||
        !strcasecmp(name, "d3d11.dll") || strcasestr(name, "xinput") || strcasestr(name, "dinput"))
        return 1;
    for (size_t i = 0; i < sizeof tables / sizeof tables[0]; ++i)
        for (bx_import_t *p = tables[i]; p->name; ++p)
            if (!strcasecmp(name, p->dll)) return 1;
    return 0;
}

bx_import_t *__wrap_shim_lookup(const char *dll, const char *name)
{
    bx_import_t *pad = kd_xinput_import(dll, name);
    if (pad) return pad;
    for (size_t i = 0; i < sizeof tables / sizeof tables[0]; ++i)
        for (bx_import_t *p = tables[i]; p->name; ++p)
            if (!strcasecmp(dll, p->dll) && !strcmp(name, p->name)) return p;
    // UCRT aliases the same entry points from several api-ms-win-crt DLLs and
    // VCRUNTIME140 (setjmp/longjmp/memcpy...). Match by name as a fallback.
    if (strcasestr(dll, "api-ms-win-crt") || strcasestr(dll, "vcruntime") || !strcasecmp(dll, "msvcrt.dll") || !strcmp(name, "__C_specific_handler")) {
        for (size_t i = 0; i < sizeof tables / sizeof tables[0]; ++i)
            for (bx_import_t *p = tables[i]; p->name; ++p)
                if (!strcmp(name, p->name)) return p;
    }
    bx_import_t *im = calloc(1, sizeof *im);
    if (!im) abort();
    im->dll = strdup(dll);
    im->name = strdup(name);
    return im;
}

// The player's folder (KD_HOME, "C:\\Users\\Player"). Games and DXVK expect the folders above their own to be there.
static void prepare_home(const char *home)
{
    static const char *parts[] = {"", "/AppData", "/AppData/Local", "/AppData/Roaming", "/AppData/LocalLow", "/Documents", "/Saved Games"};
    char path[PATH_MAX];
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; ++i) {
        snprintf(path, sizeof path, "%s%s", home, parts[i]);
        if (mkdir(path, 0755) && errno != EEXIST)
            fprintf(stderr, "[kd] cannot create %s: %s\n", path, strerror(errno));
    }
}

// The game's program: KD_EXE, or the largest .exe in the game's folder.
#include <dirent.h>
#include <sys/stat.h>
#include "bc_layer.h"
static char exe[256], game_dir[PATH_MAX];
const char *kd_game_dir(void) { return game_dir; }
static int find_exe(void)
{
    const char *given = getenv("KD_EXE");
    if (given && *given) {
        if (strlen(given) >= sizeof exe) return -1;
        strcpy(exe, given);
        return 0;
    }
    DIR *d = opendir(".");
    off_t best = 0;
    for (struct dirent *e; d && (e = readdir(d));) {
        size_t n = strlen(e->d_name);
        struct stat st;
        if (n < 5 || n >= sizeof exe || strcasecmp(e->d_name + n - 4, ".exe") || stat(e->d_name, &st) || st.st_size <= best) continue;
        best = st.st_size;
        strcpy(exe, e->d_name);
    }
    if (d) closedir(d);
    return !best;
}

int kd_probe(int argc, char **argv)
{
    (void)argc; (void)argv;
    char stub[PATH_MAX], root[PATH_MAX];
    const char *env_stub = getenv("KD_STUB");
    if ((!env_stub || !realpath(env_stub, stub)) && !realpath("stub-x64", stub)) {
        fprintf(stderr, "[kd] no stub-x64\n");
        return 1;
    }
    if (!getcwd(root, sizeof root)) return 1;
    setenv("BOX64_NOBANNER", "1", 1);
    setenv("BOX64_SHOWSEGV", "1", 1);
    // Fast NaN and rounding, and rest on PAUSE. Translated code is kept in BOX64_DYNACACHE_FOLDER (activity.c).
    setenv("BOX64_DYNAREC_FASTNAN", "1", 0);
    setenv("BOX64_DYNAREC_FASTROUND", "1", 0);
    setenv("BOX64_DYNAREC_PAUSE", "1", 0);
    setenv("BOX64_DYNACACHE", "1", 0);
    // x86 threads see each other's writes in order, ARM threads may not. Level 1 adds the barriers most
    // programs need for writes. Reads can still swap (see Memory order in the README).
    setenv("BOX64_DYNAREC_STRONGMEM", "1", 0);
    setenv("M1_LIST_MISSING", "1", 1);
    const char *home = getenv("KD_HOME");
    if (!home || !*home) { fprintf(stderr, "[kd] no KD_HOME\n"); return 1; }
    shim_set_folder("C:/Game", root);
    shim_set_folder("C:/Users/Player", home);
    shim_set_root(home);   // anything else on C:
    prepare_home(home);
    snprintf(game_dir, sizeof game_dir, "%s", root);
    if (find_exe()) { fprintf(stderr, "[kd] no game program (.exe) in %s\n", root); return 1; }
    // Unreal games leave an 8 GB phone almost no memory. Where the driver can't read PC textures, keep them small.
    size_t name = strlen(exe);
    static const char unreal[] = "-Shipping.exe";
    if (name >= sizeof unreal && !strcasecmp(exe + name - (sizeof unreal - 1), unreal)) bc_always_etc2();
    if (kd_startup(exe, getenv("KD_ARGS"))) {
        fprintf(stderr, "[kd] invalid Windows executable or command line\n");
        return 1;
    }

    extern char **environ;
    size_t count = 0;
    while (environ[count]) ++count;
    char **saved = calloc(count + 1, sizeof *saved);
    if (!saved) return 2;
    for (size_t i = 0; i < count; ++i)
        if (!(saved[i] = strdup(environ[i]))) return 2;
    int status = bx_init(stub);
    environ = saved;
    if (status) {
        fprintf(stderr, "[kd] bx_init failed: %d\n", status);
        return 2;
    }

    win_init_leaf_imports();
    pe_image_t img = {0};
    if (kd_libraries_prepare(root, getenv("KD_LIBRARIES"))) {
        fprintf(stderr, "[kd] cannot load game libraries\n");
        return 3;
    }
    if (pe_load(exe, &img) || !img.entry_rva) {
        fprintf(stderr, "[kd] cannot load %s\n", exe);
        return 3;
    }
    kd_set_image(img.base, img.size);
    shim_set_image(img.base, img.size, img.tls_rva);
    shim_note_image(img.base, img.size);
    seh_set_image(&img);
    if (kd_libraries_register()) return 3;
    shim_thread_attach(1);
    if (!cur_teb()) return 3;
#ifdef WINDOWS_PROFILE_JIT
    extern void jit_profile_start(void);
    jit_profile_start();
#endif
    kd_loader_enter();
    int failed = kd_libraries_attach();
    if (!failed) shim_call_image_callbacks(img.base, 1);
    kd_loader_leave();
    if (failed) return 3;

    fprintf(stderr, "[kd] entering %s at %p\n", exe, img.base + img.entry_rva);
    if (getenv("KD_GAMEPAD_PRESENT")) {
        extern void kd_pad_mark_connected(void);
        kd_pad_mark_connected();
        fprintf(stderr, "[kd] gamepad present at startup\n");
    }
    extern void dev_blocks(void);
    dev_blocks();
    u32 code = bx_call(img.base + img.entry_rva, 0);
    fprintf(stderr, "[kd] %s returned %u\n", exe, code);
    return (int)code;
}
