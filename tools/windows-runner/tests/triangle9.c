#define COBJMACROS
#include "window.h"
#include <initguid.h>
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
    HMONITOR output=IDirect3D9_GetAdapterMonitor(api,0);
    MONITORINFO info={.cbSize=sizeof info};
    if (!output || output!=MonitorFromWindow(w,MONITOR_DEFAULTTOPRIMARY) ||
        !GetMonitorInfoW(output,&info) || info.rcMonitor.right<=info.rcMonitor.left) ExitProcess(17);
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
    IDirect3DDevice9 *again=NULL;
    if (FAILED(IDirect3DDevice9_QueryInterface(d,&IID_IDirect3DDevice9,(void **)&again)) ||
        again!=d) ExitProcess(18);
    IDirect3DDevice9_Release(again);
    D3DDEVICE_CREATION_PARAMETERS params;
    if (FAILED(IDirect3DDevice9_GetCreationParameters(d,&params)) || params.hFocusWindow!=w) ExitProcess(13);
    RECT client;
    if (!GetClientRect(w,&client) || pp.BackBufferWidth!=(UINT)client.right ||
        pp.BackBufferHeight!=(UINT)client.bottom) ExitProcess(16);
    pp.BackBufferWidth=pp.BackBufferHeight=0;
    if (FAILED(IDirect3DDevice9_Reset(d,&pp))) ExitProcess(14);
    IDirect3DStateBlock9 *block;
    DWORD blend;
    if (FAILED(IDirect3DDevice9_SetRenderState(d,D3DRS_ALPHABLENDENABLE,FALSE)) ||
        FAILED(IDirect3DDevice9_CreateStateBlock(d,D3DSBT_ALL,&block)) ||
        FAILED(IDirect3DStateBlock9_Capture(block)) ||
        FAILED(IDirect3DDevice9_SetRenderState(d,D3DRS_ALPHABLENDENABLE,TRUE)) ||
        FAILED(IDirect3DStateBlock9_Apply(block)) ||
        FAILED(IDirect3DDevice9_GetRenderState(d,D3DRS_ALPHABLENDENABLE,&blend)) || blend) ExitProcess(19);
    IDirect3DStateBlock9_Release(block);
    D3DVIEWPORT9 viewport;
    if (FAILED(IDirect3DDevice9_GetViewport(d,&viewport)) || viewport.Width!=(UINT)client.right ||
        viewport.Height!=(UINT)client.bottom) ExitProcess(15);
#endif
#ifdef TEXTURED
    IDirect3DTexture9 *texture;
#ifdef COMPRESSED
    if (FAILED(IDirect3DDevice9_CreateTexture(d,8,8,0,0,D3DFMT_DXT1,D3DPOOL_MANAGED,&texture,NULL)) ||
        IDirect3DTexture9_GetLevelCount(texture)!=4) ExitProcess(20);
    for (unsigned level=0;level<4;level++) {
        D3DLOCKED_RECT lock;
        if (FAILED(IDirect3DTexture9_LockRect(texture,level,&lock,NULL,0))) ExitProcess(21);
        int blocks=level ? 1 : 2;
        for (int y=0;y<blocks;y++) {
            DWORD *row=(void *)((BYTE *)lock.pBits+y*lock.Pitch);
            for (int x=0;x<blocks;x++) {
                row[2*x]=(x^y) ? 0x07ff : 0xf81f;
                row[2*x+1]=0;
            }
        }
        if (FAILED(IDirect3DTexture9_UnlockRect(texture,level))) ExitProcess(22);
    }
    if (FAILED(IDirect3DDevice9_SetTexture(d,0,(IDirect3DBaseTexture9 *)texture))) ExitProcess(23);
#else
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
#endif
    IDirect3DBaseTexture9 *bound=NULL;
    if (FAILED(IDirect3DDevice9_GetTexture(d,0,&bound)) || bound!=(IDirect3DBaseTexture9 *)texture)
        ExitProcess(25);
    IDirect3DBaseTexture9_Release(bound);
    IDirect3DDevice9 *owner=NULL;
    if (FAILED(IDirect3DTexture9_GetDevice(texture,&owner)) || owner!=d) ExitProcess(24);
    IDirect3DDevice9_Release(owner);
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
#ifdef INDEXED
    IDirect3DVertexBuffer9 *vb;
    IDirect3DIndexBuffer9 *ib;
    void *dst;
    if (FAILED(IDirect3DDevice9_CreateVertexBuffer(d,sizeof vertices,0,fvf,D3DPOOL_MANAGED,&vb,NULL)) ||
        FAILED(IDirect3DDevice9_CreateIndexBuffer(d,6,0,D3DFMT_INDEX16,D3DPOOL_MANAGED,&ib,NULL))) ExitProcess(16);
    if (FAILED(IDirect3DVertexBuffer9_Lock(vb,0,0,&dst,0))) ExitProcess(17);
    for (unsigned i=0; i<sizeof vertices; ++i) ((BYTE *)dst)[i]=((const BYTE *)vertices)[i];
    if (FAILED(IDirect3DVertexBuffer9_Unlock(vb)) ||
        FAILED(IDirect3DIndexBuffer9_Lock(ib,0,6,&dst,0))) ExitProcess(18);
    for (unsigned i=0; i<3; ++i) ((WORD *)dst)[i]=i;
    if (FAILED(IDirect3DIndexBuffer9_Unlock(ib)) ||
        FAILED(IDirect3DDevice9_SetStreamSource(d,0,vb,0,sizeof vertices[0])) ||
        FAILED(IDirect3DDevice9_SetIndices(d,ib))) ExitProcess(19);
    IDirect3DVertexBuffer9 *stream=NULL;
    IDirect3DIndexBuffer9 *indices=NULL;
    UINT offset,stride;
    if (FAILED(IDirect3DDevice9_GetStreamSource(d,0,&stream,&offset,&stride)) ||
        stream!=vb || offset || stride!=sizeof vertices[0] ||
        FAILED(IDirect3DDevice9_GetIndices(d,&indices)) || indices!=ib) ExitProcess(26);
    IDirect3DVertexBuffer9_Release(stream);
    IDirect3DIndexBuffer9_Release(indices);
#endif
    for (unsigned i = 0; i < 300; ++i) {
        if (!pump()) ExitProcess(6);
        if (FAILED(IDirect3DDevice9_Clear(d, 0, NULL, D3DCLEAR_TARGET, 0xff101020, 1, 0)) ||
            FAILED(IDirect3DDevice9_BeginScene(d)) ||
#ifdef INDEXED
            FAILED(IDirect3DDevice9_DrawIndexedPrimitive(d,D3DPT_TRIANGLELIST,0,0,3,0,1)) ||
#else
            FAILED(IDirect3DDevice9_DrawPrimitiveUP(d, D3DPT_TRIANGLELIST, 1, vertices, sizeof vertices[0])) ||
#endif
            FAILED(IDirect3DDevice9_EndScene(d)) ||
            FAILED(IDirect3DDevice9_Present(d, NULL, NULL, NULL, NULL))) ExitProcess(7);
    }
#ifdef TEXTURED
    IDirect3DDevice9_SetTexture(d, 0, NULL);
    IDirect3DTexture9_Release(texture);
#endif
#ifdef INDEXED
    IDirect3DVertexBuffer9_Release(vb);
    IDirect3DIndexBuffer9_Release(ib);
#endif
    IDirect3DDevice9_Release(d);
    IDirect3D9_Release(api);
    ExitProcess(0);
}
