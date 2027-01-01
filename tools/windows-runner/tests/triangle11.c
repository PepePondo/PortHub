#define COBJMACROS
#include "window.h"
#include <d3d11.h>
#include "shaders.h"

void start(void)
{
    HWND w = open_window();
    static DXGI_SWAP_CHAIN_DESC desc;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.OutputWindow = w;
    desc.Windowed = TRUE;
    ID3D11Device *d;
    ID3D11DeviceContext *ctx;
    IDXGISwapChain *swap;
    if (FAILED(D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0,
        NULL, 0, D3D11_SDK_VERSION, &desc, &swap, &d, NULL, &ctx))) ExitProcess(3);
    ID3D11Texture2D *buffer;
    ID3D11RenderTargetView *target;
    if (FAILED(IDXGISwapChain_GetBuffer(swap, 0, &IID_ID3D11Texture2D, (void **)&buffer)) ||
        FAILED(ID3D11Device_CreateRenderTargetView(d, (ID3D11Resource *)buffer, NULL, &target))) ExitProcess(4);
    ID3D11VertexShader *vertex;
    ID3D11PixelShader *pixel;
    if (FAILED(ID3D11Device_CreateVertexShader(d, vs, sizeof vs, NULL, &vertex)) ||
        FAILED(ID3D11Device_CreatePixelShader(d, ps, sizeof ps, NULL, &pixel))) ExitProcess(5);
    D3D11_TEXTURE2D_DESC info;
    ID3D11Texture2D_GetDesc(buffer, &info);
    D3D11_VIEWPORT viewport = {0,0,(float)info.Width,(float)info.Height,0,1};
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &viewport);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, vertex, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, pixel, NULL, 0);
    static const float clear[4] = {0.05f,0.05f,0.1f,1};
    for (unsigned i = 0; i < 300; ++i) {
        if (!pump()) ExitProcess(6);
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &target, NULL);
        ID3D11DeviceContext_ClearRenderTargetView(ctx, target, clear);
        ID3D11DeviceContext_Draw(ctx, 3, 0);
        if (FAILED(IDXGISwapChain_Present(swap, 1, 0))) ExitProcess(7);
    }
    ID3D11DeviceContext_ClearState(ctx);
    ID3D11PixelShader_Release(pixel);
    ID3D11VertexShader_Release(vertex);
    ID3D11RenderTargetView_Release(target);
    ID3D11Texture2D_Release(buffer);
    IDXGISwapChain_Release(swap);
    ID3D11DeviceContext_Release(ctx);
    ID3D11Device_Release(d);
    ExitProcess(0);
}
