#pragma once
#include "shim.h"

#define WIN_LOW 0x10000ull
#define WIN_HIGH 0x7ffffeffffull
u64 win_alloc(u64 addr, u64 size, u32 type, int prot);
u64 win_free(u64 addr, u64 size, u32 type);
void win_query_reservation(u64 addr, u64 *base, u64 *end);
u64 win_memory_status(u32 *out);
int win_memory_pressure(size_t extra);
u64 win_process_memory(u64 process, void *out, u32 size);
