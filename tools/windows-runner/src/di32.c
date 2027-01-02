// Immediate DirectInput 8 keyboard and relative mouse. Guest structures
// have 32-bit fields, including when the Android process is 64-bit.
#include "com32.h"

extern void di_snapshot(uint8_t *keys, int *x, int *y, uint16_t *buttons);
enum { ROOT, KEYBOARD, MOUSE };
enum { IDirectInput8A, IDirectInputDevice8A };
static const uint32_t root_iid[] = {0xbf798030,0x4da2483a,0x645d99aa,0x009736ed};
static const uint32_t dev_iid[] = {0x54d41080,0x4833dc15,0x8f741ba4,0x79813a73};
static const uint32_t sys_mouse[] = {0x6f1d2b60,0x11cfd5a0,0x4544c7bf,0x5453};
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
enum { MAX_DEVICES = 16 };
typedef struct { uint32_t table[2][32], object[MAX_DEVICES]; } tables;
static tables *guest;
typedef struct { unsigned refs, kind, wide, size, acquired; int x, y; } device;
static device devices[MAX_DEVICES];

static int matches(const uint32_t *id, const uint32_t *ref, int wide)
{
    return id && id[0] == ref[0] + wide && !memcmp(id+1, ref+1, 12);
}

static unsigned kind_of(const uint32_t *guid)
{
    if (matches(guid, sys_mouse, 0)) return MOUSE;
    if (matches(guid, sys_mouse, 1)) return KEYBOARD;
    return 0;
}

static uint32_t create(unsigned kind, unsigned wide, uint32_t *out)
{
    if (!guest) {
        guest = guest32_low(0x55000000, sizeof *guest);
        if (!guest) return NO_MEMORY;
        for (unsigned i = 0; i < 2; ++i)
            fill_slots(guest->table[i], 32, i ? "Unsupported.DirectInputDevice8" : "Unsupported.DirectInput8");
#define DI(type,fn,slot,n) guest->table[type][slot] = guest32_gate(#type "." #fn);
#include "di32_methods.def"
#undef DI
    }
    for (unsigned i = 0; i < MAX_DEVICES; ++i) if (!devices[i].refs) {
        devices[i] = (device){.refs=1, .kind=kind, .wide=wide};
        guest->object[i] = (uintptr_t)guest->table[kind != ROOT];
        *out = (uintptr_t)&guest->object[i];
        return 0;
    }
    return NO_MEMORY;
}

static void keyboard(uint8_t *scan, const uint8_t *vk, uint16_t pad)
{
    static const uint8_t letters[26] = {
        30,48,46,32,18,33,34,35,23,36,37,38,50,49,24,25,16,19,31,20,22,47,17,45,21,44
    };
    static const uint8_t special[][2] = {
        {27,1},{8,14},{9,15},{13,28},{17,29},{16,42},{18,56},{32,57},
        {37,203},{38,200},{39,205},{40,208},{36,199},{35,207},{46,211}
    };
    memset(scan, 0, 256);
    for (unsigned i = 0; i < 26; ++i) if (vk['A'+i]) scan[letters[i]] = 128;
    for (unsigned i = 0; i < 10; ++i) if (vk['0'+i]) scan[i ? i+1 : 11] = 128;
    for (unsigned i = 0; i < sizeof special/sizeof special[0]; ++i)
        if (vk[special[i][0]]) scan[special[i][1]] = 128;
    // XInput D-pad, A/Start and B/Back provide menu navigation.
    if (pad & 1) scan[200] = 128;
    if (pad & 2) scan[208] = 128;
    if (pad & 4) scan[203] = 128;
    if (pad & 8) scan[205] = 128;
    if (pad & 0x1010) scan[28] = 128;
    if (pad & 0x2020) scan[1] = 128;
}

extern uint32_t guest32_enum_call(uint32_t, const void *, unsigned, uint32_t);

static uint32_t device_type(unsigned kind) { return kind == MOUSE ? 0x212 : 0x413; }

static void describe(uint32_t *data, unsigned kind, unsigned wide)
{
    unsigned bytes = wide ? 1100 : 580;
    memset(data,0,bytes);
    data[0]=bytes;
    memcpy(data+1,sys_mouse,16);
    if (kind == KEYBOARD) ++data[1];
    memcpy(data+5,data+1,16);
    data[9]=device_type(kind);
    const char *text=kind==MOUSE ? "System mouse" : "System keyboard";
    uint8_t *label=(void *)(data+10);
    unsigned stride=wide ? 2 : 1;
    for (unsigned i=0; text[i]; ++i)
        label[stride*i]=label[stride*(260+i)]=text[i];
}

static uint32_t enumerate(unsigned wide, const uint32_t *a)
{
    if (!a[2]) return BAD_ARG;
    if (a[4]&0x100) return 0; // no force feedback
    for (unsigned k=KEYBOARD;k<=MOUSE;++k) {
        if (a[1] && a[1]!=(k==MOUSE ? 2u : 3u) && a[1]!=(device_type(k)&255)) continue;
        uint32_t info[275];
        describe(info,k,wide);
        // Enum callbacks can call CreateDevice or GetDeviceStatus.
        pthread_mutex_unlock(&lock);
        uint32_t more=guest32_enum_call(a[2],info,info[0],a[3]);
        pthread_mutex_lock(&lock);
        if (!more) break;
    }
    return 0;
}

static uint32_t dispatch(const char *name, const uint32_t *a)
{
    if (!strcmp(name, "DirectInput8Create")) {
        if (!a[3] || a[4] || a[1] != 0x800) return BAD_ARG;
        OUT(a[3]) = 0;
        int wide = matches(PTR(a[2]), root_iid, 1);
        if (!wide && !matches(PTR(a[2]), root_iid, 0)) return NO_INTERFACE;
        return create(ROOT, wide, PTR(a[3]));
    }
    if (!guest) return BAD_ARG;
    uint32_t offset = a[0] - (uintptr_t)guest->object;
    if (offset % 4 || offset >= sizeof guest->object) return BAD_ARG;
    device *d = &devices[offset / 4];
    if (!d->refs) return BAD_ARG;
    const char *op = strchr(name, '.') + 1;
    if (!strcmp(op,"AddRef")) return ++d->refs;
    if (!strcmp(op,"Release")) return --d->refs;
    if (!strcmp(op,"QueryInterface")) {
        if (!a[2]) return BAD_ARG;
        OUT(a[2]) = 0;
        if (!iid_unknown(PTR(a[1])) && !matches(PTR(a[1]), d->kind ? dev_iid : root_iid, d->wide))
            return NO_INTERFACE;
        ++d->refs;
        OUT(a[2]) = a[0];
        return 0;
    }
    if (d->kind == ROOT) {
        if (!strcmp(op,"EnumDevices")) return enumerate(d->wide,a);
        unsigned kind = kind_of(PTR(a[1]));
        if (!strcmp(op,"GetDeviceStatus")) return kind ? 0 : 0x80040154;
        if (strcmp(op,"CreateDevice") || !a[2] || a[3]) return BAD_ARG;
        OUT(a[2]) = 0;
        return kind ? create(kind, d->wide, PTR(a[2])) : 0x80040154;
    }
    if (!strcmp(op,"GetDeviceInfo")) {
        if (!a[1] || OUT(a[1])!=(d->wide ? 1100u : 580u)) return BAD_ARG;
        describe(PTR(a[1]),d->kind,d->wide);
        return 0;
    }
    if (!strcmp(op,"GetCapabilities")) {
        uint32_t *caps=PTR(a[1]);
        if (!caps || caps[0]!=44) return BAD_ARG;
        memset(caps+1,0,40);
        caps[1]=1; // DIDC_ATTACHED
        caps[2]=device_type(d->kind);
        caps[3]=d->kind==MOUSE ? 2 : 0;
        caps[4]=d->kind==MOUSE ? 1 : 256;
        return 0;
    }
    if (!strcmp(op,"SetDataFormat")) {
        uint32_t *f = PTR(a[1]);
        if (d->acquired) return 0x800700aa;
        if (!f || f[0] != 24 || f[1] != 16 || !f[5]) return BAD_ARG;
        if (d->kind == KEYBOARD ? f[3] != 256 : (f[3] != 16 && f[3] != 20)) return UNSUPPORTED;
        if (f[4] != (d->kind == KEYBOARD ? 256 : f[3] - 9)) return UNSUPPORTED;
        uint32_t *obj = PTR(f[5]);
        for (unsigned i = 0; i < f[4]; i++)
            if (obj[4*i+1] != (d->kind == KEYBOARD ? i : i < 3 ? 4*i : i+9)) return UNSUPPORTED;
        if (d->kind == MOUSE && !(f[2] & 2)) return UNSUPPORTED;
        d->size = f[3];
        return 0;
    }
    if (!strcmp(op,"SetCooperativeLevel")) {
        unsigned flags = a[2];
        if ((flags & 3) != 1 && (flags & 3) != 2) return BAD_ARG;
        if ((flags & 12) != 4 && (flags & 12) != 8) return BAD_ARG;
        // Both focus policies use the sole game window. This never
        // requests input from Android while another app is in focus.
        return 0;
    }
    uint8_t keys[256];
    uint16_t buttons;
    int x,y;
    if (!strcmp(op,"Acquire")) {
        if (!d->size) return 0x80070015;
        if (d->acquired) return 1;
        di_snapshot(keys,&d->x,&d->y,&buttons);
        d->acquired = 1;
        return 0;
    }
    if (!strcmp(op,"Unacquire")) {
        if (!d->acquired) return 1;
        d->acquired = 0;
        return 0;
    }
    if (!d->acquired) return 0x8007000c;
    if (!strcmp(op,"Poll")) return 1; // DI_NOEFFECT for unbuffered devices
    if (strcmp(op,"GetDeviceState") || !a[2] || a[1] != d->size) return BAD_ARG;
    di_snapshot(keys,&x,&y,&buttons);
    uint8_t *out = PTR(a[2]);
    if (d->kind == KEYBOARD) keyboard(out,keys,buttons);
    else {
        uint32_t delta[] = {(uint32_t)x-d->x, (uint32_t)y-d->y, 0};
        memset(out,0,d->size);
        memcpy(out,delta,sizeof delta);
        out[12] = keys[1] ? 128 : 0;
        out[13] = keys[2] ? 128 : 0;
        d->x = x; d->y = y;
    }
    return 0;
}

uint32_t guest32_di(const char *name, const uint32_t *a)
{
    pthread_mutex_lock(&lock);
    uint32_t hr = dispatch(name,a);
    pthread_mutex_unlock(&lock);
    return hr;
}
