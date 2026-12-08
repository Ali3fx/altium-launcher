/* slide_probe: imitates Altium's auto-hide panel animation and checks what ends up in
 * the window. A child panel P (with a child C showing a "bitmap" whose top 30 px are a
 * blue title bar) slides in from the bottom of the window in 30 px steps and later
 * slides out, the way Altium moves TPopupPanel and its TPopupBitmapPanel: every step
 * moves and resizes P and resizes C to match. After each phase the probe reads its own
 * window back and counts blue title-bar bands; one band (slid in) or none (slid out) is
 * right, more are the stripes seen in Altium.
 *
 *   slide_probe.exe [step px] [ms per step] [mode]
 *   mode 0: C repaints only what Windows invalidates (Altium's case); 1: C repaints all
 *   mode 3: as 2, but D's Direct3D output is released while D stays (closing a document)
 *   mode 2: as 0, over a Direct3D 11 child D (like Altium's PCB view, which paints
 *           nothing with GDI); D is then hidden and the area read back before the
 *           window gets a chance to repaint it.
 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>

static HWND top, panel, content, d3dwin;
static IDXGISwapChain *swapchain; static ID3D11Device *device; static ID3D11DeviceContext *context;
static ID3D11RenderTargetView *target; static ID3D11Texture2D *backbuffer;
static int W = 600, H = 600, PH = 360, step = 30, delay = 30, mode = 0;

static LRESULT CALLBACK content_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT)
    {
        PAINTSTRUCT ps; RECT rc;
        HDC dc = BeginPaint(h, &ps);
        GetClientRect(h, &rc);
        /* the "bitmap": a blue bar, then grey rows with a darker line every 20 px */
        for (int y = ps.rcPaint.top; y < ps.rcPaint.bottom; y++)
        {
            COLORREF c = y < 30 ? RGB(0x50, 0x80, 0xa8) : (y % 20 == 0 ? RGB(0x60, 0x60, 0x60) : RGB(0x30, 0x30, 0x30));
            HBRUSH b = CreateSolidBrush(c);
            RECT r = { ps.rcPaint.left, y, ps.rcPaint.right, y + 1 };
            FillRect(dc, &r, b); DeleteObject(b);
        }
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}

static LRESULT CALLBACK d3d_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT) { ValidateRect(h, NULL); return 0; }   /* Direct3D owns the pixels */
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}

static void present_red(void)
{
    DXGI_SWAP_CHAIN_DESC sd = {0};
    ID3D11Device *dev; ID3D11DeviceContext *ctx; IDXGISwapChain *sc; ID3D11Texture2D *bb; ID3D11RenderTargetView *rtv;
    const float red[4] = { 1, 0, 0, 1 };
    sd.BufferDesc.Width = W; sd.BufferDesc.Height = H; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2;
    sd.OutputWindow = d3dwin; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    if (FAILED(D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION,
                                             &sd, &sc, &dev, NULL, &ctx))) { printf("no Direct3D 11\n"); return; }
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb);
    ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb, NULL, &rtv);
    ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, red);
    IDXGISwapChain_Present(sc, 0, 0);
    swapchain = sc; device = dev; context = ctx; target = rtv; backbuffer = bb;
}

/* Like a Delphi control: no background erase, all painting in WM_PAINT. */
static LRESULT CALLBACK top_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT)
    {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        HBRUSH b = CreateSolidBrush(RGB(0x40, 0x40, 0x40));
        FillRect(dc, &ps.rcPaint, b); DeleteObject(b);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do { while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(1); }
    while (GetTickCount() < end);
}

static void place(int height)
{
    SetWindowPos(panel, HWND_TOP, 0, H - height, W, height, SWP_NOACTIVATE);
    SetWindowPos(content, NULL, 0, 0, W, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
    if (mode) InvalidateRect(content, NULL, FALSE);
    UpdateWindow(panel);
    pump(delay);
}

/* blue bands in the column x = W/2 of the window as Wine has it */
static int count_bands(int *first)
{
    HDC wdc = GetDC(top), mdc = CreateCompatibleDC(wdc);
    BITMAPINFO bi = {0}; DWORD *bits; int bands = 0, inside = 0, blue_rows = 0;
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = 1; bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HBITMAP bmp = CreateDIBSection(wdc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    SelectObject(mdc, bmp);
    BitBlt(mdc, 0, 0, 1, H, wdc, W / 2, 0, SRCCOPY);
    *first = -1;
    for (int y = 0; y < H; y++)
    {
        int blue = (bits[y] & 0xffffff) == 0x5080a8;
        if (blue && !inside) { bands++; if (*first < 0) *first = y; }
        blue_rows += blue;
        inside = blue;
    }
    DeleteDC(mdc); DeleteObject(bmp); ReleaseDC(top, wdc);
    printf("  (%d blue rows) ", blue_rows);
    return bands;
}

int main(int argc, char **argv)
{
    if (argc > 1) step = atoi(argv[1]);
    if (argc > 2) delay = atoi(argv[2]);
    if (argc > 3) mode = atoi(argv[3]);
    WNDCLASSW wc = {0};
    wc.hInstance = GetModuleHandleW(NULL); wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpfnWndProc = top_proc; wc.lpszClassName = L"SlideTop"; wc.hbrBackground = CreateSolidBrush(RGB(0x40, 0x40, 0x40));
    RegisterClassW(&wc);
    wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"SlidePanel"; wc.hbrBackground = NULL;
    RegisterClassW(&wc);
    wc.lpfnWndProc = content_proc; wc.lpszClassName = L"SlideContent";
    RegisterClassW(&wc);
    wc.lpfnWndProc = d3d_proc; wc.lpszClassName = L"SlideD3D";
    RegisterClassW(&wc);

    RECT r = { 0, 0, W, H };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    top = CreateWindowW(L"SlideTop", L"slide probe", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE,
                        200, 150, r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    panel = CreateWindowW(L"SlidePanel", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                          0, H, W, 1, top, NULL, wc.hInstance, NULL);
    content = CreateWindowW(L"SlideContent", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                            0, 0, W, 1, panel, NULL, wc.hInstance, NULL);
    if (mode >= 2)
    {
        d3dwin = CreateWindowW(L"SlideD3D", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                               0, 0, W, H, top, NULL, wc.hInstance, NULL);
        SetWindowPos(d3dwin, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        present_red();
    }
    pump(800);

    int first, bands;
    ShowWindow(panel, SW_SHOWNA);
    for (int h = step; h <= PH; h += step) place(h);
    pump(300);
    bands = count_bands(&first);
    printf("slid in : %d blue band(s), first at y %d (expected 1 at y %d)\n", bands, first, H - PH);

    for (int h = PH - step; h > 0; h -= step) place(h);
    ShowWindow(panel, SW_HIDE);
    pump(300);
    bands = count_bands(&first);
    printf("slid out: %d blue band(s), first at y %d (expected 0)\n", bands, first);
    if (mode == 3)
    {
        ID3D11RenderTargetView_Release(target); ID3D11Texture2D_Release(backbuffer);
        ID3D11DeviceContext_ClearState(context); ID3D11DeviceContext_Flush(context);
        IDXGISwapChain_Release(swapchain); ID3D11DeviceContext_Release(context); ID3D11Device_Release(device);
        Sleep(200);
        bands = count_bands(&first);
        printf("D3D output released, before repaint: %d blue band(s) (expected 0)\n", bands);
    }
    if (mode == 2)
    {
        /* what shows the moment the Direct3D view goes away, before any repaint */
        ShowWindow(d3dwin, SW_HIDE);
        bands = count_bands(&first);
        printf("D3D view hidden, before repaint: %d blue band(s), first at y %d (expected 0)\n", bands, first);
        pump(300);
        bands = count_bands(&first);
        printf("D3D view hidden, after repaint: %d blue band(s) (expected 0)\n", bands);
    }
    fflush(stdout);
    DestroyWindow(top);
    return 0;
}
