/* Follows the schematic editor's Direct2D set-up as seen in a trace:
 * D3D11 device at feature level 10.0 with BGRA support, a swap chain on a window,
 * a Direct2D render target on the swap chain's back buffer, draw, present.
 * Build: x86_64-w64-mingw32-gcc d2d_swapchain_probe.c -o d2d_swapchain_probe.exe -ld3d11 -ld2d1 -ldxgi -ldxguid -luuid -lgdi32 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <stdio.h>

#define STEP(name, hr) do { HRESULT h_ = (hr); printf("%-40s %s (0x%08lx)\n", name, SUCCEEDED(h_) ? "ok" : "FAILED", (unsigned long)h_); fflush(stdout); if (FAILED(h_)) return 1; } while (0)

int main(int argc, char **argv)
{
    D3D_FEATURE_LEVEL level = argc > 1 && !strcmp(argv[1], "11") ? D3D_FEATURE_LEVEL_11_0 : D3D_FEATURE_LEVEL_10_0, got;
    ID3D11Device *device; ID3D11DeviceContext *context; IDXGIDevice *dxgi_device; IDXGIAdapter *adapter; IDXGIFactory *dxgi;
    DXGI_SWAP_CHAIN_DESC sd = {0}; IDXGISwapChain *swapchain; ID3D11Texture2D *back; IDXGISurface *surface;
    ID2D1Factory *factory; ID2D1RenderTarget *target; ID2D1SolidColorBrush *brush;
    D2D1_RENDER_TARGET_PROPERTIES props = {0}; D2D1_COLOR_F red = {1, 0, 0, 1}, white = {1, 1, 1, 1}; D2D1_RECT_F rect = {40, 40, 280, 200};
    WNDCLASSA wc = {0}; HWND window;
    /* "gdi": ask for a GDI-compatible swap chain and render target, as the schematic editor does */
    BOOL gdi = argc > 2 && !strcmp(argv[2], "gdi");

    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "probe"; wc.hInstance = GetModuleHandleA(NULL);
    RegisterClassA(&wc);
    window = CreateWindowA("probe", "Direct2D probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 320, 240, NULL, NULL, wc.hInstance, NULL);

    STEP(level == D3D_FEATURE_LEVEL_10_0 ? "D3D11 device, level 10.0, BGRA" : "D3D11 device, level 11.0, BGRA",
         D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, &got, &context));
    STEP("device -> IDXGIDevice", ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dxgi_device));
    STEP("adapter", IDXGIDevice_GetAdapter(dxgi_device, &adapter));
    STEP("DXGI factory", IDXGIAdapter_GetParent(adapter, &IID_IDXGIFactory, (void **)&dxgi));
    sd.BufferDesc.Width = 320; sd.BufferDesc.Height = 240; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60; sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1;
    sd.OutputWindow = window; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    if (gdi) sd.Flags = DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
    STEP(gdi ? "swap chain on the window (GDI flag)" : "swap chain on the window", IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &swapchain));
    STEP("MakeWindowAssociation", IDXGIFactory_MakeWindowAssociation(dxgi, window, DXGI_MWA_NO_WINDOW_CHANGES));
    STEP("back buffer", IDXGISwapChain_GetBuffer(swapchain, 0, &IID_ID3D11Texture2D, (void **)&back));
    STEP("back buffer -> IDXGISurface", ID3D11Texture2D_QueryInterface(back, &IID_IDXGISurface, (void **)&surface));
    STEP("Direct2D factory", D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory));
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    if (gdi) { props.usage = D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE; props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE; }
    STEP("Direct2D target on the back buffer", ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &target));
    STEP("brush", ID2D1RenderTarget_CreateSolidColorBrush(target, &red, NULL, &brush));
    ID2D1RenderTarget_BeginDraw(target);
    ID2D1RenderTarget_Clear(target, &white);
    ID2D1RenderTarget_FillRectangle(target, &rect, (ID2D1Brush *)brush);
    STEP("draw (EndDraw)", ID2D1RenderTarget_EndDraw(target, NULL, NULL));
    STEP("present", IDXGISwapChain_Present(swapchain, 0, 0));
    Sleep(1500);
    printf("all steps passed\n");
    return 0;
}
