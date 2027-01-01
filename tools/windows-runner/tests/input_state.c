#define DIRECTINPUT_VERSION 0x0800
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <stdlib.h>

#define DI(type,fn,slot,n) _Static_assert(offsetof(type##Vtbl, fn) == slot * 4, #fn);
#include "../src/di32_methods.def"
extern uint32_t guest32_di(const char *, const uint32_t *);
static unsigned pos, pad;
void di_snapshot(uint8_t *keys, int *x, int *y, uint16_t *buttons)
{
    memset(keys,0,256);
    keys['W'] = keys[1] = pos != 0;
    *buttons = pad; *x = pos; *y = 3;
}
uint32_t guest32_gate(const char *s) { (void)s; return 1; }
void *guest32_low(uint32_t hint, size_t n) { (void)hint; return calloc(1,n); }
#define CALL(op,...) guest32_di(op,(uint32_t[]){__VA_ARGS__})
#define DEV(op,...) CALL("IDirectInputDevice8A." #op,__VA_ARGS__)
#define P(x) ((uintptr_t)(x))
static unsigned visited;
uint32_t guest32_enum_call(uint32_t fn, const void *info, unsigned bytes, uint32_t context)
{
    const DIDEVICEINSTANCEA *id=info;
    assert(fn==123 && bytes==sizeof *id && id->dwSize==bytes);
    assert(!CALL("IDirectInput8A.GetDeviceStatus",context,P(&id->guidInstance)));
    visited++;
    return 1;
}
int main(void)
{
    uint32_t root=0,k=0,m=0;
    assert(!CALL("DirectInput8Create",0,0x800,P(&IID_IDirectInput8A),P(&root),0));
    assert(!CALL("IDirectInput8A.CreateDevice",root,P(&GUID_SysKeyboard),P(&k),0));
    assert(!CALL("IDirectInput8A.CreateDevice",root,P(&GUID_SysMouse),P(&m),0));
    assert(!DEV(SetDataFormat,k,P(&c_dfDIKeyboard)));
    assert(!DEV(SetDataFormat,m,P(&c_dfDIMouse2)));
    assert(!CALL("IDirectInput8A.EnumDevices",root,DI8DEVCLASS_ALL,123,root,0));
    assert(visited==2);
    DIDEVCAPS caps={.dwSize=sizeof caps};
    assert(!DEV(GetCapabilities,m,P(&caps)) && caps.dwAxes==2);
    BYTE keys[256];
    assert(DEV(GetDeviceState,k,256,P(keys)) == (uint32_t)DIERR_NOTACQUIRED);
    assert(DEV(SetCooperativeLevel,k,1,DISCL_NONEXCLUSIVE|DISCL_BACKGROUND|DISCL_FOREGROUND) == (uint32_t)DIERR_INVALIDPARAM);
    assert(!DEV(SetCooperativeLevel,k,1,DISCL_NONEXCLUSIVE|DISCL_BACKGROUND));
    assert(!DEV(SetCooperativeLevel,m,1,DISCL_NONEXCLUSIVE|DISCL_FOREGROUND));
    assert(!DEV(Acquire,k) && !DEV(Acquire,m));
    pos = 12; pad = 0x1001;
    assert(!DEV(GetDeviceState,k,256,P(keys)));
    assert(keys[DIK_W] && keys[DIK_RETURN] && keys[DIK_UP] && !keys[DIK_ESCAPE]);
    DIMOUSESTATE2 mouse;
    assert(!DEV(GetDeviceState,m,sizeof mouse,P(&mouse)));
    assert(mouse.lX == 12 && !mouse.lY && mouse.rgbButtons[0]);
    assert(!DEV(GetDeviceState,m,sizeof mouse,P(&mouse)) && !mouse.lX);
    assert(!DEV(Unacquire,m) && !DEV(Release,m) && !DEV(Release,k));
    assert(!CALL("IDirectInput8A.Release",root));
    return 0;
}
