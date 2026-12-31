// renderTargets=rgb10a2: Unity's ARGB64 render targets (GL_RGBA16) become GL_RGB10_A2.
// Adreno blends into 16-bit normalised targets at a fraction of its usual speed, so games that light a scene in many
// additive passes crawl. Both formats clamp to 0..1, unlike half floats, so the shaders need no changes. The price is
// 10 bits a colour and 2 bits of alpha: only for games checked to look the same.
// libunity finds its GL functions with dlsym or eglGetProcAddress; both are redirected in its import table.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <link.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/mman.h>
#include <android/log.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "porthub-il2cpp", __VA_ARGS__)
enum { RGBA = 0x1908, RGBA16 = 0x805B, RGB10_A2 = 0x8059, UINT_2_10_10_10_REV = 0x8368 };
typedef unsigned U; typedef int I;

const char* loader_cfg(const char* key);
static void* (*real_gpa)(const char*);
static void (*r_glTexStorage2D)(U, I, U, I, I);
static void (*r_glTexImage2D)(U, I, I, I, I, I, U, U, const void*);
static void (*r_glRenderbufferStorage)(U, U, I, I);
static void (*r_glRenderbufferStorageMultisample)(U, I, U, I, I);

static U target(U format, I w, I h)
{
    if (format != RGBA16) return format;
    static int n; if (n < 4) { n++; LOG("render target %dx%d: RGBA16 -> RGB10_A2", w, h); }
    return RGB10_A2;
}
static void w_glTexStorage2D(U t, I levels, U f, I w, I h) { r_glTexStorage2D(t, levels, target(f, w, h), w, h); }
static void w_glTexImage2D(U t, I level, I f, I w, I h, I border, U fmt, U type, const void* px)
{
    // a texture that arrives with its pixels keeps its format
    if (f == RGBA16 && !px) { f = (I)target(f, w, h); fmt = RGBA; type = UINT_2_10_10_10_REV; }
    r_glTexImage2D(t, level, f, w, h, border, fmt, type, px);
}
static void w_glRenderbufferStorage(U t, U f, I w, I h) { r_glRenderbufferStorage(t, target(f, w, h), w, h); }
static void w_glRenderbufferStorageMultisample(U t, I s, U f, I w, I h) { r_glRenderbufferStorageMultisample(t, s, target(f, w, h), w, h); }

static void* wrap(const char* name, void* fn)
{
    if (!fn || !name || strncmp(name, "gl", 2)) return fn;
#define W(f) if (!strcmp(name, #f)) { r_##f = fn; return (void*)w_##f; }
    W(glTexStorage2D) W(glTexImage2D) W(glRenderbufferStorage) W(glRenderbufferStorageMultisample)
#undef W
    return fn;
}
static void* w_dlsym(void* h, const char* name) { return wrap(name, dlsym(h, name)); }
static void* w_gpa(const char* name) { return wrap(name, real_gpa(name)); }

static int redirect(struct dl_phdr_info* i, size_t size, void* data)
{
    (void)size;
    const char* so = i->dlpi_name ? strrchr(i->dlpi_name, '/') : NULL;
    if (strcmp(so ? so + 1 : i->dlpi_name ? i->dlpi_name : "", "libunity.so")) return 0;
    const ElfW(Dyn)* d = NULL;
    for (int k = 0; k < i->dlpi_phnum; k++) if (i->dlpi_phdr[k].p_type == PT_DYNAMIC) d = (void*)(i->dlpi_addr + i->dlpi_phdr[k].p_vaddr);
    const ElfW(Sym)* sym = NULL; const char* str = NULL; const ElfW(Rela)* rel[2] = {0}; size_t n[2] = {0};
    for (; d && d->d_tag != DT_NULL; d++) switch (d->d_tag)
    {
        case DT_SYMTAB: sym = (void*)(i->dlpi_addr + d->d_un.d_ptr); break;
        case DT_STRTAB: str = (void*)(i->dlpi_addr + d->d_un.d_ptr); break;
        case DT_JMPREL: rel[0] = (void*)(i->dlpi_addr + d->d_un.d_ptr); break;
        case DT_PLTRELSZ: n[0] = d->d_un.d_val / sizeof(ElfW(Rela)); break;
        case DT_RELA: rel[1] = (void*)(i->dlpi_addr + d->d_un.d_ptr); break;
        case DT_RELASZ: n[1] = d->d_un.d_val / sizeof(ElfW(Rela)); break;
    }
    uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
    for (int k = 0; sym && str && k < 2; k++) for (size_t j = 0; rel[k] && j < n[k]; j++)
    {
        U type = ELF64_R_TYPE(rel[k][j].r_info);
        if (type != R_AARCH64_JUMP_SLOT && type != R_AARCH64_GLOB_DAT) continue;
        const char* name = str + sym[ELF64_R_SYM(rel[k][j].r_info)].st_name;
        void* to = !strcmp(name, "dlsym") ? (void*)w_dlsym : !strcmp(name, "eglGetProcAddress") ? (void*)w_gpa : NULL;
        if (!to) continue;
        void** slot = (void**)(i->dlpi_addr + rel[k][j].r_offset);
        if (mprotect((void*)((uintptr_t)slot & ~(page - 1)), page, PROT_READ | PROT_WRITE)) continue;
        if (to == (void*)w_gpa) real_gpa = (void* (*)(const char*))*slot;
        *slot = to; ++*(int*)data;
    }
    return 1;
}

void glformat_install(void)
{
    const char* v = loader_cfg("renderTargets");
    if (!v || strcmp(v, "rgb10a2")) return;
    int n = 0; dl_iterate_phdr(redirect, &n);
    LOG("renderTargets=%s: %d imports redirected", v, n);
}
