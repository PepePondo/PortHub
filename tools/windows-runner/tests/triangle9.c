#define COBJMACROS
#include "window.h"
#include <d3d9.h>

void start(void)
{
    HWND w = open_window();
    IDirect3D9 *api = Direct3DCreate9(D3D_SDK_VERSION);
    if (!api) ExitProcess(3);
    static D3DPRESENT_PARAMETERS pp;
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = w;
    IDirect3DDevice9 *d;
    if (FAILED(IDirect3D9_CreateDevice(api, 0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &d)))
        ExitProcess(4);
    static const struct { float x,y,z,w; DWORD color; } vertices[] = {
        {300,50,0,1,0xffff4040}, {550,380,0,1,0xff40ff40}, {50,380,0,1,0xff4040ff}
    };
    if (FAILED(IDirect3DDevice9_SetFVF(d, D3DFVF_XYZRHW | D3DFVF_DIFFUSE)) ||
        FAILED(IDirect3DDevice9_SetRenderState(d, D3DRS_LIGHTING, FALSE))) ExitProcess(5);
    for (unsigned i = 0; i < 300; ++i) {
        if (!pump()) ExitProcess(6);
        if (FAILED(IDirect3DDevice9_Clear(d, 0, NULL, D3DCLEAR_TARGET, 0xff101020, 1, 0)) ||
            FAILED(IDirect3DDevice9_BeginScene(d)) ||
            FAILED(IDirect3DDevice9_DrawPrimitiveUP(d, D3DPT_TRIANGLELIST, 1, vertices, sizeof vertices[0])) ||
            FAILED(IDirect3DDevice9_EndScene(d)) ||
            FAILED(IDirect3DDevice9_Present(d, NULL, NULL, NULL, NULL))) ExitProcess(7);
    }
    IDirect3DDevice9_Release(d);
    IDirect3D9_Release(api);
    ExitProcess(0);
}
