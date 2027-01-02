#define COBJMACROS
#include "window.h"
#include <dsound.h>
void start(void)
{
    HWND w = open_window();
    IDirectSound8 *ds;
    IDirectSoundBuffer *buffer;
    if (FAILED(DirectSoundCreate8(NULL,&ds,NULL))) ExitProcess(10);
    if (FAILED(IDirectSound8_SetCooperativeLevel(ds,w,DSSCL_PRIORITY))) ExitProcess(11);
    static DSCAPS caps;
    caps.dwSize = sizeof caps;
    if (FAILED(IDirectSound8_GetCaps(ds,&caps)) || !(caps.dwFlags & DSCAPS_SECONDARY16BIT)) ExitProcess(17);
    static DSBUFFERDESC primary;
    primary.dwSize=sizeof primary;
    primary.dwFlags=DSBCAPS_PRIMARYBUFFER;
    IDirectSoundBuffer *mix;
    static WAVEFORMATEX requested = {1,2,44100,176400,4,16,0};
    WAVEFORMATEX actual;
    if (FAILED(IDirectSound8_CreateSoundBuffer(ds,&primary,&mix,NULL)) ||
        FAILED(IDirectSoundBuffer_SetFormat(mix,&requested)) ||
        FAILED(IDirectSoundBuffer_GetFormat(mix,&actual,sizeof actual,NULL)) ||
        actual.nSamplesPerSec != 44100) ExitProcess(18);
    static WAVEFORMATEX fmt = {1,1,24000,48000,2,16,0};
    static DSBUFFERDESC desc;
    desc.dwSize=sizeof desc;
    desc.dwFlags=DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPAN | DSBCAPS_CTRLFREQUENCY;
    desc.dwBufferBytes=12000;
    desc.lpwfxFormat=&fmt;
    if (FAILED(IDirectSound8_CreateSoundBuffer(ds,&desc,&buffer,NULL))) ExitProcess(12);
    void *data;
    DWORD bytes;
    if (FAILED(IDirectSoundBuffer_Lock(buffer,0,12000,&data,&bytes,NULL,NULL,0)) || bytes!=12000)
        ExitProcess(13);
    for (int i=0; i<6000; i++) ((short *)data)[i]=i%60<30 ? 900 : -900;
    if (FAILED(IDirectSoundBuffer_Unlock(buffer,data,bytes,NULL,0))) ExitProcess(14);
    for (int pass=0; pass<2; pass++) {
        if (FAILED(IDirectSoundBuffer_SetPan(buffer,pass ? 10000 : -10000)) ||
            FAILED(IDirectSoundBuffer_SetFrequency(buffer,pass ? 36000 : 24000)) ||
            FAILED(IDirectSoundBuffer_SetCurrentPosition(buffer,0)) ||
            FAILED(IDirectSoundBuffer_Play(buffer,0,0,0))) ExitProcess(15);
        DWORD begin=GetTickCount(), status;
        do {
            if (!pump() || GetTickCount()-begin>3000 || FAILED(IDirectSoundBuffer_GetStatus(buffer,&status)))
                ExitProcess(16);
        } while (status & DSBSTATUS_PLAYING);
        Sleep(150);
    }
    IDirectSoundBuffer_Release(buffer);
    IDirectSoundBuffer_Release(mix);
    IDirectSound8_Release(ds);
    ExitProcess(0);
}
