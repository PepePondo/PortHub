#pragma once
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t preferred, size, entry, headers;
    size_t table;
    unsigned count;
    uint32_t imports, import_size, reloc, reloc_size;
} pe32_info;
typedef uint32_t (*pe32_resolver)(const char *dll, const char *name);
// 1 for a supported i386 header, 0 for AMD64 PE32+, -1 on failure.
int pe32_read(const uint8_t *file, size_t length, pe32_info *out);
// Supply a fresh zero-filled mapping. Returns 1 only for a complete image.
int pe32_map(const uint8_t *file, size_t length, uint8_t *base, size_t capacity, pe32_resolver resolve);
