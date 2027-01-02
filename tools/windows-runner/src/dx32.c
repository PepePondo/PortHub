// Small i386 COM adapters for the existing x64 DXVK runner. Only the
// rendering thread may use these proxies. No host pointers in guest objects.
#include "bx.h"
#include "dx32_layout.h"
#include "display.h"
#include "monitor32.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

// DXVK sees the Android output size through its x64 GetClientRect.
// The PE32 window has its own client area and may resize between resets.
static void presentation32(uint32_t wide[16],const uint32_t pp[14])
{
    present9_widen(wide,pp);
    if (!pp[8] || (pp[0] && pp[1])) return;
    int w,h;
    display_client_size(&w,&h);
    if (!pp[0] && w>0) wide[0]=w;
    if (!pp[1] && h>0) wide[1]=h;
}

enum iface { IDirect3D9, IDirect3DDevice9, IDirect3DTexture9, IDirect3DVertexBuffer9, IDirect3DIndexBuffer9,
    IDirect3DVertexDeclaration9, IDirect3DVertexShader9, IDirect3DPixelShader9, IDirect3DSurface9, TYPES };
typedef struct { enum iface type; const char *name; unsigned slot, words; } method;
#define METHOD(type, name, slot, words) {type, #type "." #name, slot, words},
static const method methods[] = {
#include "dx32_methods.def"
};
#undef METHOD

enum { SLOTS = DX32_SLOTS, OBJECTS = 2048 };
typedef struct {
    uint32_t tables[TYPES][SLOTS];
    uint32_t objects[OBJECTS];
} guest_tables;
static guest_tables *guest;
static struct { uint64_t ptr; enum iface type; unsigned refs; } objects[OBJECTS];
// One lock per texture or surface. DXT pitch counts rows of 4x4 blocks.
// DXVK returns a full-width pointer and a driver-specific row pitch.
static struct {
    unsigned width,height,levels,block,level,stride,rows;
    uint8_t *staging, *pixels;
    int pitch, read_only;
} textures[OBJECTS];
extern void guest32_unmap(void *, size_t);
typedef struct {
    uint32_t size, length, read_only;
    void *host, *guest;
} buffer_lock;
static buffer_lock buffers[OBJECTS];
static int owner;
extern uint32_t guest32_gate(const char *name);
extern void *guest32_low(uint32_t hint, size_t size);
extern void *dxvk32_export(const char *name);

static void unsupported(const char *what)
{
    fprintf(stderr, "[i386] unsupported DXVK call: %s\n", what);
    fflush(stderr);
    _exit(12);
}

static int setup(void)
{
    if (guest) return owner == gettid();
    guest = guest32_low(0x44000000, sizeof *guest);
    if (!guest) return 0;
    owner = gettid();
    for (int t = 0; t < TYPES; ++t) {
        for (int i = 0; i < SLOTS; ++i) guest->tables[t][i] = guest32_dx_stop(i);
        guest->tables[t][1] = guest32_gate("AddRef");
        guest->tables[t][2] = guest32_gate("Release");
    }
    for (size_t i = 0; i < sizeof methods / sizeof *methods; ++i) {
        const method *m = &methods[i];
        guest->tables[m->type][m->slot] = guest32_gate(m->name);
    }
    return 1;
}

static uint32_t wrap(enum iface type, uint64_t ptr)
{
    if (!ptr) return 0;
    int free_slot = -1;
    for (int i = 0; i < OBJECTS; ++i) {
        if (objects[i].ptr == ptr && objects[i].type == type) {
            objects[i].refs++;
            return (uintptr_t)&guest->objects[i];
        }
        if (!objects[i].ptr && free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) unsupported("COM proxy capacity");
    int i = free_slot;
    objects[i].ptr = ptr;
    objects[i].type = type;
    objects[i].refs = 1;
    guest->objects[i] = (uintptr_t)guest->tables[type];
    return (uintptr_t)&guest->objects[i];
}

// Diagnose the original proxy using our own table, without dereferencing
// the caller's COM pointer or assuming a signature for the missing slot.
const char *guest32_dx_interface(uint32_t address)
{
    static const char *const names[] = {
        "IDirect3D9", "IDirect3DDevice9", "IDirect3DTexture9",
        "IDirect3DVertexBuffer9", "IDirect3DIndexBuffer9",
        "IDirect3DVertexDeclaration9", "IDirect3DVertexShader9",
        "IDirect3DPixelShader9", "IDirect3DSurface9"
    };
    _Static_assert(sizeof names/sizeof *names==TYPES,"D3D9 interface names");
    if (!guest || owner!=gettid()) return "D3D9";
    uint32_t offset=address-(uint32_t)(uintptr_t)guest->objects;
    if (offset>=sizeof guest->objects || offset%4 || !objects[offset/4].ptr) return "D3D9";
    return names[objects[offset/4].type];
}

static unsigned index_of(uint32_t address)
{
    uint32_t offset = address - (uint32_t)(uintptr_t)guest->objects;
    if (offset >= sizeof guest->objects || offset % 4 || !objects[offset/4].ptr)
        unsupported("invalid COM object");
    return offset / 4;
}

static uint64_t forward(uint64_t self, int slot, int words, const uint64_t *v)
{
    void **table = *(void ***)(uintptr_t)self;
    return bx_call(table[slot], words, self, v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]);
}

#define INVALID_CALL 0x8876086cu

// Output interfaces need an eight-byte temporary, even on failure.
static uint32_t output_object(uint64_t self,const method *m,uint64_t *v,unsigned pos,enum iface type)
{
    uint32_t *out=(void *)(uintptr_t)v[pos];
    if (!out) return INVALID_CALL;
    uint64_t native=0;
    v[pos]=(uintptr_t)&native;
    uint32_t hr=forward(self,m->slot,m->words,v);
    *out=(int32_t)hr<0 ? 0 : wrap(type,native);
    return hr;
}

static int input_object(uint64_t *v,unsigned pos,enum iface type)
{
    if (!v[pos]) return 1;
    unsigned i=index_of(v[pos]);
    if (objects[i].type!=type) return 0;
    v[pos]=objects[i].ptr;
    return 1;
}

uint32_t guest32_dx(const char *name, const uint32_t *a)
{
    if (!strcmp(name, "Direct3DCreate9")) {
        if (!setup()) return 0;
        void *fn = dxvk32_export(name);
        if (!fn) return 0;
        return wrap(IDirect3D9, bx_call(fn, 1, (uint64_t)a[0]));
    }
    if (!guest || owner != gettid() || !strcmp(name, "Unsupported")) unsupported(name);
    unsigned i = index_of(a[0]);
    uint64_t self = objects[i].ptr, v[9] = {0};
    if (!strcmp(name, "Release") || !strcmp(name, "AddRef")) {
        int release = !strcmp(name, "Release");
        if (release && objects[i].refs == 1 && (textures[i].staging || buffers[i].guest))
            unsupported("release while locked");
        uint32_t refs = forward(self, release ? 2 : 1, 1, v);
        if (!release) objects[i].refs++;
        else if (!--objects[i].refs) {
            objects[i].ptr = 0;
            guest->objects[i] = 0;
        }
        return refs;
    }
    const method *m = NULL;
    for (size_t j = 0; j < sizeof methods / sizeof *methods; ++j)
        if (objects[i].type == methods[j].type && !strcmp(name, methods[j].name)) {
            m = &methods[j];
            break;
        }
    if (!m || m->words > 9) unsupported(name);
    for (unsigned j = 1; j < m->words; ++j) v[j] = a[j];
    if (m->type==IDirect3DTexture9 && m->slot==18)
        return output_object(self,m,v,2,IDirect3DSurface9);
    if (m->type==IDirect3DDevice9) {
        unsigned slot=m->slot;
        if ((slot>=86 && slot<=88) || (slot>=91 && slot<=93) || (slot>=106 && slot<=108)) {
            enum iface type=slot<91 ? IDirect3DVertexDeclaration9 :
                slot<106 ? IDirect3DVertexShader9 : IDirect3DPixelShader9;
            unsigned op=slot-(slot<91 ? 86 : slot<106 ? 91 : 106);
            if (op!=1) return output_object(self,m,v,op==0 ? 2 : 1,type);
            if (!input_object(v,1,type)) return INVALID_CALL;
        }
        switch (slot) {
            case 18: return output_object(self,m,v,4,IDirect3DSurface9);
            case 28: case 29: case 36:
                if (a[m->words-1]) return INVALID_CALL;
                return output_object(self,m,v,m->words-2,IDirect3DSurface9);
            case 38: case 40: return output_object(self,m,v,m->words-1,IDirect3DSurface9);
            case 30: case 32: case 34:
                if (!input_object(v,slot==32 ? 2 : 3,IDirect3DSurface9)) return INVALID_CALL;
                // fall through to unwrap the source
            case 35: case 37: case 39:
                if (!input_object(v,slot==37 ? 2 : 1,IDirect3DSurface9)) return INVALID_CALL;
                break;
        }
    }
    if (m->type == IDirect3D9 && m->slot == 5) {
        // WHQLLevel ends at byte 1100 in both ABIs. Don't copy x64 tail padding.
        if (!a[3]) return INVALID_CALL;
        _Alignas(8) uint8_t id[1104] = {0};
        v[3] = (uintptr_t)id;
        uint32_t hr = forward(self, m->slot, m->words, v);
        if ((int32_t)hr >= 0) memcpy((void *)(uintptr_t)a[3], id, 1100);
        return hr;
    }
    if (m->type == IDirect3D9 && m->slot == 15) {
        uint64_t monitor = forward(self, m->slot, m->words, v);
        return monitor ? PRIMARY_MONITOR32 : 0;
    }
    if (m->type == IDirect3DDevice9 && m->slot == 6) {
        if (!a[1]) return INVALID_CALL;
        uint64_t api = 0;
        v[1] = (uintptr_t)&api;
        uint32_t hr = forward(self, m->slot, m->words, v);
        *(uint32_t *)(uintptr_t)a[1] = (int32_t)hr < 0 ? 0 : wrap(IDirect3D9, api);
        return hr;
    }
    if (m->type == IDirect3DDevice9 && m->slot == 9) {
        if (!a[1]) return INVALID_CALL;
        _Alignas(8) uint32_t wide[6] = {0};
        v[1] = (uintptr_t)wide;
        uint32_t hr = forward(self, m->slot, m->words, v);
        if ((int32_t)hr >= 0) {
            uint32_t compact[] = {wide[0], wide[1], wide[2], wide[4]};
            memcpy((void *)(uintptr_t)a[1], compact, sizeof compact);
        }
        return hr;
    }
    if (m->type == IDirect3DDevice9 && m->slot == 16) {
        if (!a[1]) return INVALID_CALL;
        _Alignas(8) uint32_t wide[16];
        uint32_t *pp = (void *)(uintptr_t)a[1];
        presentation32(wide, pp);
        v[1] = (uintptr_t)wide;
        uint32_t hr = forward(self, m->slot, m->words, v);
        present9_narrow(pp, wide);
        return hr;
    }
    if (m->type == IDirect3D9 && m->slot == 16) {
        if (!a[5] || !a[6]) return INVALID_CALL;
        uint32_t *pp = (void *)(uintptr_t)a[5], *out = (void *)(uintptr_t)a[6];
        _Alignas(8) uint32_t wide[16];
        uint64_t device = 0;
        presentation32(wide, pp);
        v[5] = (uintptr_t)wide;
        v[6] = (uintptr_t)&device;
        uint32_t hr = forward(self, m->slot, m->words, v);
        present9_narrow(pp, wide);
        *out = (int32_t)hr < 0 ? 0 : wrap(IDirect3DDevice9, device);
        fprintf(stderr, "[i386] D3D9 CreateDevice %08x\n", hr);
        return hr;
    }
    if (m->type == IDirect3DDevice9 && (m->slot == 26 || m->slot == 27)) {
        if (!a[5] || a[6] || !a[1]) return INVALID_CALL;
        uint32_t *out = (void *)(uintptr_t)a[5];
        *out = 0;
        uint64_t ptr = 0;
        v[5] = (uintptr_t)&ptr;
        uint32_t hr = forward(self, m->slot, m->words, v);
        if ((int32_t)hr >= 0 && ptr) {
            *out = wrap(m->slot == 26 ? IDirect3DVertexBuffer9 : IDirect3DIndexBuffer9, ptr);
            buffers[index_of(*out)].size = a[1];
        }
        return hr;
    }
    if (m->type == IDirect3DDevice9 && (m->slot == 100 || m->slot == 104)) {
        int arg = m->slot == 100 ? 2 : 1;
        if (a[arg]) {
            unsigned k = index_of(a[arg]);
            if (objects[k].type != (arg == 2 ? IDirect3DVertexBuffer9 : IDirect3DIndexBuffer9))
                return INVALID_CALL;
            v[arg] = objects[k].ptr;
        }
    }
    if (m->type == IDirect3DVertexBuffer9 || m->type == IDirect3DIndexBuffer9) {
        buffer_lock *b = &buffers[i];
        if (m->slot == 11) {
            if (b->guest || !a[3] || a[1] >= b->size) return INVALID_CALL;
            uint32_t remaining = b->size - a[1], len = a[2] ? a[2] : remaining;
            if (len > remaining || len > (256u << 20)) return INVALID_CALL;
            uint32_t *out = (void *)(uintptr_t)a[3];
            *out = 0;
            void *temp = guest32_low(0x28000000, len);
            if (!temp) return 0x8007000e;
            void *data = NULL;
            v[3] = (uintptr_t)&data;
            uint32_t hr = forward(self, m->slot, m->words, v);
            if ((int32_t)hr < 0 || !data) {
                guest32_unmap(temp, len);
                return (int32_t)hr < 0 ? hr : INVALID_CALL;
            }
            if (!(a[4] & 0x2000)) memcpy(temp, data, len); // DISCARD has no old contents
            b->host = data;
            b->guest = temp;
            b->length = len;
            b->read_only = a[4] & 0x10;
            *out = (uintptr_t)temp;
            return hr;
        }
        if (m->slot == 12) {
            if (!b->guest) return INVALID_CALL;
            if (!b->read_only) memcpy(b->host, b->guest, b->length);
            uint32_t hr = forward(self, m->slot, m->words, v);
            guest32_unmap(b->guest,b->length);
            b->guest = b->host = NULL;
            return hr;
        }
    }
    if (m->type == IDirect3DDevice9 && m->slot == 23) {
        if (!a[7]) return INVALID_CALL;
        uint32_t *out = (void *)(uintptr_t)a[7];
        *out = 0;
        unsigned block=0;
        if (a[5]==0x31545844) block=8; // DXT1
        else if (a[5]==0x33545844 || a[5]==0x35545844) block=16; // DXT3/5
        else if (a[5]!=21 && a[5]!=22) return INVALID_CALL;
        unsigned levels=1;
        for (unsigned n=a[1]>a[2]?a[1]:a[2];n>1;n>>=1) ++levels;
        if (!a[1] || !a[2] || a[1] > 8192 || a[2] > 8192 || a[3]>levels ||
            a[8]) return INVALID_CALL;
        // D3DUSAGE_RENDERTARGET requires D3DPOOL_DEFAULT. DXVK validates
        // format and device support. Never stage a GPU-only target as a lock.
        int render_target=a[4]==1 && a[6]==0 && !block;
        if (!render_target && (a[4] || a[6]!=1)) return INVALID_CALL;
        uint64_t texture = 0;
        v[7] = (uintptr_t)&texture;
        uint32_t hr = forward(self, m->slot, m->words, v);
        if ((int32_t)hr >= 0 && texture) {
            *out = wrap(IDirect3DTexture9, texture);
            unsigned k = index_of(*out);
            textures[k].width=a[1]; textures[k].height=a[2];
            textures[k].levels=render_target ? 0 : (a[3] ? a[3] : levels);
            textures[k].block=block;
        }
        return hr;
    }
    if (m->type == IDirect3DDevice9 && m->slot == 65 && a[2]) {
        unsigned k = index_of(a[2]);
        if (objects[k].type != IDirect3DTexture9) return INVALID_CALL;
        v[2] = objects[k].ptr;
    }
    int surface=m->type==IDirect3DSurface9;
    if ((surface && m->slot==13) || (m->type==IDirect3DTexture9 && m->slot==19)) {
        unsigned pos=surface ? 1 : 2, level=surface ? 0 : a[1];
        if (!a[pos] || (a[pos+2]&~0x10u) || textures[i].staging) return INVALID_CALL;
        unsigned w,h,block=0;
        if (surface) {
            // D3DSURFACE_DESC contains eight 32-bit fields in both ABIs.
            uint32_t desc[8]={0};
            uint64_t args[9]={self,(uintptr_t)desc};
            uint32_t result=forward(self,12,2,args);
            if ((int32_t)result<0) return result;
            if (desc[0]==0x31545844) block=8;
            else if (desc[0]==0x33545844 || desc[0]==0x35545844) block=16;
            else if (desc[0]!=21 && desc[0]!=22) return INVALID_CALL;
            w=desc[6]; h=desc[7];
            if (!w || !h || w>8192 || h>8192) return INVALID_CALL;
        } else {
            if (level>=textures[i].levels) return INVALID_CALL;
            w=textures[i].width>>level;
            h=textures[i].height>>level;
            if (!w) w=1;
            if (!h) h=1;
            block=textures[i].block;
        }
        if (a[pos+1]) {
            const uint32_t *rect=(void *)(uintptr_t)a[pos+1];
            if (rect[0]>=rect[2] || rect[1]>=rect[3] || rect[2]>w || rect[3]>h)
                return INVALID_CALL;
            if (block && ((rect[0]|rect[1]|rect[2]|rect[3])&3)) return INVALID_CALL;
            w=rect[2]-rect[0];
            h=rect[3]-rect[1];
        }
        unsigned stride=block ? ((w+3)/4)*block : w*4;
        unsigned rows=block ? (h+3)/4 : h;
        uint8_t *staging = guest32_low(0x20000000, stride * rows);
        if (!staging) return 0x8007000e;
        struct { int pitch; uint8_t *pixels; } locked = {0};
        v[pos] = (uintptr_t)&locked;
        uint32_t hr = forward(self, m->slot, m->words, v);
        if ((int32_t)hr < 0) {
            guest32_unmap(staging, stride * rows);
            return hr;
        }
        if (!locked.pixels || locked.pitch < (int)stride) unsupported("invalid texture pitch");
        for (unsigned y = 0; y < rows; ++y)
            memcpy(staging + y * stride, locked.pixels + (size_t)y * locked.pitch, stride);
        textures[i].level=level; textures[i].stride=stride; textures[i].rows=rows;
        textures[i].staging = staging;
        textures[i].pixels = locked.pixels;
        textures[i].pitch = locked.pitch;
        textures[i].read_only = a[pos+2] & 0x10;
        uint32_t *out = (void *)(uintptr_t)a[pos];
        out[0] = stride;
        out[1] = (uintptr_t)staging;
        return hr;
    }
    if ((surface && m->slot==14) || (m->type==IDirect3DTexture9 && m->slot==20)) {
        if ((!surface && a[1]!=textures[i].level) || !textures[i].staging) return INVALID_CALL;
        unsigned stride = textures[i].stride, rows = textures[i].rows;
        if (!textures[i].read_only)
            for (unsigned y = 0; y < rows; ++y)
                memcpy(textures[i].pixels + (size_t)y * textures[i].pitch,
                       textures[i].staging + y * stride, stride);
        uint32_t hr = forward(self, m->slot, m->words, v);
        guest32_unmap(textures[i].staging, stride * rows);
        textures[i].staging = textures[i].pixels = NULL;
        return hr;
    }
    // Clear's float depth is argument six (on the stack in both ABIs).
    uint32_t result = forward(self, m->slot, m->words, v);
    if (m->type == IDirect3DDevice9 && m->slot == 17) {
        static int first;
        if ((int32_t)result>=0) {
            extern void guest32_gdi_after_present(void);
            guest32_gdi_after_present();
            if (first) return result;
            first=1;
            fprintf(stderr, "[i386] D3D9 first Present %08x\n", result);
        }
    }
    return result;
}
