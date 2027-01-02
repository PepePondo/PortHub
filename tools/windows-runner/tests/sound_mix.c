#define COBJMACROS
#include <windows.h>
#include <dsound.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <stdlib.h>

#define DS(type,fn,slot,n) _Static_assert(offsetof(type##Vtbl,fn)==4*slot,#fn);
#include "../src/ds32_methods.def"
uint32_t guest32_gate(const char *s) { (void)s; return 1; }
void *guest32_low(uint32_t h, size_t n) { (void)h; return calloc(1,n); }
void guest32_unmap(void *p, size_t n) { (void)n; free(p); }
static int ready;
int ds_output_start(void) { ready = 1; return 1; }
void ds_output_close(void) { ready = 0; }
extern void ds_mix(int16_t *, unsigned);
extern uint32_t guest32_ds(const char *,const uint32_t *);
#define P(x) ((uintptr_t)(x))
#define CALL(name,...) guest32_ds(name,(uint32_t[]){__VA_ARGS__})
#define DEV(op,...) CALL("IDirectSound8." #op,__VA_ARGS__)
#define BUF(op,...) CALL("IDirectSoundBuffer8." #op,__VA_ARGS__)

int main(void)
{
    WAVEFORMATEX format = {1,1,24000,48000,2,16,0};
    DSBUFFERDESC desc = {.dwSize=sizeof desc, .dwFlags=DSBCAPS_CTRLDEFAULT, .dwBufferBytes=8, .lpwfxFormat=&format};
    uint32_t dev, buf, second, alias, a,b,n,m,position,status;
    assert(!CALL("DirectSoundCreate8",0,P(&dev),0));
    DSCAPS caps = {0};
    assert(DEV(GetCaps,dev,P(&caps)) != 0);
    caps.dwSize = sizeof caps;
    caps.dwFreeHwMixingAllBuffers = 42;
    assert(!DEV(GetCaps,dev,P(&caps)));
    assert(caps.dwMinSecondarySampleRate == 8000 && caps.dwMaxSecondarySampleRate == 192000);
    assert(!caps.dwFreeHwMixingAllBuffers && caps.dwPrimaryBuffers == 1);
    assert(caps.dwFlags & DSCAPS_SECONDARY16BIT);
    DSBUFFERDESC primary = {.dwSize=sizeof primary,.dwFlags=DSBCAPS_PRIMARYBUFFER};
    uint32_t mix;
    assert(!DEV(CreateSoundBuffer,dev,P(&primary),P(&mix),0));
    WAVEFORMATEX formats[] = {{1,1,22050,22050,1,8,0},{1,2,44100,176400,4,16,0}};
    for (int i=0;i<2;++i) {
        WAVEFORMATEX actual;
        assert(!BUF(SetFormat,mix,P(&formats[i])));
        assert(!BUF(GetFormat,mix,P(&actual),sizeof actual,P(&n)));
        assert(n == sizeof actual && !memcmp(&actual,&formats[i],n));
    }
    WAVEFORMATEX bad = {1,2,44100,176400,1,16,0}, current;
    assert(BUF(SetFormat,mix,P(&bad)) == (uint32_t)DSERR_BADFORMAT);
    assert(!BUF(GetFormat,mix,P(&current),sizeof current,0) && current.nSamplesPerSec == 44100);
    assert(!DEV(CreateSoundBuffer,dev,P(&desc),P(&buf),0));
    assert(BUF(SetFormat,buf,P(&format)) == (uint32_t)DSERR_INVALIDCALL);
    assert(!BUF(QueryInterface,buf,P(&IID_IDirectSoundBuffer8),P(&alias)) && alias==buf);
    assert(BUF(Release,alias)==1);
    assert(!BUF(Lock,buf,6,8,P(&a),P(&n),P(&b),P(&m),0));
    assert(n==2 && m==6);
    *(int16_t *)a=400;
    int16_t samples[]={100,200,300};
    memcpy((void *)b,samples,6);
    assert(BUF(Unlock,buf,a,n,b,m+1)==(uint32_t)DSERR_INVALIDPARAM);
    assert(!BUF(Unlock,buf,a,n,b,m));
    assert(!BUF(Play,buf,0,0,DSBPLAY_LOOPING) && ready);
    int16_t out[32];
    ds_mix(out,10);
    assert(out[0]==100 && out[3]==100 && out[4]==200 && out[12]==400 && out[16]==100);
    assert(!BUF(GetCurrentPosition,buf,P(&position),0) && position==2);
    assert(!BUF(SetPan,buf,10000));
    ds_mix(out,2);
    assert(out[0]==0 && out[1]==200);
    assert(!BUF(SetVolume,buf,-10000));
    ds_mix(out,2);
    assert(!out[0] && !out[1]);
    assert(!BUF(SetVolume,buf,0) && !BUF(SetPan,buf,0));
    assert(!BUF(SetFrequency,buf,48000));
    assert(!BUF(SetCurrentPosition,buf,0));
    assert(!DEV(CreateSoundBuffer,dev,P(&desc),P(&second),0));
    assert(!BUF(Lock,second,0,8,P(&a),P(&n),0,0,0));
    for (int i=0;i<4;i++) ((int16_t *)a)[i]=32760;
    assert(!BUF(Unlock,second,a,n,0,0));
    assert(!BUF(Play,second,0,0,0));
    ds_mix(out,10);
    assert(out[0]==32767 && out[16]==100);
    assert(!BUF(GetStatus,second,P(&status)) && !status);
    assert(!BUF(Stop,buf));
    ds_mix(out,1);
    assert(!out[0] && !out[1]);
    assert(!BUF(Release,second) && !BUF(Release,buf) && !ready);
    assert(!BUF(Release,mix));
    assert(!DEV(Release,dev));
    return 0;
}
