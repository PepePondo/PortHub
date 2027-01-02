#define DIRECTINPUT_VERSION 0x0800
#define COBJMACROS
#include "window.h"
#include <dinput.h>
static BOOL CALLBACK visit(LPCDIDEVICEINSTANCEA info, void *ctx)
{
    unsigned *seen = ctx;
    if (info->dwSize != sizeof *info) return DIENUM_STOP;
    if (GET_DIDEVICE_TYPE(info->dwDevType) == DI8DEVTYPE_KEYBOARD) *seen |= 1;
    if (GET_DIDEVICE_TYPE(info->dwDevType) == DI8DEVTYPE_MOUSE) *seen |= 2;
    return DIENUM_CONTINUE;
}

void start(void)
{
    HWND w = open_window();
    IDirectInput8A *di;
    IDirectInputDevice8A *k;
    if (FAILED(DirectInput8Create(GetModuleHandleW(NULL),0x800,&IID_IDirectInput8A,(void **)&di,NULL))) ExitProcess(10);
    unsigned seen = 0;
    if (FAILED(IDirectInput8_EnumDevices(di,DI8DEVCLASS_ALL,visit,&seen,DIEDFL_ATTACHEDONLY)) || seen != 3) ExitProcess(16);
    if (FAILED(IDirectInput8_CreateDevice(di,&GUID_SysKeyboard,&k,NULL))) ExitProcess(11);
    if (FAILED(IDirectInputDevice8_SetDataFormat(k,&c_dfDIKeyboard))) ExitProcess(12);
    if (FAILED(IDirectInputDevice8_SetCooperativeLevel(k,w,DISCL_FOREGROUND | DISCL_NONEXCLUSIVE))) ExitProcess(13);
    if (FAILED(IDirectInputDevice8_SetCooperativeLevel(k,w,DISCL_BACKGROUND | DISCL_NONEXCLUSIVE))) ExitProcess(17);
    if (FAILED(IDirectInputDevice8_Acquire(k))) ExitProcess(14);
    DWORD begin = GetTickCount();
    unsigned stage = 0;
    while (pump() && GetTickCount() - begin < 30000) {
        BYTE keys[256];
        if (FAILED(IDirectInputDevice8_GetDeviceState(k,sizeof keys,keys))) ExitProcess(15);
        if (!stage && keys[DIK_DOWN]) stage = 1;
        if (stage == 1 && keys[DIK_RETURN]) stage = 2;
        if (stage == 2 && keys[DIK_ESCAPE]) { stage = 3; break; }
    }
    IDirectInputDevice8_Unacquire(k);
    IDirectInputDevice8_Release(k);
    IDirectInput8_Release(di);
    ExitProcess(stage == 3 ? 0 : 20 + stage);
}
