/* A Direct3D 11 child view (red) with a sibling "panel" child window that slides over
 * its right third, like Altium's side panels over the PCB view. With WINEDEBUG=+macdrv
 * the driver's trace shows whether the view is clipped while the panel is open.
 * Build: x86_64-w64-mingw32-gcc overlap_probe.c -o overlap_probe.exe -ld3d11 -ldxgi -ldxguid -luuid -lgdi32 */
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

    main = CreateWindowA("static", "overlap probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 80, 80, 660, 440, NULL, NULL, NULL, NULL);
    holder = CreateWindowA("static", "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 640, 400, main, NULL, NULL, NULL);
    view = CreateWindowA("static", "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 640, 400, holder, NULL, NULL, NULL);
    /* the panel is a sibling of the view's parent, above it, initially hidden */
    panel = CreateWindowA("static", "PANEL", WS_CHILD | WS_CLIPSIBLINGS | SS_CENTER, 440, 0, 200, 400, main, NULL, NULL, NULL);
    SetWindowPos(panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) return 1;
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);
    sd.BufferDesc.Width = 640; sd.BufferDesc.Height = 400; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = view; sd.Windowed = TRUE;
    IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &sc);
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &rtv);

    for (i = 0; i < 4; i++)
    {
        printf("PROBE step %d: panel %s\n", i, (i & 1) ? "OPEN over x=440..640" : "closed"); fflush(stdout);
        ShowWindow(panel, (i & 1) ? SW_SHOW : SW_HIDE);
        ID3D11DeviceContext_ClearRenderTargetView(context, rtv, red); IDXGISwapChain_Present(sc, 0, 0);
        pump(900);
    }
    printf("PROBE done\n");
    return 0;
}
