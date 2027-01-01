#define COBJMACROS
#include "window.h"
#include <d3d9.h>

void start(void)
{
    HWND w = open_window();
    IDirect3D9 *api = Direct3DCreate9(D3D_SDK_VERSION);
    if (!api) ExitProcess(3);
#ifdef PROBE_CAPS
    static struct { D3DADAPTER_IDENTIFIER9 id; DWORD guard; } check;
    check.guard = 0x12345678;
    if (!IDirect3D9_GetAdapterCount(api) ||
        FAILED(IDirect3D9_GetAdapterIdentifier(api,0,0,&check.id)) || check.guard != 0x12345678) ExitProcess(11);
    D3DDISPLAYMODE mode;
    static D3DCAPS9 caps;
    if (FAILED(IDirect3D9_GetAdapterDisplayMode(api,0,&mode)) ||
        FAILED(IDirect3D9_GetDeviceCaps(api,0,D3DDEVTYPE_HAL,&caps)) || !caps.MaxTextureWidth) ExitProcess(12);
#endif
    static D3DPRESENT_PARAMETERS pp;
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = w;
    IDirect3DDevice9 *d;
    if (FAILED(IDirect3D9_CreateDevice(api, 0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &d)))
        ExitProcess(4);
#ifdef PROBE_CAPS
    D3DDEVICE_CREATION_PARAMETERS params;
    if (FAILED(IDirect3DDevice9_GetCreationParameters(d,&params)) || params.hFocusWindow!=w) ExitProcess(13);
    if (FAILED(IDirect3DDevice9_Reset(d,&pp))) ExitProcess(14);
    D3DVIEWPORT9 viewport;
    if (FAILED(IDirect3DDevice9_GetViewport(d,&viewport)) || !viewport.Width || !viewport.Height) ExitProcess(15);
#endif
#ifdef TEXTURED
    IDirect3DTexture9 *texture;
    if (FAILED(IDirect3DDevice9_CreateTexture(d, 8, 8, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, NULL)))
        ExitProcess(8);
    D3DLOCKED_RECT lock;
    if (FAILED(IDirect3DTexture9_LockRect(texture, 0, &lock, NULL, 0))) ExitProcess(9);
    for (int y = 0; y < 8; ++y) {
        DWORD *row = (void *)((BYTE *)lock.pBits + y * lock.Pitch);
        for (int x = 0; x < 8; ++x) row[x] = (x ^ y) & 1 ? 0xff28b4cd : 0xff842e9a;
    }
    if (FAILED(IDirect3DTexture9_UnlockRect(texture, 0)) ||
        FAILED(IDirect3DDevice9_SetTexture(d, 0, (IDirect3DBaseTexture9 *)texture))) ExitProcess(10);
    static const struct { float x,y,z,w,u,v; } vertices[] = {
        {300,50,0,1,0.5f,0}, {550,380,0,1,1,1}, {50,380,0,1,0,1}
    };
    const DWORD fvf = D3DFVF_XYZRHW | D3DFVF_TEX1;
#else
    const DWORD fvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;
    static const struct { float x,y,z,w; DWORD color; } vertices[] = {
        {300,50,0,1,0xffff4040}, {550,380,0,1,0xff40ff40}, {50,380,0,1,0xff4040ff}
    };
#endif
    if (FAILED(IDirect3DDevice9_SetFVF(d, fvf)) ||
        FAILED(IDirect3DDevice9_SetRenderState(d, D3DRS_LIGHTING, FALSE))) ExitProcess(5);
    for (unsigned i = 0; i < 300; ++i) {
        if (!pump()) ExitProcess(6);
        if (FAILED(IDirect3DDevice9_Clear(d, 0, NULL, D3DCLEAR_TARGET, 0xff101020, 1, 0)) ||
            FAILED(IDirect3DDevice9_BeginScene(d)) ||
            FAILED(IDirect3DDevice9_DrawPrimitiveUP(d, D3DPT_TRIANGLELIST, 1, vertices, sizeof vertices[0])) ||
            FAILED(IDirect3DDevice9_EndScene(d)) ||
            FAILED(IDirect3DDevice9_Present(d, NULL, NULL, NULL, NULL))) ExitProcess(7);
    }
#ifdef TEXTURED
    IDirect3DDevice9_SetTexture(d, 0, NULL);
    IDirect3DTexture9_Release(texture);
#endif
    IDirect3DDevice9_Release(d);
    IDirect3D9_Release(api);
    ExitProcess(0);
}
