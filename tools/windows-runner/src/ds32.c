// DirectSound software buffers. Only Unlock publishes guest writes to
// the mixer. The audio callback never reads a live guest pointer.
#include "com32.h"
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

enum { IDirectSound8, IDirectSoundBuffer8, LIMIT = 64, RATE = 48000 };
enum { BAD_FORMAT = 0x88780064u, INVALID_CALL = 0x88780032u, NO_CONTROL = 0x8878001eu };
typedef struct { uint32_t tables[2][32], objects[LIMIT]; } tables;
typedef struct {
    unsigned refs, flags, size, block, channels, hz, freq, bits, playing, loop;
    int volume, pan;
    float left, right;
    uint64_t phase;
    uint8_t *samples, *edit;
    uint32_t offset, first, second;
} voice;
static tables *guest;
static voice voices[LIMIT];
static pthread_mutex_t guard = PTHREAD_MUTEX_INITIALIZER;
static const uint32_t iid[2][2][4] = {
    {{0x279afa83,0x11ce4981,0x200021a5,0x60e50baf},{0xc50a7e93,0x4834f395,0xa97ff69e,0x6609e59d}},
    {{0x279afa85,0x11ce4981,0x200021a5,0x60e50baf},{0x6825a449,0x4d827524,0xe3500f92,0x1eabb36a}}
};
extern int ds_output_start(void);
extern void ds_output_close(void);

static int sample(const uint8_t *p, unsigned bits)
{
    if (bits == 8) return ((int)*p - 128) * 256;
    int16_t value;
    memcpy(&value, p, 2);
    return value;
}

static int16_t clamp16(int x)
{
    return x > 32767 ? 32767 : x < -32768 ? -32768 : x;
}

void ds_mix(int16_t *out, unsigned frames)
{
    memset(out, 0, frames * 4);
    if (pthread_mutex_trylock(&guard)) return;
    for (unsigned at = 0; at < frames;) {
        int accum[256] = {0};
        unsigned n = frames - at > 128 ? 128 : frames - at;
        for (unsigned i = 0; i < LIMIT; ++i) {
            voice *v = &voices[i];
            if (!v->playing || !v->samples) continue;
            uint64_t period = (uint64_t)(v->size / v->block) * RATE;
            for (unsigned f = 0; f < n; ++f) {
                const uint8_t *p = v->samples + (v->phase / RATE) * v->block;
                accum[2*f] += (int)(sample(p,v->bits) * v->left);
                if (v->channels == 2) p += v->bits / 8;
                accum[2*f+1] += (int)(sample(p,v->bits) * v->right);
                v->phase += v->freq;
                if (v->phase >= period) {
                    if (!v->loop) { v->playing = 0; v->phase = 0; break; }
                    v->phase %= period;
                }
            }
        }
        for (unsigned j = 0; j < 2*n; ++j) out[2*at+j] = clamp16(accum[j]);
        at += n;
    }
    pthread_mutex_unlock(&guard);
}

static int format(voice *v, const void *src)
{
    uint16_t f[8];
    if (!src) return 0;
    memcpy(f,src,sizeof f);
    unsigned hz = f[2] | ((uint32_t)f[3] << 16);
    if (f[0] != 1 || (f[1] != 1 && f[1] != 2) || (f[7] != 8 && f[7] != 16) ||
        f[6] != f[1]*f[7]/8 || hz < 8000 || hz > 192000 || v->size % f[6]) return 0;
    v->channels=f[1]; v->block=f[6]; v->hz=v->freq=hz; v->bits=f[7];
    return 1;
}

static uint32_t create(const uint32_t *desc, uint32_t *out)
{
    if (!out) return BAD_ARG;
    *out = 0;
    if (!guest) {
        guest = guest32_low(0x56000000,sizeof *guest);
        if (!guest) return NO_MEMORY;
        for (int t=0; t<2; ++t)
            fill_slots(guest->tables[t],32, t ? "Unsupported.DirectSoundBuffer8" : "Unsupported.DirectSound8");
#define DS(type,fn,slot,n) guest->tables[type][slot] = guest32_gate(#type "." #fn);
#include "ds32_methods.def"
#undef DS
    }
    unsigned i = 0;
    while (i < LIMIT && voices[i].refs) ++i;
    if (i == LIMIT) return NO_MEMORY;
    voice v = {.refs=1,.left=1,.right=1};
    if (desc) {
        if (desc[0]!=20 && desc[0]!=36) return BAD_ARG;
        v.flags=desc[1]; v.size=desc[2];
        if (v.flags & (4|16|256|512)) return UNSUPPORTED; // hardware, 3D, notifications, FX
        if (v.flags & 1) {
            if (v.size || desc[4]) return BAD_ARG;
            v.hz=v.freq=RATE; v.channels=2; v.block=4; v.bits=16;
        } else {
            if (v.size < 4 || v.size > (16u<<20)) return BAD_ARG;
            if (!format(&v,PTR(desc[4]))) return BAD_FORMAT;
            v.samples=malloc(v.size);
            v.edit=guest32_low(0x30000000,v.size);
            if (!v.samples || !v.edit) {
                free(v.samples);
                if (v.edit) guest32_unmap(v.edit,v.size);
                return NO_MEMORY;
            }
            memset(v.samples,v.bits==8 ? 128 : 0,v.size);
            memcpy(v.edit,v.samples,v.size);
        }
    }
    voices[i]=v;
    guest->objects[i]=(uintptr_t)guest->tables[desc != NULL];
    *out=(uintptr_t)&guest->objects[i];
    return 0;
}

static unsigned cursor(voice *v, int write)
{
    unsigned frame = v->phase / RATE;
    if (write && v->playing) frame += v->freq / 100;
    return v->size ? (frame * v->block) % v->size : 0;
}

static uint32_t dispatch(const char *name, const uint32_t *a)
{
    const char *op = strchr(name,'.');
    if (!op) {
        if (a[0] || a[2]) return UNSUPPORTED;
        return create(NULL,PTR(a[1]));
    }
    ++op;
    if (!guest) return BAD_ARG;
    uint32_t off = a[0] - (uintptr_t)guest->objects;
    if (off % 4 || off >= sizeof guest->objects) return BAD_ARG;
    voice *v=&voices[off/4];
    if (!v->refs) return BAD_ARG;
    if (!strcmp(op,"QueryInterface")) {
        if (!a[1] || !a[2]) return BAD_ARG;
        OUT(a[2])=0;
        const uint32_t (*ids)[4] = iid[v->block != 0];
        if (!iid_unknown(PTR(a[1])) && memcmp(ids[0],PTR(a[1]),16) && memcmp(ids[1],PTR(a[1]),16))
            return NO_INTERFACE;
        OUT(a[2])=a[0]; ++v->refs;
        return 0;
    }
    if (!strcmp(op,"AddRef")) return ++v->refs;
    if (!strcmp(op,"Release")) {
        if (--v->refs) return v->refs;
        if (v->edit) guest32_unmap(v->edit,v->size);
        free(v->samples);
        memset(v,0,sizeof *v);
        for (int i=0; i<LIMIT; ++i) if (voices[i].samples) return 0;
        ds_output_close();
        return 0;
    }
    if (!strcmp(op,"SetCooperativeLevel")) return a[1] && a[2]>=1 && a[2]<=3 ? 0 : BAD_ARG;
    if (!strcmp(op,"CreateSoundBuffer")) return !a[1] || a[3] ? BAD_ARG : create(PTR(a[1]),PTR(a[2]));
    if (!v->block && !strcmp(op,"GetCaps")) {
        uint32_t *caps = PTR(a[1]);
        if (!caps || caps[0] != 96) return BAD_ARG;
        memset(caps + 1, 0, 92);
        // Software stereo PCM16 output, variable-rate mono/stereo PCM8/16 sources.
        caps[1] = 0x0f3a;
        caps[2] = 8000;
        caps[3] = 192000;
        caps[4] = 1;
        return 0;
    }
    if (!v->block) return BAD_ARG;
    if (!strcmp(op,"GetCaps")) {
        uint32_t *caps=PTR(a[1]);
        if (!caps || caps[0]!=20) return BAD_ARG;
        caps[1]=v->flags|8; caps[2]=v->size; caps[3]=caps[4]=0;
        return 0;
    }
    if (!strcmp(op,"SetFormat")) {
        if (!(v->flags & 1)) return INVALID_CALL;
        // Primary mix format is fixed. Secondary buffers are resampled.
        voice probe={0};
        if (!format(&probe,PTR(a[1])) || probe.hz!=RATE || probe.block!=4) return BAD_FORMAT;
        return 0;
    }
    if (!strcmp(op,"GetFormat")) {
        uint32_t bps=v->hz*v->block;
        uint16_t f[]={1,v->channels,v->hz,v->hz>>16,bps,bps>>16,v->block,v->bits,0};
        if (a[3]) OUT(a[3])=sizeof f;
        if (!a[1]) return a[3] ? 0 : BAD_ARG;
        if (a[2]<sizeof f) return BAD_ARG;
        memcpy(PTR(a[1]),f,sizeof f);
        return 0;
    }
    if (!strcmp(op,"GetStatus")) {
        if (!a[1]) return BAD_ARG;
        OUT(a[1])=v->playing ? 1 | (v->loop ? 4 : 0) : 0;
        return 0;
    }
    if (!strcmp(op,"Restore")) return 0; // system memory never loses its contents
    if (!v->samples) return UNSUPPORTED;
    if (!strcmp(op,"Lock")) {
        unsigned offset=(a[7]&1) ? cursor(v,1) : a[1], len=(a[7]&2) ? v->size : a[2];
        if (v->first || !a[3] || !a[4] || !len || len>v->size || offset>=v->size || (a[7]&~3)) return BAD_ARG;
        unsigned first = len < v->size-offset ? len : v->size-offset;
        if (first<len && (!a[5] || !a[6])) return BAD_ARG;
        v->offset=offset; v->first=first; v->second=len-first;
        OUT(a[3])=(uintptr_t)(v->edit+offset); OUT(a[4])=first;
        if (a[5]) OUT(a[5])=v->second ? (uintptr_t)v->edit : 0;
        if (a[6]) OUT(a[6])=v->second;
        return 0;
    }
    if (!strcmp(op,"Unlock")) {
        if (!v->first || PTR(a[1])!=v->edit+v->offset || a[2]>v->first || a[4]>v->second ||
            (a[4] && PTR(a[3])!=v->edit)) return BAD_ARG;
        memcpy(v->samples+v->offset,v->edit+v->offset,a[2]);
        memcpy(v->samples,v->edit,a[4]);
        v->first=v->second=0;
        return 0;
    }
    if (!strcmp(op,"Play")) {
        if (a[3]&~1u) return UNSUPPORTED;
        if (!ds_output_start()) return 0x88780078u;
        v->loop=a[3]&1; v->playing=1;
        return 0;
    }
    if (!strcmp(op,"Stop")) { v->playing=0; return 0; }
    if (!strcmp(op,"GetCurrentPosition")) {
        if (!a[1] && !a[2]) return BAD_ARG;
        if (a[1]) OUT(a[1])=cursor(v,0);
        if (a[2]) OUT(a[2])=cursor(v,1);
        return 0;
    }
    if (!strcmp(op,"SetCurrentPosition")) {
        if (a[1]>=v->size) return BAD_ARG;
        v->phase=(uint64_t)(a[1]/v->block)*RATE;
        return 0;
    }
    unsigned flag = !strcmp(op+3,"Volume") ? 128 : !strcmp(op+3,"Pan") ? 64 : 32;
    if (!(v->flags & flag)) return NO_CONTROL;
    if (op[0]=='G') {
        if (!a[1]) return BAD_ARG;
        OUT(a[1])=flag==128 ? (unsigned)v->volume : flag==64 ? (unsigned)v->pan : v->freq;
        return 0;
    }
    int value=(int32_t)a[1];
    if (flag==32) {
        if (value && (value<100 || value>200000)) return BAD_ARG;
        v->freq=value ? (unsigned)value : v->hz;
        return 0;
    }
    if (value < -10000 || value > (flag==128 ? 0 : 10000)) return BAD_ARG;
    if (flag==128) v->volume=value;
    else v->pan=value;
    int l=v->volume-(v->pan>0 ? v->pan : 0), r=v->volume+(v->pan<0 ? v->pan : 0);
    v->left=l<=-10000 ? 0.f : powf(10.f,l/2000.f);
    v->right=r<=-10000 ? 0.f : powf(10.f,r/2000.f);
    return 0;
}

uint32_t guest32_ds(const char *name, const uint32_t *a)
{
    pthread_mutex_lock(&guard);
    uint32_t hr=dispatch(name,a);
    pthread_mutex_unlock(&guard);
    return hr;
}
