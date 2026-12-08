/* Re-creates a Direct3D 11 swap chain on the same child window several times, as Altium
 * does for its PCB view on save. With WINEDEBUG=+macdrv the driver's trace shows when
 * each new view takes over from the old one.
 * Build: x86_64-w64-mingw32-gcc recreate_probe.c -o recreate_probe.exe -ld3d11 -ldxgi -ldxguid -luuid -lgdi32 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>

static void pump(int ms) { MSG m; DWORD end = GetTickCount() + ms; while (GetTickCount() < end) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); } }

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 4;   /* presents per swap chain; 1 = draw on demand */
    static const float colours[3][4] = {{1, 0, 0, 1}, {0, 0.6f, 0, 1}, {0, 0, 1, 1}};
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0, got; ID3D11Device *device; ID3D11DeviceContext *context;
    IDXGIDevice *dd; IDXGIAdapter *ad; IDXGIFactory *dxgi; HWND main, view; int round, frame;

    main = CreateWindowA("static", "recreate probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 80, 80, 660, 440, NULL, NULL, NULL, NULL);
    view = CreateWindowA("static", "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 640, 400, main, NULL, NULL, NULL);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) return 1;
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);

    for (round = 0; round < 3; round++)
    {
        DXGI_SWAP_CHAIN_DESC sd = {0}; IDXGISwapChain *sc; ID3D11Texture2D *back; ID3D11RenderTargetView *rtv; HRESULT hr;
        sd.BufferDesc.Width = 640; sd.BufferDesc.Height = 400; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = view; sd.Windowed = TRUE;
        hr = IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &sc);
        printf("PROBE round %d: swap chain created (0x%08lx)\n", round, (unsigned long)hr); fflush(stdout);
        if (FAILED(hr)) return 1;
        IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&back);
        ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &rtv);
        for (frame = 0; frame < frames; frame++)
        {
            ID3D11DeviceContext_ClearRenderTargetView(context, rtv, colours[round]);
            hr = IDXGISwapChain_Present(sc, 0, 0);
            printf("PROBE round %d: frame %d presented (0x%08lx)\n", round, frame, (unsigned long)hr); fflush(stdout);
            pump(120);
        }
        /* nudge the window so the driver re-evaluates its views; the trace then names the current one */
        SetWindowPos(main, NULL, 80 + round + 1, 80, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        pump(300);
        ID3D11DeviceContext_ClearState(context);
        ID3D11RenderTargetView_Release(rtv); ID3D11Texture2D_Release(back); IDXGISwapChain_Release(sc);
        printf("PROBE round %d: swap chain released\n", round); fflush(stdout);
    }
    pump(600);
    printf("PROBE done\n");
    return 0;
}
