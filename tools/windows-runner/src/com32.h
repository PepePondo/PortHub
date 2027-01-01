#pragma once
#include <stdint.h>
#include <string.h>
#include <pthread.h>

typedef uint32_t word32;
#define PTR(x) ((void *)(uintptr_t)(x))
#define OUT(x) (*(word32 *)PTR(x))
#define BAD_ARG 0x80070057u
#define NO_INTERFACE 0x80004002u
#define UNSUPPORTED 0x80004001u
#define NO_MEMORY 0x8007000eu

extern uint32_t guest32_gate(const char *);
extern void *guest32_low(uint32_t, size_t);
extern void guest32_unmap(void *, size_t);

static inline int iid_unknown(const void *id)
{
    static const uint32_t unknown[] = {0,0,0xc0,0x46000000};
    return id && !memcmp(id, unknown, 16);
}

static inline void fill_slots(uint32_t *table, size_t slots, const char *fallback)
{
    uint32_t missing = guest32_gate(fallback);
    for (size_t i = 0; i < slots; ++i) table[i] = missing;
}
