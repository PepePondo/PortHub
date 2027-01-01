#define COBJMACROS
#include "window.h"
#include <d3d9.h>
#include "shaders.h"

static const D3DVERTEXELEMENT9 layout[]={
    {0,0,D3DDECLTYPE_FLOAT4,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0}, D3DDECL_END()
};
static const float points[][4]={{0,0.8f,0,1},{0.8f,-0.8f,0,1},{-0.8f,-0.8f,0,1}};
static const float tint[]={1,0.5f,0,1};

void start(void)
{
    HWND window=open_window();
    IDirect3D9 *api=Direct3DCreate9(D3D_SDK_VERSION);
    IDirect3DDevice9 *d;
    static D3DPRESENT_PARAMETERS pp;
    pp.Windowed=1;
    pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow=window;
    if (!api || FAILED(IDirect3D9_CreateDevice(api,0,D3DDEVTYPE_HAL,window,
        D3DCREATE_HARDWARE_VERTEXPROCESSING,&pp,&d))) ExitProcess(24);
    IDirect3DVertexShader9 *v;
    IDirect3DPixelShader9 *p;
    IDirect3DVertexDeclaration9 *decl;
    if (FAILED(IDirect3DDevice9_CreateVertexDeclaration(d,layout,&decl)) ||
        FAILED(IDirect3DDevice9_CreateVertexShader(d,(const DWORD *)vs9,&v)) ||
        FAILED(IDirect3DDevice9_CreatePixelShader(d,(const DWORD *)ps9,&p))) ExitProcess(25);
    if (FAILED(IDirect3DDevice9_SetVertexDeclaration(d,decl)) ||
        FAILED(IDirect3DDevice9_SetVertexShader(d,v)) ||
        FAILED(IDirect3DDevice9_SetPixelShader(d,p)) ||
        FAILED(IDirect3DDevice9_SetPixelShaderConstantF(d,0,tint,1))) ExitProcess(26);
    IDirect3DSurface9 *back,*target;
    IDirect3DTexture9 *color;
    D3DSURFACE_DESC desc;
    if (FAILED(IDirect3DDevice9_GetRenderTarget(d,0,&back)) ||
        FAILED(IDirect3DSurface9_GetDesc(back,&desc)) ||
        FAILED(IDirect3DDevice9_CreateTexture(d,desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,
            desc.Format,D3DPOOL_DEFAULT,&color,NULL)) ||
        FAILED(IDirect3DTexture9_GetSurfaceLevel(color,0,&target))) ExitProcess(27);
    for (unsigned i=0;i<180;++i) {
        if (!pump()) ExitProcess(30);
        if (FAILED(IDirect3DDevice9_SetRenderTarget(d,0,target)) ||
            FAILED(IDirect3DDevice9_Clear(d,0,NULL,D3DCLEAR_TARGET,0xff101020,1,0)) ||
            FAILED(IDirect3DDevice9_BeginScene(d)) ||
            FAILED(IDirect3DDevice9_DrawPrimitiveUP(d,D3DPT_TRIANGLELIST,1,points,sizeof points[0])) ||
            FAILED(IDirect3DDevice9_EndScene(d))) ExitProcess(28);
        if (!i) {
            IDirect3DSurface9 *read;
            D3DLOCKED_RECT lock;
            RECT center={desc.Width/2,desc.Height/2,desc.Width/2+1,desc.Height/2+1};
            if (FAILED(IDirect3DDevice9_CreateOffscreenPlainSurface(d,desc.Width,desc.Height,
                    desc.Format,D3DPOOL_SYSTEMMEM,&read,NULL)) ||
                FAILED(IDirect3DDevice9_GetRenderTargetData(d,target,read)) ||
                FAILED(IDirect3DSurface9_LockRect(read,&lock,&center,D3DLOCK_READONLY))) ExitProcess(31);
            DWORD rgb=*(DWORD *)lock.pBits & 0xffffff;
            if (FAILED(IDirect3DSurface9_UnlockRect(read)) ||
                (rgb!=0xff8000 && rgb!=0xff7f00)) ExitProcess(32);
            IDirect3DSurface9_Release(read);
        }
        if (FAILED(IDirect3DDevice9_SetRenderTarget(d,0,back)) ||
            FAILED(IDirect3DDevice9_StretchRect(d,target,NULL,back,NULL,D3DTEXF_NONE)) ||
            FAILED(IDirect3DDevice9_Present(d,NULL,NULL,NULL,NULL))) ExitProcess(29);
    }
    IDirect3DSurface9_Release(target);
    IDirect3DTexture9_Release(color);
    IDirect3DSurface9_Release(back);
    IDirect3DVertexDeclaration9_Release(decl);
    IDirect3DVertexShader9_Release(v);
    IDirect3DPixelShader9_Release(p);
    IDirect3DDevice9_Release(d);
    IDirect3D9_Release(api);
    ExitProcess(0);
}
