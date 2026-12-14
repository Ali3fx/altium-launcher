/* GDI drawing into a Direct2D target on a swap chain, the way Altium Designer's .NET
 * editors (SharpDX) do it on a new project's schematic sheet:
 * GDI-compatible swap chain -> Direct2D target with D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE
 * -> BeginDraw, Direct2D drawing -> ID2D1GdiInteropRenderTarget::GetDC(COPY) -> GDI drawing
 * -> ReleaseDC -> more Direct2D drawing -> EndDraw, then the back buffer is read back and
 * checked pixel by pixel.
 * With DXMT the back buffer cannot be GDI compatible; before patch 34 GetDC failed with
 * D2DERR_TARGET_NOT_GDI_COMPATIBLE (0x8899001a).
 *   d2d_gdi_interop_probe.exe [frames [gdi|nogdi [width height]]]
 *   repeats the frame and reports the time per frame; "nogdi" skips GetDC/ReleaseDC (for
 *   comparison), width and height size the swap chain (default 320 x 240).
 * Prints "GDI INTEROP OK" when every pixel is right. */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <stdio.h>
#include <stdlib.h>

#define STEP(name, hr) do { HRESULT h_ = (hr); if (FAILED(h_) || verbose) { printf("%-44s %s (0x%08lx)\n", name, SUCCEEDED(h_) ? "ok" : "FAILED", (unsigned long)h_); fflush(stdout); } if (FAILED(h_)) return 1; } while (0)

static const IID IID_ID2D1GdiInteropRenderTarget_ = {0xe0db51c3, 0x6f77, 0x4bae, {0xb3, 0xd5, 0xe4, 0x75, 0x09, 0xb3, 0x58, 0x38}};

static int verbose = 1;

/* expected colours, 0xRRGGBB */
static int check_pixel(const BYTE *bits, UINT pitch, int x, int y, DWORD want, const char *what)
{
    const BYTE *p = bits + y * pitch + x * 4;   /* B8G8R8A8 */
    DWORD got = (p[2] << 16) | (p[1] << 8) | p[0];
    printf("pixel %3d,%3d %-34s %06lx (want %06lx) %s\n", x, y, what, (unsigned long)got, (unsigned long)want,
           got == want ? "ok" : "WRONG");
    return got == want;
}

int main(int argc, char **argv)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_10_0, got;
    ID3D11Device *device; ID3D11DeviceContext *context; IDXGIDevice *dxgi_device; IDXGIAdapter *adapter; IDXGIFactory *dxgi;
    DXGI_SWAP_CHAIN_DESC sd = {0}; IDXGISwapChain *swapchain; ID3D11Texture2D *back, *staging; IDXGISurface *surface;
    D3D11_TEXTURE2D_DESC td; D3D11_MAPPED_SUBRESOURCE mapped;
    ID2D1Factory *factory; ID2D1RenderTarget *target; ID2D1SolidColorBrush *red, *green;
    ID2D1GdiInteropRenderTarget *interop;
    D2D1_RENDER_TARGET_PROPERTIES props = {0};
    D2D1_COLOR_F white = {1, 1, 1, 1}, cred = {1, 0, 0, 1}, cgreen = {0, 1, 0, 1};
    D2D1_RECT_F red_rect = {20, 20, 300, 220}, green_rect = {240, 160, 300, 220};
    RECT blue_rect = {100, 60, 200, 160};
    WNDCLASSA wc = {0}; HWND window; HDC dc; HBRUSH blue; COLORREF under;
    int frames = argc > 1 ? atoi(argv[1]) : 1, i, good = 1;
    BOOL use_gdi = !(argc > 2 && !strcmp(argv[2], "nogdi"));
    UINT width = argc > 4 ? atoi(argv[3]) : 320, height = argc > 4 ? atoi(argv[4]) : 240;
    LARGE_INTEGER freq, t0, t1;

    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "probe"; wc.hInstance = GetModuleHandleA(NULL);
    RegisterClassA(&wc);
    window = CreateWindowA("probe", "Direct2D GDI interop probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 320, 240, NULL, NULL, wc.hInstance, NULL);

    STEP("D3D11 device, level 10.0, BGRA", D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL,
         D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, &got, &context));
    STEP("device -> IDXGIDevice", ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dxgi_device));
    STEP("adapter", IDXGIDevice_GetAdapter(dxgi_device, &adapter));
    STEP("DXGI factory", IDXGIAdapter_GetParent(adapter, &IID_IDXGIFactory, (void **)&dxgi));
    sd.BufferDesc.Width = width; sd.BufferDesc.Height = height; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60; sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1;
    sd.OutputWindow = window; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
    STEP("swap chain on the window (GDI flag)", IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &swapchain));
    STEP("back buffer", IDXGISwapChain_GetBuffer(swapchain, 0, &IID_ID3D11Texture2D, (void **)&back));
    STEP("back buffer -> IDXGISurface", ID3D11Texture2D_QueryInterface(back, &IID_IDXGISurface, (void **)&surface));
    STEP("Direct2D factory", D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory));
    props.usage = D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE;
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM; props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
    STEP("GDI-compatible Direct2D target", ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &target));
    STEP("target -> ID2D1GdiInteropRenderTarget", ID2D1RenderTarget_QueryInterface(target, &IID_ID2D1GdiInteropRenderTarget_, (void **)&interop));
    STEP("brushes", ID2D1RenderTarget_CreateSolidColorBrush(target, &cred, NULL, &red));
    STEP("brushes", ID2D1RenderTarget_CreateSolidColorBrush(target, &cgreen, NULL, &green));
    blue = CreateSolidBrush(RGB(0, 0, 255));

    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    for (i = 0; i < frames; i++)
    {
        if (i == 1) verbose = 0;
        ID2D1RenderTarget_BeginDraw(target);
        ID2D1RenderTarget_Clear(target, &white);
        ID2D1RenderTarget_FillRectangle(target, &red_rect, (ID2D1Brush *)red);
        if (use_gdi) {
        STEP("GetDC (copy mode)", ID2D1GdiInteropRenderTarget_GetDC(interop, D2D1_DC_INITIALIZE_MODE_COPY, &dc));
        /* copy mode: the DC shows what Direct2D drew so far */
        under = GetPixel(dc, 50, 50);
        if (verbose) printf("GDI sees the Direct2D drawing at 50,50: %06lx (want 0000ff as COLORREF red) %s\n",
                            (unsigned long)under, under == RGB(255, 0, 0) ? "ok" : "WRONG");
        if (under != RGB(255, 0, 0)) good = 0;
        FillRect(dc, &blue_rect, blue);
        STEP("ReleaseDC", ID2D1GdiInteropRenderTarget_ReleaseDC(interop, NULL));
        }
        ID2D1RenderTarget_FillRectangle(target, &green_rect, (ID2D1Brush *)green);
        STEP("EndDraw", ID2D1RenderTarget_EndDraw(target, NULL, NULL));
        STEP("Present", IDXGISwapChain_Present(swapchain, 0, 0));
    }
    QueryPerformanceCounter(&t1);
    if (frames > 1)
        printf("%d frames, %.2f ms per frame\n", frames, (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart / frames);
    verbose = 1;

    /* read back what is in the back buffer now (one buffer, discard effect: still there) */
    ID3D11Texture2D_GetDesc(back, &td);
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
    STEP("staging copy", ID3D11Device_CreateTexture2D(device, &td, NULL, &staging));
    ID3D11DeviceContext_CopyResource(context, (ID3D11Resource *)staging, (ID3D11Resource *)back);
    STEP("map", ID3D11DeviceContext_Map(context, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &mapped));
    good &= check_pixel(mapped.pData, mapped.RowPitch, 5, 5, 0xffffff, "Direct2D clear (white)");
    good &= check_pixel(mapped.pData, mapped.RowPitch, 50, 50, 0xff0000, "Direct2D before GetDC (red)");
    if (use_gdi) good &= check_pixel(mapped.pData, mapped.RowPitch, 150, 100, 0x0000ff, "GDI between GetDC/ReleaseDC (blue)");
    good &= check_pixel(mapped.pData, mapped.RowPitch, 270, 200, 0x00ff00, "Direct2D after ReleaseDC (green)");
    ID3D11DeviceContext_Unmap(context, (ID3D11Resource *)staging, 0);
    printf(good ? "GDI INTEROP OK\n" : "GDI INTEROP WRONG\n");
    Sleep(500);
    return good ? 0 : 1;
}
