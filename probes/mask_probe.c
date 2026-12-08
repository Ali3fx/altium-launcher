/* A red Direct3D 11 view with one small sibling window over its TOP-LEFT corner.
 * If the driver's clip mask is right, the hole in the red view is at the top left;
 * if it is mirrored, the hole appears at the bottom left. Stays up for a few seconds
 * so it can be looked at or captured.
 * Build: x86_64-w64-mingw32-gcc mask_probe.c -o mask_probe.exe -ld3d11 -ldxgi -ldxguid -luuid -lgdi32 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>

static void pump(int ms) { MSG m; DWORD end = GetTickCount() + ms; while (GetTickCount() < end) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(10); } }

int main(void)
{
    static const float red[4] = {1, 0, 0, 1};
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0, got; ID3D11Device *device; ID3D11DeviceContext *context;
    IDXGIDevice *dd; IDXGIAdapter *ad; IDXGIFactory *dxgi; DXGI_SWAP_CHAIN_DESC sd = {0}; IDXGISwapChain *sc;
    ID3D11Texture2D *back; ID3D11RenderTargetView *rtv; HWND main, holder, view, panel; int i;

    main = CreateWindowA("static", "mask probe", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 200, 200, 640, 400, NULL, NULL, NULL, NULL);
    holder = CreateWindowA("static", "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 640, 400, main, NULL, NULL, NULL);
    view = CreateWindowA("static", "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 640, 400, holder, NULL, NULL, NULL);
    panel = CreateWindowA("static", "TOP LEFT", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_CENTER, 40, 30, 220, 90, main, NULL, NULL, NULL);
    SetWindowPos(panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) return 1;
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);
    sd.BufferDesc.Width = 640; sd.BufferDesc.Height = 400; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = view; sd.Windowed = TRUE;
    IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &sc);
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &rtv);
    for (i = 0; i < 40; i++)
    {
        ID3D11DeviceContext_ClearRenderTargetView(context, rtv, red); IDXGISwapChain_Present(sc, 0, 0);
        if (i == 2) SetWindowPos(main, NULL, 201, 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER);   /* force a layout pass */
        pump(150);
    }
    return 0;
}
