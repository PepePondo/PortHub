// Native x64 Windows test of the actual guest-to-DXVK argument converters.
// Substitute the Windows graphics runtime for the Box64 execution boundary.
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <d3d9.h>
#include "shaders.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>

extern uint32_t guest32_dx(const char *, const uint32_t *);
static IDirect3DDevice9 *device;
static IDirect3DTexture9 *texture;
static IDirect3DStateBlock9 *state;
static IDirect3DVertexBuffer9 *vb;
static IDirect3DIndexBuffer9 *ib;
void guest32_unmap(void *address, size_t size)
{
    (void)size;
    assert(VirtualFree(address, 0, MEM_RELEASE));
}
static uint8_t *arena;
static unsigned presents;
void guest32_gdi_after_present(void) { ++presents; }
static HWND window;
static int client_w=320, client_h=240;
void display_client_size(int *w,int *h) { *w=client_w; *h=client_h; }
#include "../src/dx32_layout.h"
#include "../src/monitor32.h"
uint32_t guest32_dx_stop(unsigned slot) { return 0x10000+slot; }
uint32_t guest32_gate(const char *name) { (void)name; return 1; }
void *guest32_low(uint32_t hint, size_t size)
{
    return VirtualAlloc((void *)(uintptr_t)hint, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

void *dxvk32_export(const char *name)
{
    assert(!strcmp(name, "Direct3DCreate9"));
    return (void *)Direct3DCreate9;
}

uint64_t bx_call(void *fn, int n, ...)
{
    uint64_t v[9] = {0};
    assert(n <= 9);
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n; ++i) v[i] = va_arg(ap, uint64_t);
    va_end(ap);
    if (fn == (void *)Direct3DCreate9) return (uintptr_t)Direct3DCreate9(v[0]);
    IUnknown *object=(void *)v[0];
    if (fn==(void *)object->lpVtbl->AddRef) return object->lpVtbl->AddRef(object);
    if (!device) {
        IDirect3D9 *api = (void *)v[0];
        if (fn == (void *)api->lpVtbl->GetAdapterCount) return IDirect3D9_GetAdapterCount(api);
        if (fn == (void *)api->lpVtbl->GetAdapterMonitor)
            return v[1] ? 0 : UINT64_C(0x1234567800000000);
        if (fn == (void *)api->lpVtbl->GetAdapterIdentifier)
            return IDirect3D9_GetAdapterIdentifier(api,v[1],v[2],(void *)v[3]);
        if (fn == (void *)api->lpVtbl->GetDeviceCaps)
            return IDirect3D9_GetDeviceCaps(api,v[1],v[2],(void *)v[3]);
    }
    if (n == 7 && !device) {
        IDirect3D9 *api = (void *)v[0];
        assert(fn == (void *)api->lpVtbl->CreateDevice);
        D3DPRESENT_PARAMETERS *params=(void *)v[5];
        assert(params->BackBufferWidth==320 && params->BackBufferHeight==240);
        HRESULT result = IDirect3D9_CreateDevice(api, v[1], v[2], (HWND)v[3], v[4],
            (void *)v[5], (void *)v[6]);
        device = *(IDirect3DDevice9 **)v[6];
        return result;
    }
    if (device && fn == (void *)device->lpVtbl->Clear) {
        float depth;
        memcpy(&depth, &v[5], 4);
        return IDirect3DDevice9_Clear(device, v[1], (void *)v[2], v[3], v[4], depth, v[6]);
    }
    if (state && v[0]==(uintptr_t)state) {
        if (fn==(void *)state->lpVtbl->Capture) return IDirect3DStateBlock9_Capture(state);
        if (fn==(void *)state->lpVtbl->Apply) return IDirect3DStateBlock9_Apply(state);
        if (fn==(void *)state->lpVtbl->GetDevice) return IDirect3DStateBlock9_GetDevice(state,(void *)v[1]);
        assert(fn==(void *)state->lpVtbl->Release);
        return IDirect3DStateBlock9_Release(state);
    }
    if (texture && v[0] == (uintptr_t)texture) {
        if (fn == (void *)texture->lpVtbl->GetDevice)
            return IDirect3DTexture9_GetDevice(texture,(void *)v[1]);
        if (fn == (void *)texture->lpVtbl->GetSurfaceLevel)
            return IDirect3DTexture9_GetSurfaceLevel(texture,v[1],(void *)v[2]);
        if (fn == (void *)texture->lpVtbl->GetLevelDesc)
            return IDirect3DTexture9_GetLevelDesc(texture,v[1],(void *)v[2]);
        if (fn == (void *)texture->lpVtbl->GetLevelCount) return IDirect3DTexture9_GetLevelCount(texture);
        if (fn == (void *)texture->lpVtbl->LockRect)
            return IDirect3DTexture9_LockRect(texture,v[1],(void *)v[2],(void *)v[3],v[4]);
        if (fn == (void *)texture->lpVtbl->UnlockRect)
            return IDirect3DTexture9_UnlockRect(texture,v[1]);
        assert(fn == (void *)texture->lpVtbl->Release);
        return IDirect3DTexture9_Release(texture);
    }
    if (vb && v[0] == (uintptr_t)vb) {
        if (fn == (void *)vb->lpVtbl->GetDesc) return IDirect3DVertexBuffer9_GetDesc(vb,(void *)v[1]);
        if (fn == (void *)vb->lpVtbl->Lock)
            return IDirect3DVertexBuffer9_Lock(vb,v[1],v[2],(void *)v[3],v[4]);
        if (fn == (void *)vb->lpVtbl->Unlock) return IDirect3DVertexBuffer9_Unlock(vb);
        assert(fn == (void *)vb->lpVtbl->Release);
        return IDirect3DVertexBuffer9_Release(vb);
    }
    if (ib && v[0] == (uintptr_t)ib) {
        if (fn == (void *)ib->lpVtbl->GetDesc) return IDirect3DIndexBuffer9_GetDesc(ib,(void *)v[1]);
        if (fn == (void *)ib->lpVtbl->Lock)
            return IDirect3DIndexBuffer9_Lock(ib,v[1],v[2],(void *)v[3],v[4]);
        if (fn == (void *)ib->lpVtbl->Unlock) return IDirect3DIndexBuffer9_Unlock(ib);
        assert(fn == (void *)ib->lpVtbl->Release);
        return IDirect3DIndexBuffer9_Release(ib);
    }
    if (n == 1 && !device) {
        IDirect3D9 *api = (void *)v[0];
        assert(fn == (void *)api->lpVtbl->Release);
        return IDirect3D9_Release(api);
    }
    if (device && v[0]!=(uintptr_t)device) {
        IUnknown *obj=(void *)v[0];
        if (fn==(void *)obj->lpVtbl->Release) return obj->lpVtbl->Release(obj);
        IDirect3DSurface9 *surface=(void *)v[0];
        if (fn==(void *)surface->lpVtbl->LockRect)
            return IDirect3DSurface9_LockRect(surface,(void *)v[1],(void *)v[2],v[3]);
        if (fn==(void *)surface->lpVtbl->UnlockRect)
            return IDirect3DSurface9_UnlockRect(surface);
        assert(fn==(void *)surface->lpVtbl->GetDesc);
        return IDirect3DSurface9_GetDesc(surface,(void *)v[1]);
    }
    assert(device && v[0] == (uintptr_t)device);
#define IS(method) (fn == (void *)device->lpVtbl->method)
    if (IS(CreateVertexShader)) return IDirect3DDevice9_CreateVertexShader(device,(void *)v[1],(void *)v[2]);
    if (IS(CreatePixelShader)) return IDirect3DDevice9_CreatePixelShader(device,(void *)v[1],(void *)v[2]);
    if (IS(CreateVertexDeclaration)) return IDirect3DDevice9_CreateVertexDeclaration(device,(void *)v[1],(void *)v[2]);
    if (IS(SetVertexDeclaration)) return IDirect3DDevice9_SetVertexDeclaration(device,(void *)v[1]);
    if (IS(SetVertexShader)) return IDirect3DDevice9_SetVertexShader(device,(void *)v[1]);
    if (IS(SetPixelShader)) return IDirect3DDevice9_SetPixelShader(device,(void *)v[1]);
    if (IS(SetPixelShaderConstantF)) return IDirect3DDevice9_SetPixelShaderConstantF(device,v[1],(void *)v[2],v[3]);
    if (IS(GetRenderTarget)) return IDirect3DDevice9_GetRenderTarget(device,v[1],(void *)v[2]);
    if (IS(SetRenderTarget)) return IDirect3DDevice9_SetRenderTarget(device,v[1],(void *)v[2]);
    if (IS(CreateRenderTarget)) return IDirect3DDevice9_CreateRenderTarget(device,v[1],v[2],v[3],v[4],v[5],v[6],(void *)v[7],NULL);
    if (IS(CreateOffscreenPlainSurface))
        return IDirect3DDevice9_CreateOffscreenPlainSurface(device,v[1],v[2],v[3],v[4],(void *)v[5],NULL);
    if (IS(GetRenderTargetData))
        return IDirect3DDevice9_GetRenderTargetData(device,(void *)v[1],(void *)v[2]);
    if (IS(StretchRect)) return IDirect3DDevice9_StretchRect(device,(void *)v[1],NULL,(void *)v[3],NULL,v[5]);
    if (IS(GetCreationParameters)) return IDirect3DDevice9_GetCreationParameters(device,(void *)v[1]);
    if (IS(GetViewport)) return IDirect3DDevice9_GetViewport(device,(void *)v[1]);
    if (IS(Reset)) {
        D3DPRESENT_PARAMETERS *params=(void *)v[1];
        assert(params->BackBufferWidth==320 && params->BackBufferHeight==240);
        return IDirect3DDevice9_Reset(device,params);
    }
    if (IS(CreateVertexBuffer)) {
        HRESULT hr=IDirect3DDevice9_CreateVertexBuffer(device,v[1],v[2],v[3],v[4],(void *)v[5],NULL);
        vb=*(IDirect3DVertexBuffer9 **)v[5];
        return hr;
    }
    if (IS(CreateIndexBuffer)) {
        HRESULT hr=IDirect3DDevice9_CreateIndexBuffer(device,v[1],v[2],v[3],v[4],(void *)v[5],NULL);
        ib=*(IDirect3DIndexBuffer9 **)v[5];
        return hr;
    }
    if (IS(GetTexture)) return IDirect3DDevice9_GetTexture(device,v[1],(void *)v[2]);
    if (IS(GetIndices)) return IDirect3DDevice9_GetIndices(device,(void *)v[1]);
    if (IS(GetStreamSource)) return IDirect3DDevice9_GetStreamSource(device,v[1],(void *)v[2],(void *)v[3],(void *)v[4]);
    if (IS(SetStreamSource)) return IDirect3DDevice9_SetStreamSource(device,v[1],(void *)v[2],v[3],v[4]);
    if (IS(SetIndices)) return IDirect3DDevice9_SetIndices(device,(void *)v[1]);
    if (IS(DrawIndexedPrimitive)) return IDirect3DDevice9_DrawIndexedPrimitive(device,v[1],v[2],v[3],v[4],v[5],v[6]);
    if (IS(CreateTexture)) {
        HRESULT hr = IDirect3DDevice9_CreateTexture(device,v[1],v[2],v[3],v[4],v[5],v[6],(void *)v[7],NULL);
        texture = *(IDirect3DTexture9 **)v[7];
        return hr;
    }
    if (IS(SetTexture)) return IDirect3DDevice9_SetTexture(device,v[1],(void *)v[2]);
    if (IS(SetFVF)) return IDirect3DDevice9_SetFVF(device,v[1]);
    if (IS(GetRenderState)) return IDirect3DDevice9_GetRenderState(device,v[1],(void *)v[2]);
    if (IS(BeginStateBlock)) return IDirect3DDevice9_BeginStateBlock(device);
    if (IS(CreateStateBlock) || IS(EndStateBlock)) {
        IDirect3DStateBlock9 **out=(void *)v[n-1];
        HRESULT result=IS(CreateStateBlock) ? IDirect3DDevice9_CreateStateBlock(device,v[1],out) :
            IDirect3DDevice9_EndStateBlock(device,out);
        if (SUCCEEDED(result)) state=*out;
        return result;
    }
    if (IS(SetRenderState)) return IDirect3DDevice9_SetRenderState(device,v[1],v[2]);
    if (IS(BeginScene)) return IDirect3DDevice9_BeginScene(device);
    if (IS(EndScene)) return IDirect3DDevice9_EndScene(device);
    if (IS(DrawPrimitiveUP)) return IDirect3DDevice9_DrawPrimitiveUP(device,v[1],v[2],(void *)v[3],v[4]);
    if (IS(Present)) return IDirect3DDevice9_Present(device,(void *)v[1],(void *)v[2],(HWND)v[3],(void *)v[4]);
    assert(IS(Release));
    return IDirect3DDevice9_Release(device);
}

static DWORD pixel(IDirect3DSurface9 *surface, unsigned x, unsigned y)
{
    D3DLOCKED_RECT lock;
    assert(SUCCEEDED(IDirect3DSurface9_LockRect(surface, &lock, NULL, D3DLOCK_READONLY)));
    DWORD color = ((DWORD *)((BYTE *)lock.pBits + y * lock.Pitch))[x];
    assert(SUCCEEDED(IDirect3DSurface9_UnlockRect(surface)));
    return color & 0xffffff;
}

#define CALL(name, ...) guest32_dx(name, (const uint32_t[]){__VA_ARGS__})
#define DRAW(name, ...) CALL("IDirect3DDevice9." #name, __VA_ARGS__)
int main(void)
{
    window = CreateWindowW(L"STATIC",L"Test",WS_POPUP,0,0,320,240,NULL,NULL,GetModuleHandle(NULL),NULL);
    assert(window && (uintptr_t)window <= UINT32_MAX);
    arena = guest32_low(0x34000000, 4096);
    assert(arena);
    uint32_t api = CALL("Direct3DCreate9", D3D_SDK_VERSION);
    assert(api);
    assert(!strcmp(guest32_dx_interface(api),"IDirect3D9"));
    assert(!strcmp(guest32_dx_interface(api+1),"D3D9"));
    uint32_t *slots=(void *)(uintptr_t)*(uint32_t *)(uintptr_t)api;
    assert(slots[3]==guest32_dx_stop(3) && slots[4]==1);
    assert(slots[0]==1 && slots[0]!=slots[3] && slots[127]==guest32_dx_stop(127));
    uint32_t *pp = (void *)arena;
    pp[0] = 0; pp[1] = 0; pp[2] = D3DFMT_X8R8G8B8; pp[3] = 1;
    pp[6] = D3DSWAPEFFECT_DISCARD; pp[7] = (uintptr_t)window; pp[8] = 1;
    uint32_t base = (uintptr_t)arena;
    assert(CALL("IDirect3D9.GetAdapterCount",api)>0);
    uint32_t primary=CALL("IDirect3D9.GetAdapterMonitor",api,0);
    assert(primary==PRIMARY_MONITOR32 && !CALL("IDirect3D9.GetAdapterMonitor",api,1));
    struct { MONITORINFOEXW info; DWORD guard; } wide={0};
    wide.guard=0x11223344;
    wide.info.cbSize=sizeof wide.info;
    assert(monitor_info32(primary,&wide.info,1,640,480));
    assert(wide.guard==0x11223344 && wide.info.rcMonitor.right==640 &&
        wide.info.rcWork.bottom==480 && wide.info.dwFlags==MONITORINFOF_PRIMARY &&
        !wcscmp(wide.info.szDevice,L"\\\\.\\DISPLAY1"));
    MONITORINFOEXA narrow={0};
    narrow.cbSize=sizeof narrow;
    assert(monitor_info32(primary,&narrow,0,1280,720));
    assert(!strcmp(narrow.szDevice,"\\\\.\\DISPLAY1") && narrow.rcMonitor.right==1280);
    narrow.cbSize=sizeof(MONITORINFO);
    narrow.szDevice[0]='!';
    assert(monitor_info32(primary,&narrow,0,320,240) && narrow.szDevice[0]=='!');
    assert(!monitor_info32(0,&narrow,0,320,240));
    pp[256+275]=0x135790ff;
    assert(!CALL("IDirect3D9.GetAdapterIdentifier",api,0,0,base+1024));
    assert(pp[256+275]==0x135790ff && arena[1024]);
    assert(!CALL("IDirect3D9.GetDeviceCaps",api,0,D3DDEVTYPE_HAL,base+512));
    assert(((D3DCAPS9 *)(arena+512))->MaxTextureWidth>0);
    assert(!CALL("IDirect3D9.CreateDevice",api,0,D3DDEVTYPE_HAL,pp[7],
                 D3DCREATE_HARDWARE_VERTEXPROCESSING,base,base+64));
    uint32_t d = pp[16];
    assert(device && d);
    pp[24]=0xbad0cafe;
    assert(!DRAW(GetCreationParameters,d,base+80));
    assert(pp[22]==pp[7] && pp[23]==D3DCREATE_HARDWARE_VERTEXPROCESSING && pp[24]==0xbad0cafe);
    assert(pp[0]==320 && pp[1]==240);
    client_w=640; pp[0]=320; pp[1]=0;
    assert(!DRAW(Reset,d,base));
    client_w=320; client_h=480; pp[0]=0; pp[1]=240;
    assert(!DRAW(Reset,d,base));
    assert(!DRAW(GetViewport,d,base+256));
    assert(pp[66]==320 && pp[67]==240);
    pp[301]=0xbeef1234;
    for (int record=0;record<2;record++) {
        assert(!DRAW(SetRenderState,d,D3DRS_ALPHABLENDENABLE,FALSE));
        if (record) {
            assert(!DRAW(BeginStateBlock,d));
            assert(!DRAW(SetRenderState,d,D3DRS_ALPHABLENDENABLE,TRUE));
            assert(!DRAW(EndStateBlock,d,base+1200));
        } else {
            assert(!DRAW(CreateStateBlock,d,D3DSBT_ALL,base+1200));
            assert(!DRAW(SetRenderState,d,D3DRS_ALPHABLENDENABLE,TRUE));
            assert(!CALL("IDirect3DStateBlock9.Capture",pp[300]));
        }
        assert(pp[300] && pp[301]==0xbeef1234);
        assert(!CALL("IDirect3DStateBlock9.GetDevice",pp[300],base+1208));
        assert(pp[302]==d);
        CALL("Release",pp[302]);
        assert(!DRAW(SetRenderState,d,D3DRS_ALPHABLENDENABLE,FALSE));
        assert(!CALL("IDirect3DStateBlock9.Apply",pp[300]));
        assert(!DRAW(GetRenderState,d,D3DRS_ALPHABLENDENABLE,base+1208) && pp[302]==TRUE);
        CALL("Release",pp[300]);
        state=NULL;
    }
    assert(!DRAW(SetRenderState,d,D3DRS_ALPHABLENDENABLE,FALSE));
    puts("D3D9 captured and recorded state blocks passed");
    const struct { float x,y,z,w; DWORD color; } vertices[] = {
        {160,20,0,1,0xffff4040},{300,220,0,1,0xff40ff40},{20,220,0,1,0xff4040ff}
    };
    memcpy(arena + 128, vertices, sizeof vertices);
    assert(!DRAW(SetFVF,d,D3DFVF_XYZRHW | D3DFVF_DIFFUSE));
    assert(!DRAW(SetRenderState,d,D3DRS_LIGHTING,FALSE));
    assert(!DRAW(Clear,d,0,0,D3DCLEAR_TARGET,0xff101020,0x3f800000,0));
    assert(!DRAW(BeginScene,d));
    assert(!DRAW(DrawPrimitiveUP,d,D3DPT_TRIANGLELIST,1,base+128,sizeof vertices[0]));
    assert(!DRAW(EndScene,d));
    IDirect3DSurface9 *back, *read;
    assert(!IDirect3DDevice9_GetRenderTarget(device, 0, &back));
    assert(!IDirect3DDevice9_CreateOffscreenPlainSurface(device,320,240,D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,&read,NULL));
    assert(!IDirect3DDevice9_GetRenderTargetData(device,back,read));
    DWORD corner = pixel(read,0,0), center = pixel(read,160,120);
    printf("D3D9 background %06lx center %06lx\n",corner,center);
    assert(corner == 0x101020 && center != corner && center != 0);
    assert(!DRAW(CreateTexture,d,2,2,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,base+68,0));
    uint32_t tex = pp[17];
    pp[301]=0xbad0cafe;
    const GUID *requests[]={&IID_IDirect3DTexture9,&IID_IDirect3DBaseTexture9,&IID_IDirect3DResource9};
    for (unsigned k=0;k<3;k++) {
        memcpy(arena+1240,requests[k],16);
        assert(!CALL("QueryInterface",tex,base+1240,base+1200));
        assert(pp[300]==tex && pp[301]==0xbad0cafe);
        CALL("Release",pp[300]);
    }
    memcpy(arena+1240,&IID_IDirect3DDevice9,16);
    assert(CALL("QueryInterface",tex,base+1240,base+1200)==(uint32_t)E_NOINTERFACE);
    assert(!pp[300] && pp[301]==0xbad0cafe);
    assert(!CALL("IDirect3DTexture9.GetDevice",tex,base+1200));
    assert(pp[300]==d && pp[301]==0xbad0cafe);
    CALL("Release",pp[300]);
    assert(tex && !CALL("IDirect3DTexture9.LockRect", tex,0,base+72,0,0));
    assert(pp[18] == 8 && pp[19]);
    uint32_t *pixels = (void *)(uintptr_t)pp[19];
    for (unsigned i = 0; i < 4; ++i) pixels[i] = 0xff28b4cd;
    assert(!CALL("IDirect3DTexture9.UnlockRect",tex,0));
    *(RECT *)(arena+900)=(RECT){1,0,2,2};
    assert(!CALL("IDirect3DTexture9.LockRect",tex,0,base+72,base+900,D3DLOCK_READONLY));
    assert(pp[18]==4 && ((DWORD *)(uintptr_t)pp[19])[1]==0xff28b4cd);
    assert(!CALL("IDirect3DTexture9.UnlockRect",tex,0));
    assert(!DRAW(SetTexture,d,0,tex));
    const struct { float x,y,z,w,u,v; } textured[] = {
        {160,20,0,1,0,0},{300,220,0,1,1,1},{20,220,0,1,0,1}
    };
    memcpy(arena+128, textured, sizeof textured);
    assert(!DRAW(SetFVF,d,D3DFVF_XYZRHW | D3DFVF_TEX1));
    assert(!DRAW(BeginScene,d));
    assert(!DRAW(DrawPrimitiveUP,d,D3DPT_TRIANGLELIST,1,base+128,sizeof textured[0]));
    assert(!DRAW(EndScene,d));
    assert(!IDirect3DDevice9_GetRenderTargetData(device,back,read));
    center = pixel(read,160,120);
    printf("D3D9 textured center %06lx\n",center);
    assert(center == 0x28b4cd && pixel(read,0,0) == corner);
    assert(!DRAW(CreateVertexBuffer,d,sizeof textured,0,D3DFVF_XYZRHW | D3DFVF_TEX1,D3DPOOL_MANAGED,base+320,0));
    assert(!DRAW(CreateIndexBuffer,d,6,0,D3DFMT_INDEX16,D3DPOOL_MANAGED,base+324,0));
    uint32_t vertex=pp[80], index=pp[81];
    assert(CALL("IDirect3DVertexBuffer9.Lock",vertex,1,sizeof textured,base+328,0)==(uint32_t)D3DERR_INVALIDCALL);
    assert(!CALL("IDirect3DVertexBuffer9.Lock",vertex,0,0,base+328,0));
    memcpy((void *)(uintptr_t)pp[82],textured,sizeof textured);
    assert(!CALL("IDirect3DVertexBuffer9.Unlock",vertex));
    assert(!CALL("IDirect3DIndexBuffer9.Lock",index,0,6,base+328,0));
    uint16_t indices[]={0,1,2};
    memcpy((void *)(uintptr_t)pp[82],indices,sizeof indices);
    assert(!CALL("IDirect3DIndexBuffer9.Unlock",index));
    assert(!DRAW(SetStreamSource,d,0,vertex,0,sizeof textured[0]));
    assert(!DRAW(SetIndices,d,index));
    pp[301]=0xacc0ffee;
    assert(!DRAW(GetTexture,d,0,base+1200) && pp[300]==tex && pp[301]==0xacc0ffee);
    CALL("Release",pp[300]);
    assert(!DRAW(GetIndices,d,base+1200) && pp[300]==index && pp[301]==0xacc0ffee);
    CALL("Release",pp[300]);
    assert(!DRAW(GetStreamSource,d,0,base+1200,base+1208,base+1212));
    assert(pp[300]==vertex && pp[301]==0xacc0ffee && !pp[302] && pp[303]==sizeof textured[0]);
    CALL("Release",pp[300]);
    // Keep independent native references and reacquire in reverse order.
    // This forces reuse of proxy slots with different resource metadata.
    IDirect3DTexture9_AddRef(texture);
    IDirect3DVertexBuffer9_AddRef(vb);
    IDirect3DIndexBuffer9_AddRef(ib);
    CALL("Release",tex);
    CALL("Release",vertex);
    CALL("Release",index);
    assert(!DRAW(GetIndices,d,base+1200) && pp[300]);
    index=pp[300];
    assert(!DRAW(GetStreamSource,d,0,base+1200,base+1208,base+1212) && pp[300]);
    vertex=pp[300];
    assert(!DRAW(GetTexture,d,0,base+1200) && pp[300]);
    tex=pp[300];
    IDirect3DTexture9_Release(texture);
    IDirect3DVertexBuffer9_Release(vb);
    IDirect3DIndexBuffer9_Release(ib);
    assert(!CALL("IDirect3DTexture9.LockRect",tex,0,base+72,0,D3DLOCK_READONLY));
    assert(pp[18]==8 && *(DWORD *)(uintptr_t)pp[19]==0xff28b4cd);
    assert(!CALL("IDirect3DTexture9.UnlockRect",tex,0));
    assert(!CALL("IDirect3DIndexBuffer9.Lock",index,0,0,base+328,D3DLOCK_READONLY));
    assert(!memcmp((void *)(uintptr_t)pp[82],indices,6));
    assert(!CALL("IDirect3DIndexBuffer9.Unlock",index));
    assert(!CALL("IDirect3DVertexBuffer9.Lock",vertex,0,0,base+328,D3DLOCK_READONLY));
    assert(!memcmp((void *)(uintptr_t)pp[82],textured,sizeof textured));
    assert(!CALL("IDirect3DVertexBuffer9.Unlock",vertex));
    puts("D3D9 reacquired resource locks passed");
    assert(!DRAW(Clear,d,0,0,D3DCLEAR_TARGET,0xff101020,0x3f800000,0));
    assert(!DRAW(BeginScene,d));
    assert(!DRAW(DrawIndexedPrimitive,d,D3DPT_TRIANGLELIST,0,0,3,0,1));
    assert(!DRAW(EndScene,d));
    assert(!IDirect3DDevice9_GetRenderTargetData(device,back,read));
    assert(pixel(read,160,120)==0x28b4cd && pixel(read,0,0)==corner);
    puts("D3D9 indexed texture passed");
    assert(!DRAW(SetStreamSource,d,0,0,0,0));
    assert(!DRAW(SetIndices,d,0));
    CALL("Release",index);
    CALL("Release",vertex);
    assert(!DRAW(SetTexture,d,0,0));
    assert(!DRAW(GetTexture,d,0,base+1200) && !pp[300]);
    assert(!DRAW(GetIndices,d,base+1200) && !pp[300]);
    CALL("Release",tex);
    texture = NULL;
    for (int kind=0;kind<3;kind++) {
        unsigned format=kind==0 ? D3DFMT_DXT1 : kind==1 ? D3DFMT_DXT3 : D3DFMT_DXT5;
        assert(!DRAW(CreateTexture,d,8,8,0,0,format,D3DPOOL_MANAGED,base+68,0));
        tex=pp[17];
        assert(CALL("IDirect3DTexture9.GetLevelCount",tex)==4);
        for (unsigned level=0;level<4;level++) {
            assert(!CALL("IDirect3DTexture9.LockRect",tex,level,base+72,0,0));
            unsigned pitch=(level ? 1 : 2)*(kind ? 16 : 8);
            assert(pp[18]==pitch);
            memset((void *)(uintptr_t)pp[19],level+31,pitch*(level ? 1 : 2));
            assert(CALL("IDirect3DTexture9.UnlockRect",tex,level+1)==(uint32_t)D3DERR_INVALIDCALL);
            assert(!CALL("IDirect3DTexture9.UnlockRect",tex,level));
            assert(!CALL("IDirect3DTexture9.LockRect",tex,level,base+72,0,D3DLOCK_READONLY));
            assert(*(BYTE *)(uintptr_t)pp[19]==level+31);
            assert(!CALL("IDirect3DTexture9.UnlockRect",tex,level));
        }
        CALL("Release",tex);
        texture=NULL;
    }
    puts("D3D9 DXT1/3/5 four-level round trips passed");
    vb=NULL;
    ib=NULL;
    static const D3DVERTEXELEMENT9 layout[]={
        {0,0,D3DDECLTYPE_FLOAT4,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},D3DDECL_END()
    };
    const float points[][4]={{0,0.8f,0,1},{0.8f,-0.8f,0,1},{-0.8f,-0.8f,0,1}};
    const float tint[]={1,0.5f,0,1};
    assert(sizeof vs9<1024 && sizeof ps9<1024);
    memcpy(arena+2048,vs9,sizeof vs9);
    memcpy(arena+3072,ps9,sizeof ps9);
    memcpy(arena+512,layout,sizeof layout);
    memcpy(arena+640,points,sizeof points);
    memcpy(arena+768,tint,sizeof tint);
    pp[105]=0xabcdef01;
    assert(!DRAW(CreateVertexDeclaration,d,base+512,base+400));
    assert(!DRAW(CreateVertexShader,d,base+2048,base+404));
    assert(!DRAW(CreatePixelShader,d,base+3072,base+408));
    assert(!DRAW(SetVertexDeclaration,d,pp[100]));
    assert(!DRAW(SetVertexShader,d,pp[101]));
    assert(!DRAW(SetPixelShader,d,pp[102]));
    assert(!DRAW(SetPixelShaderConstantF,d,0,base+768,1));
    assert(!DRAW(GetRenderTarget,d,0,base+412));
    assert(!CALL("IDirect3DSurface9.GetDesc",pp[103],base+800));
    D3DSURFACE_DESC *desc=(void *)(arena+800);
    assert(desc->Width==320 && desc->Height==240);
    assert(!DRAW(CreateRenderTarget,d,320,240,desc->Format,0,0,FALSE,base+416,0));
    assert(pp[105]==0xabcdef01);
    assert(!DRAW(SetRenderTarget,d,0,pp[104]));
    assert(!DRAW(Clear,d,0,0,D3DCLEAR_TARGET,0xff101020,0x3f800000,0));
    assert(!DRAW(BeginScene,d));
    assert(!DRAW(DrawPrimitiveUP,d,D3DPT_TRIANGLELIST,1,base+640,16));
    assert(!DRAW(EndScene,d));
    assert(!DRAW(SetRenderTarget,d,0,pp[103]));
    assert(!DRAW(StretchRect,d,pp[104],0,pp[103],0,D3DTEXF_NONE));
    assert(!IDirect3DDevice9_GetRenderTargetData(device,back,read));
    center=pixel(read,160,120);
    printf("D3D9 shader target center %06lx\n",center);
    assert((center==0xff8000 || center==0xff7f00) && pixel(read,0,0)==corner);
    assert(!DRAW(CreateOffscreenPlainSurface,d,320,240,desc->Format,D3DPOOL_SYSTEMMEM,base+424,0));
    uint32_t image=pp[106];
    assert(!DRAW(GetRenderTargetData,d,pp[103],image));
    RECT *region=(void *)(arena+900);
    *region=(RECT){160,120,163,122};
    pp[110]=0xcafe1234;
    assert(!CALL("IDirect3DSurface9.LockRect",image,base+432,base+900,0));
    assert(pp[108]==12 && pp[110]==0xcafe1234);
    DWORD *bits=(void *)(uintptr_t)pp[109];
    assert((bits[0]&0xffffff)==center);
    bits[3]=0xff123456;
    assert(CALL("IDirect3DSurface9.LockRect",image,base+432,0,0)==(uint32_t)D3DERR_INVALIDCALL);
    assert(!CALL("IDirect3DSurface9.UnlockRect",image));
    assert(!CALL("IDirect3DSurface9.LockRect",image,base+432,0,D3DLOCK_READONLY));
    bits=(void *)(uintptr_t)pp[109];
    assert(bits[121*320+160]==0xff123456 && (bits[0]&0xffffff)==corner);
    assert(!CALL("IDirect3DSurface9.UnlockRect",image));
    region->right=321;
    assert(CALL("IDirect3DSurface9.LockRect",image,base+432,base+900,0)==(uint32_t)D3DERR_INVALIDCALL);
    assert(!strcmp(guest32_dx_interface(image),"IDirect3DSurface9"));
    CALL("Release",image);
    assert(!strcmp(guest32_dx_interface(image),"D3D9"));
    puts("D3D9 surface readback and partial write passed");
    assert(!DRAW(CreateTexture,d,320,240,1,D3DUSAGE_RENDERTARGET,desc->Format,D3DPOOL_DEFAULT,base+424,0));
    tex=pp[106];
    assert(CALL("IDirect3DTexture9.LockRect",tex,0,base+432,0,0)==(uint32_t)D3DERR_INVALIDCALL);
    assert(!CALL("IDirect3DTexture9.GetSurfaceLevel",tex,0,base+428));
    uint32_t target=pp[107];
    assert(!DRAW(SetRenderTarget,d,0,target));
    assert(!DRAW(Clear,d,0,0,D3DCLEAR_TARGET,0xff23945a,0x3f800000,0));
    assert(!DRAW(SetRenderTarget,d,0,pp[103]));
    assert(!DRAW(StretchRect,d,target,0,pp[103],0,D3DTEXF_NONE));
    assert(!IDirect3DDevice9_GetRenderTargetData(device,back,read));
    assert(pixel(read,160,120)==0x23945a);
    CALL("Release",target);
    CALL("Release",tex);
    texture=NULL;
    puts("D3D9 render-to-texture readback passed");
    for (int k=100;k<=104;k++) CALL("Release",pp[k]);
    IDirect3DSurface9_Release(read);
    IDirect3DSurface9_Release(back);
    assert((int32_t)DRAW(Present,d,0,0,0,0) >= 0);
    assert(presents==1);
    assert((int32_t)DRAW(Present,d,0,0,0,0) >= 0 && presents==2);
    CALL("Release",d);
    device = NULL;
    CALL("Release",api);
    DestroyWindow(window);
    return 0;
}
