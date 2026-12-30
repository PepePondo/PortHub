#pragma once
#include "shim.h"

#define WIN_LOW 0x10000ull
#define WIN_HIGH 0x7ffffeffffull
u64 win_alloc(u64 addr, u64 size, u32 type, int prot);
u64 win_free(u64 addr, u64 size, u32 type);
void win_query_reservation(u64 addr, u64 *base, u64 *end);
u64 win_memory_status(u32 *out);
