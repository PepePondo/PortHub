#pragma once
#include "shim.h"

WCHAR16 *win_wcsncpy(WCHAR16 *out, const WCHAR16 *src, size_t count);
int win_vswprintf(u64 flags, WCHAR16 *out, size_t cap, const WCHAR16 *fmt,
                  void *locale, const u64 *args);
