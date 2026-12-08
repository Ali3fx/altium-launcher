/* Two "tab pages" in one window, each holding a child window with its own Direct3D 11
 * swap chain (red and blue), like Altium's document tabs. Switches tabs by hiding one
 * page and showing the other, the way Altium does. With WINEDEBUG=+macdrv the driver's
 * "shown"/"hidden" trace for each view tells whether the hidden page's view is hidden.
 * Build: x86_64-w64-mingw32-gcc tab_views_probe.c -o tab_views_probe.exe -ld3d11 -ldxgi -ldxguid -luuid -lgdi32 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>

static ID3D11Device *device; static ID3D11DeviceContext *context; static IDXGIFactory *dxgi;
struct view { HWND page, hwnd; IDXGISwapChain *sc; ID3D11RenderTargetView *rtv; float colour[4]; };

static void make_view(struct view *v, HWND main, const float *colour)
{
    DXGI_SWAP_CHAIN_DESC sd = {0}; ID3D11Texture2D *back;
    v->page = CreateWindowA("static", "page", WS_CHILD, 0, 0, 640, 400, main, NULL, NULL, NULL);
    v->hwnd = CreateWindowA("static", "view", WS_CHILD | WS_VISIBLE, 0, 0, 640, 400, v->page, NULL, NULL, NULL);
    sd.BufferDesc.Width = 640; sd.BufferDesc.Height = 400; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1;
    sd.OutputWindow = v->hwnd; sd.Windowed = TRUE;
    IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &v->sc);
    IDXGISwapChain_GetBuffer(v->sc, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &v->rtv);
    memcpy(v->colour, colour, sizeof(v->colour));
}
static void draw(struct view *v)
{
    ID3D11DeviceContext_ClearRenderTargetView(context, v->rtv, v->colour);
    IDXGISwapChain_Present(v->sc, 0, 0);
}
static void pump(int ms) { MSG m; DWORD end = GetTickCount() + ms; while (GetTickCount() < end) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(10); } }

int main(void)
{
    static const float red[4] = {1, 0, 0, 1}, blue[4] = {0, 0, 1, 1};
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0, got; IDXGIDevice *dd; IDXGIAdapter *ad;
    struct view a, b; HWND main; int i;

    main = CreateWindowA("static", "tab views probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 80, 660, 440, NULL, NULL, NULL, NULL);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) return 1;
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);
    make_view(&a, main, red); make_view(&b, main, blue);

    for (i = 0; i < 4; i++)
    {
        struct view *on = (i & 1) ? &b : &a, *off = (i & 1) ? &a : &b;
        printf("PROBE step %d: showing the %s page (view %p), hiding the %s page (view %p)\n", i,
               on == &a ? "red" : "blue", on->hwnd, off == &a ? "red" : "blue", off->hwnd); fflush(stdout);
        ShowWindow(off->page, SW_HIDE); ShowWindow(on->page, SW_SHOW);
        draw(on); draw(off);                 /* Altium keeps presenting hidden views too */
        pump(700);
    }
    printf("PROBE done\n");
    return 0;
}
