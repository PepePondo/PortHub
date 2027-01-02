// Both native x86 fixtures link the message formatter in basic32.c.
// Supply the same fixed LocalAlloc ownership contract on Windows.
#include <string.h>
uint32_t guest32_heap(const char *name,const uint32_t *a)
{
    if (strcmp(name,"LocalAlloc")) return 0;
    return (uintptr_t)LocalAlloc(a[0],a[1]);
}
#include "../src/basic32.c"
