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
        static WAVEHDR hdr[12];
        HWAVEOUT device;
        if (waveOutOpen(&device, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL)) ExitProcess(4);
        DWORD volume=0;
        if (waveOutGetVolume(device,&volume) || waveOutSetVolume(device,volume) ||
            waveOutPause(device)) ExitProcess(9);
        hdr[0].lpData=(LPSTR)samples;
        hdr[0].dwBufferLength=1000*sizeof(short);
        if (waveOutPrepareHeader(device,hdr,sizeof *hdr) || waveOutWrite(device,hdr,sizeof *hdr) ||
            waveOutReset(device) || !(hdr[0].dwFlags&WHDR_DONE) || (hdr[0].dwFlags&WHDR_INQUEUE) ||
            waveOutUnprepareHeader(device,hdr,sizeof *hdr)) ExitProcess(10);
        if (waveOutPause(device)) ExitProcess(11);
        for (int i=0; i<12; ++i) {
            hdr[i].lpData = (LPSTR)(samples + 1000*i);
            hdr[i].dwBufferLength = 1000*sizeof(short);
            if (waveOutPrepareHeader(device,&hdr[i],sizeof hdr[i]) ||
                waveOutWrite(device,&hdr[i],sizeof hdr[i])) ExitProcess(5);
        }
        if (waveOutRestart(device)) ExitProcess(12);
        begin = GetTickCount();
        for (int i=0; i<12; ++i) {
            while (!(hdr[i].dwFlags & WHDR_DONE))
                if (!pump() || GetTickCount() - begin > 3000) ExitProcess(6);
            if (waveOutUnprepareHeader(device,&hdr[i],sizeof hdr[i])) ExitProcess(7);
        }
        if (waveOutClose(device)) ExitProcess(7);
        ExitProcess(0);
    }
    ExitProcess(8);
}
