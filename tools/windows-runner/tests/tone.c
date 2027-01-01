#include "window.h"
#include <xinput.h>
#include <mmsystem.h>

void start(void)
{
    HWND w = open_window();
    SetWindowTextW(w, L"Press A to play a short tone");
    DWORD begin = GetTickCount();
    XINPUT_STATE state;
    while (pump()) {
        if (GetTickCount() - begin > 30000) ExitProcess(3);
        if (XInputGetState(0, &state) || !(state.Gamepad.wButtons & XINPUT_GAMEPAD_A)) continue;
        static short samples[12000];
        for (unsigned i = 0; i < 12000; ++i)
            samples[i] = (i % 100 < 50 ? 1200 : -1200);
        static WAVEFORMATEX fmt = { WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0 };
        static WAVEHDR hdr;
        HWAVEOUT device;
        if (waveOutOpen(&device, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL)) ExitProcess(4);
        hdr.lpData = (LPSTR)samples;
        hdr.dwBufferLength = sizeof samples;
        if (waveOutPrepareHeader(device, &hdr, sizeof hdr) ||
            waveOutWrite(device, &hdr, sizeof hdr)) ExitProcess(5);
        begin = GetTickCount();
        while (!(hdr.dwFlags & WHDR_DONE))
            if (!pump() || GetTickCount() - begin > 3000) ExitProcess(6);
        if (waveOutUnprepareHeader(device, &hdr, sizeof hdr) || waveOutClose(device)) ExitProcess(7);
        ExitProcess(0);
    }
    ExitProcess(8);
}
