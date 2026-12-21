/* What the screen shows while "document tabs" are switched, like Altium's: each tab is a
 * page holding one child window. Red and blue pages draw with their own Direct3D 11 swap
 * chain, the green page with GDI. Each step hides one page and shows another; a Direct3D
 * page draws a while after it is shown (Altium takes about half a second), and the blue
 * swap chain is only made the first time its page is shown, like a newly opened document.
 * Record the window (env/tab_flash_test.sh does) and look for black or stale colours.
 *   tab_flash_probe.exe [<ms before a Direct3D page draws> [recreate]]   (default 400)
 * "recreate": a hidden page's swap chain is released and a new one made when it is shown.
 * Build: probes/build.sh tab_flash_probe */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 640
#define H 400
static ID3D11Device *device; static ID3D11DeviceContext *context; static IDXGIFactory *dxgi;
struct page { HWND page, hwnd; IDXGISwapChain *sc; ID3D11RenderTargetView *rtv; float colour[4]; const char *name; };
static DWORD start;
static int recreate;

static void make_swap_chain(struct page *p)
{
    DXGI_SWAP_CHAIN_DESC sd = {0}; ID3D11Texture2D *back;
    sd.BufferDesc.Width = W; sd.BufferDesc.Height = H; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2;
    sd.OutputWindow = p->hwnd; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &p->sc);
    IDXGISwapChain_GetBuffer(p->sc, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &p->rtv);
    ID3D11Texture2D_Release(back);
}
static void make_page(struct page *p, HWND main, const char *name, const char *cls)
{
    p->name = name;
    p->page = CreateWindowA("static", "page", WS_CHILD | WS_CLIPCHILDREN, 0, 0, W, H, main, NULL, NULL, NULL);
    p->hwnd = CreateWindowA(cls, "view", WS_CHILD | WS_VISIBLE, 0, 0, W, H, p->page, NULL, NULL, NULL);
}
static void draw(struct page *p)
{
    if (!p->sc) return;
    ID3D11DeviceContext_ClearRenderTargetView(context, p->rtv, p->colour);
    IDXGISwapChain_Present(p->sc, 0, 0);
}
static void pump(int ms) { MSG m; DWORD end = GetTickCount() + ms; while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); } }
static void mark(const char *what) { printf("t=%lu %s\n", GetTickCount() - start, what); fflush(stdout); }

static LRESULT CALLBACK green_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps); HBRUSH b = CreateSolidBrush(RGB(0, 200, 0));
        FillRect(dc, &ps.rcPaint, b); DeleteObject(b); EndPaint(hwnd, &ps); return 0;
    }
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcA(hwnd, msg, wp, lp);
}

/* a Direct3D view paints nothing with GDI, like a game's or Altium's drawing area */
static LRESULT CALLBACK d3d_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) { ValidateRect(hwnd, NULL); return 0; }
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void show(struct page *on, struct page *off, int delay, int new_chain)
{
    char text[128];
    snprintf(text, sizeof(text), "STEP show %s (hide %s)", on->name, off->name); mark(text);
    ShowWindow(off->page, SW_HIDE);
    if (recreate && off->sc)
    {
        ID3D11RenderTargetView_Release(off->rtv); IDXGISwapChain_Release(off->sc);
        off->sc = NULL; off->rtv = NULL; ID3D11DeviceContext_Flush(context);
    }
    ShowWindow(on->page, SW_SHOW);
    if (on->colour[3] > 0)   /* a Direct3D page */
    {
        if ((new_chain || recreate) && !on->sc) make_swap_chain(on);
        pump(delay);
        draw(on); mark("drawn");
    }
    pump(1500 - (on->colour[3] > 0 ? delay : 0));
}

int main(int argc, char **argv)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0, got; IDXGIDevice *dd; IDXGIAdapter *ad;
    struct page red = {0}, blue = {0}, green = {0}; HWND main; WNDCLASSA wc = {0};
    int delay = argc > 1 ? atoi(argv[1]) : 400;
    recreate = argc > 2 && !strcmp(argv[2], "recreate");

    wc.lpfnWndProc = green_proc; wc.lpszClassName = "green"; wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassA(&wc);
    wc.lpfnWndProc = d3d_proc; wc.lpszClassName = "d3dview"; RegisterClassA(&wc);
    main = CreateWindowA("static", "tab flash probe", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 60, 60, W + 16, H + 39, NULL, NULL, NULL, NULL);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) return 1;
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);
    make_page(&red, main, "red", "d3dview"); make_page(&blue, main, "blue", "d3dview"); make_page(&green, main, "green(GDI)", "green");
    red.colour[0] = 1; red.colour[3] = 1; blue.colour[2] = 1; blue.colour[3] = 1;
    make_swap_chain(&red);
    ShowWindow(main, SW_SHOW);
    start = GetTickCount();
    printf("ready\n"); fflush(stdout);
    ShowWindow(red.page, SW_SHOW); draw(&red); pump(2500);

    show(&green, &red, delay, 0);    /* Direct3D -> GDI */
    show(&red, &green, delay, 0);    /* GDI -> Direct3D shown before */
    show(&blue, &red, delay, 1);     /* Direct3D -> new Direct3D view */
    show(&red, &blue, delay, 0);     /* Direct3D -> Direct3D shown before */
    show(&blue, &red, delay, 0);
    show(&green, &blue, delay, 0);
    mark("done");
    return 0;
}
