// PE32 only. The caller owns the input bytes and zero-filled destination.
#include "pe32.h"
#include <string.h>

static uint16_t word(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint32_t dword(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void put(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static int fits(size_t size, size_t offset, size_t n)
{
    return offset <= size && n <= size - offset;
}

int pe32_read(const uint8_t *file, size_t length, pe32_info *out)
{
    if (length < 64 || word(file) != 0x5a4d) return -1;
    uint32_t nt = dword(file + 60);
    if (!fits(length, nt, 26) || dword(file + nt) != 0x4550) return -1;
    const uint8_t *coff = file + nt + 4, *opt = coff + 20;
    if (word(coff) == 0x8664 && word(opt) == 0x20b) return 0;
    if (word(coff) != 0x14c || word(opt) != 0x10b || word(coff + 16) < 224 ||
        !fits(length, nt, 24 + word(coff + 16)) || dword(opt + 92) != 16) return -1;
    uint32_t size = dword(opt + 56), headers = dword(opt + 60), entry = dword(opt + 16);
    unsigned count = word(coff + 2);
    size_t table = (size_t)nt + 24 + word(coff + 16);
    if (!count || count > 96 || headers > length || !fits(headers, table, count * 40) ||
        size > (512u << 20) || headers >= size || entry < headers || entry >= size ||
        dword(opt + 168) || dword(opt + 200) || dword(opt + 208)) return -1; // TLS, delay, CLR
    *out = (pe32_info){dword(opt + 28), size, entry, headers, table, count,
        dword(opt + 104), dword(opt + 108), dword(opt + 136), dword(opt + 140)};
    return 1;
}

static int relocate(uint8_t *base, const pe32_info *p, uint32_t delta)
{
    if (!delta) return 1;
    if (!p->reloc || !p->reloc_size || !fits(p->size, p->reloc, p->reloc_size)) return 0;
    uint32_t at = p->reloc, end = at + p->reloc_size;
    while (at < end) {
        if (end - at < 8) return 0;
        uint32_t page = dword(base + at), n = dword(base + at + 4);
        if (n < 8 || n > end - at || (n & 1) || page >= p->size) return 0;
        for (uint32_t i = 8; i < n; i += 2) {
            unsigned item = word(base + at + i);
            if (!(item >> 12)) continue;
            uint32_t rva = page + (item & 4095);
            if ((item >> 12) != 3 || !fits(p->size, rva, 4)) return 0;
            put(base + rva, dword(base + rva) + delta);
        }
        at += n;
    }
    return 1;
}

static const char *text_at(uint8_t *base, uint32_t size, uint32_t rva)
{
    if (!rva || rva >= size || !base[rva] || !memchr(base + rva, 0, size - rva)) return NULL;
    return (const char *)(base + rva);
}

static int imports(uint8_t *base, const pe32_info *p, pe32_resolver resolve)
{
    if (!p->imports && !p->import_size) return 1;
    if (!p->imports || !fits(p->size, p->imports, p->import_size)) return 0;
    uint32_t end = p->imports + p->import_size;
    unsigned budget = 65536;
    for (uint32_t at = p->imports; fits(end, at, 20); at += 20) {
        uint32_t names = dword(base + at), dll = dword(base + at + 12), slot = dword(base + at + 16);
        if (!dll && !names && !slot) return 1;
        const char *lib = text_at(base, p->size, dll);
        if (!lib || !slot) return 0;
        if (!names) names = slot;
        for (;; names += 4, slot += 4) {
            if (!budget-- || !fits(p->size, names, 4) || !fits(p->size, slot, 4)) return 0;
            uint32_t item = dword(base + names);
            if (!item) break;
            if (item >= p->size) return 0; // includes ordinals
            const char *name = text_at(base, p->size, item + 2);
            if (!name) return 0;
            uint32_t target = resolve(lib, name);
            if (!target) return 0;
            put(base + slot, target);
        }
    }
    return 0;
}

int pe32_map(const uint8_t *file, size_t length, uint8_t *base, size_t capacity, pe32_resolver resolve)
{
    pe32_info p;
    if (pe32_read(file, length, &p) != 1 || !base || capacity < p.size ||
        (uintptr_t)base > UINT32_MAX - p.size || !resolve) return 0;
    memcpy(base, file, p.headers);
    uint32_t last = p.headers;
    int executable = 0;
    for (unsigned i = 0; i < p.count; i++) {
        const uint8_t *s = file + p.table + i * 40;
        uint32_t span = dword(s + 8), va = dword(s + 12), raw = dword(s + 16), offset = dword(s + 20);
        if (span < raw) span = raw;
        if (va < last || !fits(p.size, va, span) || !fits(length, offset, raw)) return 0;
        memcpy(base + va, file + offset, raw);
        last = va + span;
        if (va <= p.entry && p.entry < last && (dword(s + 36) & 0x20000000)) executable = 1;
    }
    return executable && relocate(base, &p, (uint32_t)(uintptr_t)base - p.preferred)
        && imports(base, &p, resolve);
}
