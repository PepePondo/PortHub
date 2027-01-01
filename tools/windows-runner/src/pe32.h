#pragma once
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t preferred, size, entry, headers;
    size_t table;
    unsigned count;
    uint32_t imports, import_size, reloc, reloc_size;
    uint32_t exports, export_size, tls, tls_size;
    int dll;
    uint32_t resources,resource_size,subsystem_version;
} pe32_info;
typedef uint32_t (*pe32_resolver)(const char *dll, const char *name);
// 1 for a supported i386 header, 0 for AMD64 PE32+, -1 on failure.
int pe32_read(const uint8_t *file, size_t length, pe32_info *out);
// Supply a fresh zero-filled mapping. Returns 1 only for a complete image.
int pe32_map(const uint8_t *file, size_t length, uint8_t *base, size_t capacity, pe32_resolver resolve);

// An ordinal is represented as "#123". Forwarders point into the image.
uint32_t pe32_export(uint8_t *base, const pe32_info *p, const char *name, const char **forward);
typedef struct {
    const void *data;
    uint32_t size, zeros, *index;
    uintptr_t callbacks[64];
    unsigned count;
} pe32_tls;
int pe32_get_tls(uint8_t *base, const pe32_info *p, pe32_tls *tls);
