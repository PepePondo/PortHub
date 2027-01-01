#define DIRECTINPUT_VERSION 0x0800
#define COBJMACROS
#include "window.h"
#include <dinput.h>
void start(void)
{
    HWND w = open_window();
    IDirectInput8A *di;
    IDirectInputDevice8A *k;
    if (FAILED(DirectInput8Create(GetModuleHandleW(NULL),0x800,&IID_IDirectInput8A,(void **)&di,NULL))) ExitProcess(10);
    if (FAILED(IDirectInput8_CreateDevice(di,&GUID_SysKeyboard,&k,NULL))) ExitProcess(11);
    if (FAILED(IDirectInputDevice8_SetDataFormat(k,&c_dfDIKeyboard))) ExitProcess(12);
    if (FAILED(IDirectInputDevice8_SetCooperativeLevel(k,w,DISCL_FOREGROUND | DISCL_NONEXCLUSIVE))) ExitProcess(13);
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
