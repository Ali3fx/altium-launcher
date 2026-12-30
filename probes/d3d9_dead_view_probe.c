/* A window that Direct3D drew to once and GDI draws to afterwards. WPF does this to Altium
 * Designer's Properties panel: a Direct3D 9Ex device on the page's own window, one frame,
 * then the whole device is released and the page is drawn in software, with GDI. The
 * window must then show what GDI draws, as it does on Windows; with the Mac driver's
 * OpenGL view left in place it showed that one Direct3D frame for the rest of the session.
 *
 *   d3d9_dead_view_probe.exe [case ...]      (default: all)
 *     gdi      no Direct3D at all: the baseline
 *     dead     one red frame, the device released, then GDI paints the panel green
 *     resized  as WPF does it: the panel is made while hidden, gets its frame, is shown and
 *              made larger, the device is released, then GDI paints
 *     moved    the context was last used on another window when the device is released
 *     alive    one red frame, the device kept: GDI painting does not take the panel over
 *     again    after "dead": a new device presents a blue frame, which must show
 *     shared   the device lives on for another window (a board's panel, when a board was
 *              opened before the schematic): the panel gets its frame at one size, on
 *              screen, is made larger, its swap chain alone is released, and GDI paints
 *     late     after "shared": a blue frame at the new size after all, which must show
 *     redrawn  the panel is made larger and drawn again at that size, in blue, with the
 *              device kept: GDI painting does not take the panel over
 *
 * Prints "SHOT <case>" when a case is ready to be photographed and leaves the window alone
 * for a second (env/dead_view_test.sh takes the pictures), then "done".
 * The main window is magenta, the panel sits at 100,60 and ends 400 x 400 (300 x 100 in
 * "resized" before it grows).
 * Build: x86_64-w64-mingw32-gcc d3d9_dead_view_probe.c -o d3d9_dead_view_probe.exe -ld3d9 -lgdi32 -luser32 */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HINSTANCE inst;
static COLORREF panel_colour = RGB(0, 200, 0);

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        Sleep(10);
    } while ((int)(end - GetTickCount()) > 0);
}

static LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND)
    {
        RECT r; HBRUSH b = CreateSolidBrush(RGB(255, 0, 255));
        GetClientRect(hwnd, &r); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

/* paints itself in one colour, like a page drawn in software */
static LRESULT CALLBACK panel_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps; RECT r; HDC dc = BeginPaint(hwnd, &ps); HBRUSH b = CreateSolidBrush(panel_colour);
        GetClientRect(hwnd, &r); FillRect(dc, &r, b); DeleteObject(b); EndPaint(hwnd, &ps); return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

struct d3d { IDirect3D9Ex *d3d; IDirect3DDevice9Ex *dev; IDirect3DSwapChain9 *chain; };

/* as WPF: the device on the panel's own window, the frame through an additional swap chain */
static BOOL d3d_frame(struct d3d *d, HWND panel, int w, int h, D3DCOLOR colour)
{
    D3DPRESENT_PARAMETERS pp = {0}; IDirect3DSurface9 *bb; HRESULT hr;

    if (!d->dev)
    {
        if (FAILED(hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &d->d3d))) { printf("Direct3DCreate9Ex FAILED %08lx\n", hr); return FALSE; }
        pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_A8R8G8B8;
        pp.BackBufferWidth = 1; pp.BackBufferHeight = 1; pp.hDeviceWindow = panel;
        pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
        if (FAILED(hr = IDirect3D9Ex_CreateDeviceEx(d->d3d, 0, D3DDEVTYPE_HAL, panel,
                D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &pp, NULL, &d->dev)))
        { printf("CreateDeviceEx FAILED %08lx\n", hr); return FALSE; }
    }
    if (!d->chain)
    {
        pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_COPY; pp.BackBufferFormat = D3DFMT_A8R8G8B8;
        pp.BackBufferWidth = w; pp.BackBufferHeight = h; pp.hDeviceWindow = panel;
        pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
        if (FAILED(hr = IDirect3DDevice9Ex_CreateAdditionalSwapChain(d->dev, &pp, &d->chain)))
        { printf("CreateAdditionalSwapChain FAILED %08lx\n", hr); return FALSE; }
    }
    IDirect3DSwapChain9_GetBackBuffer(d->chain, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
    IDirect3DDevice9Ex_SetRenderTarget(d->dev, 0, bb);
    IDirect3DDevice9Ex_BeginScene(d->dev);
    IDirect3DDevice9Ex_Clear(d->dev, 0, NULL, D3DCLEAR_TARGET, colour, 1, 0);
    IDirect3DDevice9Ex_EndScene(d->dev);
    hr = IDirect3DSwapChain9_Present(d->chain, NULL, NULL, panel, NULL, 0);
    IDirect3DSurface9_Release(bb);
    if (FAILED(hr)) { printf("Present FAILED %08lx\n", hr); return FALSE; }
    return TRUE;
}

static void d3d_release(struct d3d *d)
{
    if (d->chain) IDirect3DSwapChain9_Release(d->chain);
    if (d->dev) IDirect3DDevice9Ex_Release(d->dev);
    if (d->d3d) IDirect3D9Ex_Release(d->d3d);
    memset(d, 0, sizeof(*d));
}

static void gdi_paint(HWND panel)
{
    /* twice, as a page does that is drawn again when its content changes */
    InvalidateRect(panel, NULL, TRUE); UpdateWindow(panel); pump(300);
    InvalidateRect(panel, NULL, TRUE); UpdateWindow(panel); pump(300);
}

static void shot(const char *name)
{
    pump(400);
    printf("SHOT %s\n", name); fflush(stdout);
    pump(1200);
}

static BOOL wanted(int argc, char **argv, const char *name)
{
    int i;
    if (argc < 2) return TRUE;
    for (i = 1; i < argc; i++) if (!strcmp(argv[i], name)) return TRUE;
    return FALSE;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc = {0}; RECT r = { 0, 0, 1000, 600 }; HWND top, panel, other; struct d3d d = {0};

    inst = GetModuleHandleA(NULL);
    wc.hInstance = inst; wc.hCursor = LoadCursorA(NULL, (const char *)IDC_ARROW);
    wc.lpfnWndProc = main_proc; wc.lpszClassName = "deadview_main"; RegisterClassA(&wc);
    wc.lpfnWndProc = panel_proc; wc.lpszClassName = "deadview_panel"; RegisterClassA(&wc);

    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    top = CreateWindowExA(WS_EX_TOPMOST, "deadview_main", "dead view probe", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                          60, 60, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(top, SW_SHOWNOACTIVATE);
    pump(500);
    printf("ready\n"); fflush(stdout);

#define NEW_PANEL(style, w, h) CreateWindowExA(0, "deadview_panel", "panel", WS_CHILD | (style), 100, 60, (w), (h), top, NULL, inst, NULL)

    if (wanted(argc, argv, "gdi"))
    {
        panel = NEW_PANEL(WS_VISIBLE, 400, 400);
        gdi_paint(panel); shot("gdi");
        DestroyWindow(panel); pump(300);
    }
    if (wanted(argc, argv, "dead") || wanted(argc, argv, "again"))
    {
        panel = NEW_PANEL(WS_VISIBLE, 400, 400);
        pump(200);
        if (d3d_frame(&d, panel, 400, 400, 0xffd00000)) pump(400);
        d3d_release(&d);
        gdi_paint(panel); shot("dead");
        if (wanted(argc, argv, "again"))
        {
            if (d3d_frame(&d, panel, 400, 400, 0xff0000d0)) pump(400);
            shot("again");
            d3d_release(&d);
        }
        DestroyWindow(panel); pump(300);
    }
    if (wanted(argc, argv, "resized"))
    {
        panel = NEW_PANEL(0, 300, 100);
        pump(200);
        d3d_frame(&d, panel, 300, 100, 0xffd00000);
        ShowWindow(panel, SW_SHOWNA);
        SetWindowPos(panel, 0, 0, 0, 400, 400, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        d3d_release(&d);
        pump(100);
        gdi_paint(panel); shot("resized");
        DestroyWindow(panel); pump(300);
    }
    if (wanted(argc, argv, "moved"))
    {
        struct d3d d2 = {0};
        panel = NEW_PANEL(WS_VISIBLE, 400, 400);
        other = CreateWindowExA(0, "deadview_panel", "other", WS_CHILD | WS_VISIBLE, 560, 60, 300, 300, top, NULL, inst, NULL);
        pump(200);
        if (d3d_frame(&d, panel, 400, 400, 0xffd00000))
        {
            /* the same device presents to a second window, then everything goes */
            D3DPRESENT_PARAMETERS pp = {0}; IDirect3DSurface9 *bb;
            pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_COPY; pp.BackBufferFormat = D3DFMT_A8R8G8B8;
            pp.BackBufferWidth = 300; pp.BackBufferHeight = 300; pp.hDeviceWindow = other;
            pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
            if (SUCCEEDED(IDirect3DDevice9Ex_CreateAdditionalSwapChain(d.dev, &pp, &d2.chain)))
            {
                IDirect3DSwapChain9_GetBackBuffer(d2.chain, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
                IDirect3DDevice9Ex_SetRenderTarget(d.dev, 0, bb);
                IDirect3DDevice9Ex_Clear(d.dev, 0, NULL, D3DCLEAR_TARGET, 0xffd00000, 1, 0);
                IDirect3DSwapChain9_Present(d2.chain, NULL, NULL, other, NULL, 0);
                IDirect3DSurface9_Release(bb);
                pump(400);
                IDirect3DSwapChain9_Release(d2.chain);
            }
        }
        d3d_release(&d);
        gdi_paint(panel); gdi_paint(other); shot("moved");
        DestroyWindow(other); DestroyWindow(panel); pump(300);
    }
    if (wanted(argc, argv, "alive"))
    {
        panel = NEW_PANEL(WS_VISIBLE, 400, 400);
        pump(200);
        if (d3d_frame(&d, panel, 400, 400, 0xffd00000)) pump(400);
        gdi_paint(panel); shot("alive");
        d3d_release(&d);
        DestroyWindow(panel); pump(300);
    }
    if (wanted(argc, argv, "shared") || wanted(argc, argv, "late"))
    {
        struct d3d d2 = {0};
        panel = NEW_PANEL(WS_VISIBLE, 300, 100);
        other = CreateWindowExA(0, "deadview_panel", "other", WS_CHILD | WS_VISIBLE, 560, 60, 300, 300, top, NULL, inst, NULL);
        pump(200);
        if (d3d_frame(&d, other, 300, 300, 0xffd00000))
        {
            d2.dev = d.dev;     /* the same device, a swap chain of its own for the panel */
            if (d3d_frame(&d2, panel, 300, 100, 0xffd00000)) pump(300);
            SetWindowPos(panel, 0, 0, 0, 400, 400, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (d2.chain) IDirect3DSwapChain9_Release(d2.chain);
            d2.chain = NULL;
            d3d_frame(&d, other, 300, 300, 0xffd00000);     /* the device goes on drawing the other window */
            pump(100);
            gdi_paint(panel);
            pump(900);          /* a page that does not change is not painted again */
            shot("shared");
            if (wanted(argc, argv, "late"))
            {
                if (d3d_frame(&d2, panel, 400, 400, 0xff0000d0)) pump(400);
                shot("late");
                if (d2.chain) IDirect3DSwapChain9_Release(d2.chain);
            }
        }
        d3d_release(&d);
        DestroyWindow(other); DestroyWindow(panel); pump(300);
    }
    if (wanted(argc, argv, "redrawn"))
    {
        panel = NEW_PANEL(WS_VISIBLE, 300, 100);
        pump(200);
        if (d3d_frame(&d, panel, 300, 100, 0xffd00000)) pump(300);
        SetWindowPos(panel, 0, 0, 0, 400, 400, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        pump(200);
        if (d.chain) IDirect3DSwapChain9_Release(d.chain);
        d.chain = NULL;
        d3d_frame(&d, panel, 400, 400, 0xff0000d0);
        gdi_paint(panel);
        pump(900);
        shot("redrawn");
        d3d_release(&d);
        DestroyWindow(panel); pump(300);
    }
    printf("done\n"); fflush(stdout);
    DestroyWindow(top);
    return 0;
}
