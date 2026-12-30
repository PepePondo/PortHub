// Minimal PE32+ loader: map sections, apply base relocations, bind imports to shim
// bridges, register code with Box64.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "game_dll.h"
#include "relocate.h"

// Optional hook for imports that live in another guest PE module (DXVK's
// d3d11.dll imports dxgi.dll directly). Return an already callable x64 address.
void* kd_import_override(const char* dll, const char* name);
// Box64: register this PE as a named mapping so DynaCache can load/save its JIT blocks.
void RecordEnvMappings(uintptr_t addr, size_t length, int fd);
// Box64: read the list of ordered memory accesses that newer Microsoft compilers write into a program.
void ParseVolatileMetadata(char* filename, void* addr);
int VolatileRangesContains(uintptr_t addr);
#define U16(p) (*(uint16_t*)(p))
#define U32(p) (*(uint32_t*)(p))
#define U64(p) (*(uint64_t*)(p))

static int fits(size_t size, uint64_t offset, size_t bytes)
{
    return offset <= size && bytes <= size - offset;
}

static const char *image_string(uint8_t *base, size_t size, size_t offset)
{
    if (offset >= size || !memchr(base + offset, 0, size - offset)) return NULL;
    return (const char *)base + offset;
}

// Unlike import RVAs, these fields are absolute guest pointers after relocation.
static int valid_tls(uint8_t *base, size_t size, uint32_t rva)
{
    const uint8_t *dir = base + rva;
    uint64_t start = U64(dir), end = U64(dir + 8);
    uint64_t index = U64(dir + 16), callbacks = U64(dir + 24);
    if (end < start || (end > start && !fits(size, start - (uintptr_t)base, end - start)) ||
        !fits(size, index - (uintptr_t)base, 4)) return 0;
    if (!callbacks) return 1;
    for (uint64_t off = callbacks - (uintptr_t)base; fits(size, off, 8); off += 8) {
        uint64_t address = U64(base + off);
        if (!address) return 1;
        if (address - (uintptr_t)base >= size) return 0;
    }
    return 0;
}

// The caller owns fd. Game libraries must be DLLs, not renamed executables.
static int load_image(int fd, const char* path, pe_image_t* img, int require_dll)
{
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 64) return -1;
    size_t length = st.st_size;
    uint8_t* file = mmap(NULL, length, PROT_READ, MAP_PRIVATE, fd, 0);
    if (file == MAP_FAILED) return -1;
    uint32_t nt_off = U32(file + 0x3C);
    if (U16(file) != 0x5a4d || !fits(length, nt_off, 24)) goto invalid;
    uint8_t* nt = file + nt_off;
    if (U32(nt) != 0x4550 || U16(nt + 4) != 0x8664 ||
        (require_dll && !(U16(nt + 22) & 0x2000))) goto invalid;
    uint16_t nsec = U16(nt + 6), optsz = U16(nt + 20);
    uint8_t* opt = nt + 24;
    size_t headers = (size_t)nt_off + 24 + optsz + 40u * nsec;
    if (headers > length || optsz < 112 + 10 * 8 || U16(opt) != 0x20B ||
        U32(opt + 108) < 10) goto invalid;
    uint64_t pref = U64(opt + 24);
    uint32_t imgsize = U32(opt + 56), hdrsize = U32(opt + 60);
    uint8_t* dd = opt + 112;      // data directories
    uint32_t tls = U32(dd + 9 * 8);
    if (headers > hdrsize || hdrsize > length || hdrsize > imgsize ||
        U32(opt + 16) >= imgsize || (tls && !fits(imgsize, tls, 40)) ||
        !fits(imgsize, U32(dd + 24), U32(dd + 28))) goto invalid;

    uint8_t* base = mmap((void*)pref, imgsize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) { perror("mmap image"); goto invalid; }
    fprintf(stderr, "[pe] %s: %u KB at %p (preferred %p)\n", path, imgsize / 1024, base, (void*)pref);
    memcpy(base, file, hdrsize);
    uint8_t* sh = opt + optsz;
    for (int i = 0; i < nsec; i++, sh += 40)
    {
        uint32_t vsz = U32(sh + 8), va = U32(sh + 12), rawsz = U32(sh + 16), rawptr = U32(sh + 20);
        uint32_t n = rawsz < vsz ? rawsz : vsz;
        if (!fits(imgsize, va, vsz) || (n && !fits(length, rawptr, n))) goto failed;
        if (n) memcpy(base + va, file + rawptr, n);
    }

    int nrel = pe_relocate(base, imgsize, pref, U32(dd + 5 * 8), U32(dd + 5 * 8 + 4));
    if (nrel < 0) {
        fprintf(stderr, "[pe] missing or invalid base relocations for %s\n", path);
        goto failed;
    }
    if (nrel) fprintf(stderr, "[pe] %d relocations applied\n", nrel);
    U64(base + nt_off + 24 + 24) = (uint64_t)base;

    // imports
    size_t irva = U32(dd + 8), ibytes = U32(dd + 12);
    if (!fits(imgsize, irva, ibytes)) goto failed;
    int nimp = 0, nmissing = 0;
    for (size_t off = 0; irva; off += 20)
    {
        if (!fits(ibytes, off, 20)) goto failed;
        uint8_t *d = base + irva + off;
        if (!U32(d + 12)) break;
        const char* dll = image_string(base, imgsize, U32(d + 12));
        size_t ilt = U32(d) ? U32(d) : U32(d + 16), iat = U32(d + 16);
        if (!dll || !iat) goto failed;
        for (;; ilt += 8, iat += 8)
        {
            if (!fits(imgsize, ilt, 8) || !fits(imgsize, iat, 8)) goto failed;
            uint64_t t = U64(base + ilt);
            if (!t) break;
            char ordname[32]; const char* name;
            if (t >> 63) { snprintf(ordname, sizeof ordname, "#%u", (unsigned)(t & 0xFFFF)); name = ordname; }
            else name = image_string(base, imgsize, t + 2);
            if (!name) goto failed;
            void *guest = NULL;
            int declared = kd_library_import(dll, name, &guest);
            if (declared < 0) goto failed;
            uint64_t target = (uint64_t)(declared ? guest : kd_import_override(dll, name));
            if (!target) {
                bx_import_t* im = shim_lookup(dll, name);
                if (!im->fn) { nmissing++; if (getenv("M1_LIST_MISSING")) fprintf(stderr, "[pe] missing %s!%s\n", im->dll, im->name); }
                // MSVC-mangled variables ("@@3") are data imports: the IAT holds the variable's address
                target = (im->fn && strstr(name, "@@3")) ? (uint64_t)im->fn : (uint64_t)bx_import_bridge(im);
            }
            U64(base + iat) = target;
            nimp++;
        }
    }
    fprintf(stderr, "[pe] %d imports bound, %d without an implementation\n", nimp, nmissing);
    if (require_dll && tls && !valid_tls(base, imgsize, tls)) goto failed;

    // section protections, registered with Box64 so the dynarec tracks the code
    sh = opt + optsz;
    for (int i = 0; i < nsec; i++, sh += 40)
    {
        uint32_t vsz = U32(sh + 8), va = U32(sh + 12), ch = U32(sh + 36);
        size_t len = ((size_t)vsz + 4095) & ~(size_t)4095;
        int prot = PROT_READ | ((ch & 0x80000000) ? PROT_WRITE : 0) | ((ch & 0x20000000) ? PROT_EXEC : 0);
        mprotect(base + va, len, prot);
        bx_register_code(base + va, len, prot);
    }

    img->base = base; img->size = imgsize;
    img->entry_rva = U32(opt + 16);
    img->export_rva = U32(dd); img->export_size = U32(dd + 4);
    img->tls_rva = U32(dd + 9 * 8);
    img->pdata_rva = U32(dd + 3 * 8); img->pdata_size = U32(dd + 3 * 8 + 4);
    // Name this image for Box64 so DynaCache can restore its JIT blocks next start.
    RecordEnvMappings((uintptr_t)base, imgsize, fd);
    // Code on that list needs barriers only where the list says. All other code keeps STRONGMEM (see the README).
    const char* list = getenv("BOX64_DYNAREC_VOLATILE_METADATA");
    if (!list || strcmp(list, "0")) ParseVolatileMetadata((char*)path, base);
    if (VolatileRangesContains((uintptr_t)base + img->entry_rva)) fprintf(stderr, "[pe] %s lists its ordered memory accesses\n", path);
    munmap(file, length);
    return 0;
failed:
    munmap(base, imgsize);
invalid:
    fprintf(stderr, "[pe] failed to load x64 image %s\n", path);
    munmap(file, length);
    return -1;
}

int pe_load_dll(int fd, const char* path, pe_image_t* img)
{
    return load_image(fd, path, img, 1);
}

int pe_load(const char* path, pe_image_t* img)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) { perror(path); return -1; }
    int result = load_image(fd, path, img, 0);
    close(fd);
    return result;
}

void* pe_export(pe_image_t* img, const char* want)
{
    size_t size = img->size;
    if (!img->export_rva || img->export_size < 40 ||
        !fits(size, img->export_rva, img->export_size)) return NULL;
    uint8_t *b = img->base, *ed = b + img->export_rva;
    uint32_t first = U32(ed + 16), functions = U32(ed + 20);
    uint32_t nnames = U32(ed + 24), af = U32(ed + 28), an = U32(ed + 32), ao = U32(ed + 36);
    if (!af || !fits(size, af, (size_t)functions * 4)) return NULL;
    uint32_t index = functions;
    // GetProcAddress passes a low word. Static import thunks use "#N".
    if ((uintptr_t)want <= UINT16_MAX) {
        index = (uint32_t)(uintptr_t)want - first;
    } else if (*want == '#' && want[1] >= '0' && want[1] <= '9') {
        char *end;
        unsigned long ordinal = strtoul(want + 1, &end, 10);
        if (*end || ordinal > UINT16_MAX) return NULL;
        index = (uint32_t)ordinal - first;
    } else {
        if (!an || !ao || !fits(size, an, (size_t)nnames * 4) ||
            !fits(size, ao, (size_t)nnames * 2)) return NULL;
        for (size_t i = 0; i < nnames; ++i) {
            const char *name = image_string(b, size, U32(b + an + i * 4));
            if (!name) return NULL;
            if (!strcmp(name, want)) { index = U16(b + ao + i * 2); break; }
        }
    }
    if (index >= functions) return NULL;
    uint32_t rva = U32(b + af + (size_t)index * 4);
    // A forwarder is text in the export directory, never a code address.
    if (!rva || rva >= size || rva - img->export_rva < img->export_size) return NULL;
    return b + rva;
}
