#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <stddef.h>
#include <assert.h>
#include "../src/dx32_layout.h"

#define METHOD(type, name, slot, words) \
    _Static_assert(offsetof(type##Vtbl, name) == slot * sizeof(void *), #type "::" #name);
#include "../src/dx32_methods.def"
_Static_assert(sizeof(D3DPRESENT_PARAMETERS) == (sizeof(void *) == 4 ? 56 : 64), "D3D9 size");
_Static_assert(offsetof(D3DPRESENT_PARAMETERS, hDeviceWindow) == (sizeof(void *) == 4 ? 28 : 32), "window");
_Static_assert(offsetof(D3DPRESENT_PARAMETERS, Windowed) == (sizeof(void *) == 4 ? 32 : 40), "windowed");

_Static_assert(sizeof(D3DCAPS9) == 304, "caps");
_Static_assert(sizeof(D3DADAPTER_IDENTIFIER9) == (sizeof(void*)==4 ? 1100 : 1104), "id");
_Static_assert(offsetof(D3DADAPTER_IDENTIFIER9, WHQLLevel) == 1096, "whql");
_Static_assert(sizeof(D3DDEVICE_CREATION_PARAMETERS) == (sizeof(void*)==4 ? 16 : 24), "params");
_Static_assert(offsetof(D3DDEVICE_CREATION_PARAMETERS, BehaviorFlags) == (sizeof(void*)==4 ? 12 : 16), "flags");
int main(void)
{
    uint32_t src[14], result[14], wide[16];
    for (int i = 0; i < 14; ++i) src[i] = 0x80000000u + i;
    present9_widen(wide, src);
    assert(!wide[7] && !wide[9] && wide[8] == src[7] && wide[15] == src[13]);
    present9_narrow(result, wide);
    assert(!memcmp(src, result, sizeof src));
    return 0;
}
