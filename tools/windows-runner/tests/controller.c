// Press and release A, then move the left stick. No window or audio imports.
#include <windows.h>
#include <xinput.h>

void start(void)
{
    DWORD begin = GetTickCount(), stage = 0;
    for (;;) {
        XINPUT_STATE s;
        if (GetTickCount() - begin >= 30000) ExitProcess(10 + stage);
        if (XInputGetState(0, &s) == ERROR_SUCCESS) {
            int a = s.Gamepad.wButtons & XINPUT_GAMEPAD_A;
            if (stage == 0 && a) stage = 1;
            else if (stage == 1 && !a) stage = 2;
            else if (stage == 2 && (s.Gamepad.sThumbLX > 16000 || s.Gamepad.sThumbLX < -16000))
                ExitProcess(0);
        }
        Sleep(8);
    }
}
