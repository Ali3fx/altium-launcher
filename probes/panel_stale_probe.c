/* A side panel that ends up showing a stale picture of the document area, as seen in
 * Altium Designer's Properties panel: black, with a second copy of the PCB tool bar and a
 * white strip where the layer tabs are, until the main window is resized.
 *
 * The model: a main window (magenta), a container P holding a document page (a Direct3D
 * view drawn blue, a yellow tool bar over it, a white strip under it) and a panel W whose
 * only child paints it green. Each case rearranges them the way a docking library might and
 * then checks what the panel's area holds: in the window's own pixels (what GDI drew, read
 * back with GetPixel) and, with env/panel_stale_test.sh, on screen.
 *
 *   panel_stale_probe.exe [case ...]     default: all
 *
 * Prints "ready", then for each case "RESULT <case> surface green=..% black=..% ..." (with
 * PROBE_SHOTS also "SHOT <case>", after which the window is left alone for a second),
 * "PANELS OK" if every case was all green, and "done". PROBE_VERBOSE adds what is waiting to
 * be painted at each step of some cases; PROBE_SETTLE_MS waits that long before looking;
 * PROBE_NO_D3D uses no Direct3D; PROBE_PAGE_ERASES has the page erase itself black.
 *
 * What it found in 1.1.3: "dock-after-pause" (a panel shown over the document, paused and
 * resumed before it first painted, then moved to its dock) and "paused-view-hidden" (the
 * Direct3D view going away while a panel over it is paused) both left the panel black for
 * good; patch 48 fixes both.
 * Build: probes/build.sh panel_stale_probe */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CW 1000         /* main window's client area */
#define CH 600
#define PX 200          /* the container: a left panel's width of magenta beside it */
#define PW 796
#define PH 596
#define PANEL 350       /* the docked panel's width */
#define TABH 30
#define BARW 300

#define GREEN RGB(0, 200, 0)
#define VSTYLE (WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS)  /* as Delphi's VCL makes them */

static HINSTANCE inst;
static HWND mainw, P, page, view, bar, strip, W, content;
static ID3D11Device *device; static ID3D11DeviceContext *context; static IDXGIFactory *dxgi;
static IDXGISwapChain *sc; static ID3D11RenderTargetView *rtv;
static int recreate_chain;      /* a new swap chain on every resize, not ResizeBuffers */
static int failures;

static void pump(int ms)
{
    MSG m; DWORD end = GetTickCount() + ms;
    while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); }
}
static void pump_no_paint(int ms)
{
    MSG m; DWORD end = GetTickCount() + ms;
    while ((int)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, WM_PAINT - 1, PM_REMOVE) || PeekMessageA(&m, 0, WM_PAINT + 1, 0xffff, PM_REMOVE))
            DispatchMessageA(&m);
        Sleep(5);
    }
}
static void fill(HWND hwnd, HDC dc, COLORREF colour)
{
    RECT r; HBRUSH b = CreateSolidBrush(colour);
    GetClientRect(hwnd, &r); FillRect(dc, &r, b); DeleteObject(b);
}
/* erases with the colour in its user data, paints nothing else */
static LRESULT CALLBACK erase_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) { fill(hwnd, (HDC)wp, (COLORREF)GetWindowLongPtrA(hwnd, GWLP_USERDATA)); return 1; }
    if (msg == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}
/* never erases, paints the colour in its user data */
static LRESULT CALLBACK paint_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        fill(hwnd, dc, (COLORREF)GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        EndPaint(hwnd, &ps); return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}
/* draws nothing at all: a container covered by its children, or a Direct3D view */
static LRESULT CALLBACK hollow_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) { ValidateRect(hwnd, NULL); return 0; }
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcA(hwnd, msg, wp, lp);
}
static HWND make(const char *cls, DWORD style, int x, int y, int w, int h, HWND parent, COLORREF colour)
{
    HWND hwnd = CreateWindowExA(parent ? 0 : WS_EX_TOPMOST, cls, cls, style, x, y, w, h, parent, NULL, inst, NULL);
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, colour);
    return hwnd;
}
static void place(HWND hwnd, int x, int y, int w, int h) { SetWindowPos(hwnd, 0, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); }

static void make_chain(int w, int h)
{
    DXGI_SWAP_CHAIN_DESC sd = {0}; ID3D11Texture2D *back;
    sd.BufferDesc.Width = w; sd.BufferDesc.Height = h; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2;
    sd.OutputWindow = view; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &sc);
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &rtv);
    ID3D11Texture2D_Release(back);
}
static void size_chain(int w, int h)
{
    ID3D11Texture2D *back;
    if (!sc) return;
    ID3D11DeviceContext_OMSetRenderTargets(context, 0, NULL, NULL);
    ID3D11RenderTargetView_Release(rtv); rtv = NULL;
    if (recreate_chain) { IDXGISwapChain_Release(sc); sc = NULL; make_chain(w, h); return; }
    IDXGISwapChain_ResizeBuffers(sc, 0, w, h, DXGI_FORMAT_UNKNOWN, 0);
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &rtv);
    ID3D11Texture2D_Release(back);
}
static void draw(void)
{
    static const float blue[4] = { 0, 0, 1, 1 };
    if (!sc) return;
    ID3D11DeviceContext_ClearRenderTargetView(context, rtv, blue);
    IDXGISwapChain_Present(sc, 0, 0);
}
static int init_d3d(void)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0, got; IDXGIDevice *dd; IDXGIAdapter *ad;
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) return 0;
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);
    return 1;
}

/* the document page and its parts, w wide */
static void layout_page(int w)
{
    place(page, 0, 0, w, PH);
    place(view, 0, 0, w, PH - TABH);
    place(bar, (w - BARW) / 2, 8, BARW, 24);
    place(strip, 0, PH - TABH, w, TABH);
    size_chain(w, PH - TABH);
    draw();
}
static void make_panel(int x, int w)
{
    /* a new child window starts at the bottom; Delphi's VCL then raises it over the older ones */
    W = make("hollow", VSTYLE & ~WS_VISIBLE, x, 0, w, PH, P, 0);
    content = make("paint", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, w, PH, W, GREEN);
    SetWindowPos(W, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(W, SW_SHOWNA);
}
static void size_panel(int x, int w) { place(W, x, 0, w, PH); place(content, 0, 0, w, PH); }
static void redraw_all(HWND hwnd) { RedrawWindow(hwnd, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN); }

/* back to the wide document with no panel */
static void reset(void)
{
    if (W) DestroyWindow(W);
    W = content = NULL;
    layout_page(PW);
    pump(400);
    draw();
    pump(200);
}

/* what the panel's place holds in the window's own pixels */
static void report(const char *name)
{
    int green = 0, black = 0, yellow = 0, white = 0, other = 0, total = 0, x, y;
    HDC dc;

    pump(700);                              /* everything that wants to paint, paints */
    if (getenv("PROBE_SETTLE_MS")) pump(atoi(getenv("PROBE_SETTLE_MS")));   /* and kept pictures are let go */
    dc = GetDCEx(mainw, NULL, DCX_CACHE);   /* not clipped by the child windows */
    for (y = 4; y < PH - 4; y += 6) for (x = PW - PANEL + 4; x < PW - 4; x += 6)
    {
        COLORREF c = GetPixel(dc, PX + x, y);
        total++;
        if (c == GREEN) green++;
        else if (c == RGB(0, 0, 0)) black++;
        else if (c == RGB(255, 255, 0)) yellow++;
        else if (c == RGB(255, 255, 255)) white++;
        else other++;
    }
    ReleaseDC(mainw, dc);
    printf("RESULT %s surface green=%d%% black=%d%% yellow=%d%% white=%d%% other=%d%%\n", name, green * 100 / total,
           black * 100 / total, yellow * 100 / total, white * 100 / total, other * 100 / total);
    if (green != total) failures++;
    fflush(stdout);
    if (!getenv("PROBE_SHOTS")) return;
    printf("SHOT %s\n", name); fflush(stdout);
    pump(1100);
}

/* with PROBE_VERBOSE: whether the panel and its child are waiting to be painted, and what
 * the middle of the panel holds */
static void note(const char *tag)
{
    RECT a = {0}, b = {0}, w; HDC dc; COLORREF c; POINT pt = {0, 0};
    BOOL ua, ub;
    if (!getenv("PROBE_VERBOSE")) return;
    ua = GetUpdateRect(W, &a, FALSE); ub = GetUpdateRect(content, &b, FALSE);
    GetClientRect(W, &w); pt.x = w.right / 2; pt.y = w.bottom / 2; MapWindowPoints(W, mainw, &pt, 1);
    dc = GetDCEx(mainw, NULL, DCX_CACHE); c = GetPixel(dc, pt.x, pt.y); ReleaseDC(mainw, dc);
    printf("NOTE %s: panel waits %d (%ld,%ld-%ld,%ld), child waits %d (%ld,%ld-%ld,%ld), middle (%ld,%ld) %08lx",
           tag, ua, a.left, a.top, a.right, a.bottom, ub, b.left, b.top, b.right, b.bottom, pt.x, pt.y, (unsigned long)c);
    dc = GetDC(content); printf(" own dc %08lx", (unsigned long)GetPixel(dc, w.right / 2, w.bottom / 2));
    { RECT box; int kind = GetClipBox(dc, &box); HDC m = GetDCEx(mainw, NULL, DCX_CACHE); int i;
      printf(" clip %d (%ld,%ld-%ld,%ld) top child is %s, row:", kind, box.left, box.top, box.right, box.bottom,
             GetWindow(P, GW_CHILD) == W ? "panel" : GetWindow(P, GW_CHILD) == page ? "page" : "other");
      for (i = 0; i < 10; i++) printf(" %06lx", (unsigned long)GetPixel(m, 150 + i * 90, 298));
      ReleaseDC(mainw, m); }
    ReleaseDC(content, dc);
    dc = GetDCEx(P, NULL, DCX_CACHE); pt.x -= PX; printf(" container dc %08lx\n", (unsigned long)GetPixel(dc, pt.x, pt.y)); ReleaseDC(P, dc);
    fflush(stdout);
}

static int wanted(int argc, char **argv, const char *name)
{
    int i;
    if (argc < 2) return 1;
    for (i = 1; i < argc; i++) if (!strcmp(argv[i], name)) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc = {0};
    RECT r = { 0, 0, CW, CH };

    inst = GetModuleHandleA(NULL);
    wc.hInstance = inst; wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.lpfnWndProc = erase_proc; wc.lpszClassName = "erase"; RegisterClassA(&wc);
    wc.lpfnWndProc = paint_proc; wc.lpszClassName = "paint"; RegisterClassA(&wc);
    wc.lpfnWndProc = hollow_proc; wc.lpszClassName = "hollow"; RegisterClassA(&wc);
    if (getenv("PROBE_RECREATE_CHAIN")) recreate_chain = 1;

    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    mainw = make("erase", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 60, 60, r.right - r.left, r.bottom - r.top, NULL, RGB(255, 0, 255));
    P = make("erase", VSTYLE, PX, 0, PW, PH, mainw, RGB(64, 64, 64));
    /* the page draws nothing itself: its parts cover it (PROBE_PAGE_ERASES: it erases black) */
    page = make(getenv("PROBE_PAGE_ERASES") ? "erase" : "hollow", VSTYLE, 0, 0, PW, PH, P, RGB(0, 0, 0));
    view = make("hollow", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, PW, PH - TABH, page, 0);
    bar = make("paint", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, (PW - BARW) / 2, 8, BARW, 24, page, RGB(255, 255, 0));
    strip = make("paint", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, PH - TABH, PW, TABH, page, RGB(255, 255, 255));
    SetWindowPos(bar, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!getenv("PROBE_NO_D3D") && init_d3d()) make_chain(PW, PH - TABH);
    ShowWindow(mainw, SW_SHOWNOACTIVATE);
    draw();
    printf("ready d3d=%d\n", sc != NULL); fflush(stdout);
    pump(1500);

    /* a new panel is made the size of its parent, then docked at once */
    if (wanted(argc, argv, "new"))
    {
        reset();
        make_panel(0, PW);
        size_panel(PW - PANEL, PANEL); layout_page(PW - PANEL);
        report("new");
    }
    /* the same, but the panel got to paint itself at full size first */
    if (wanted(argc, argv, "new-painted"))
    {
        reset();
        make_panel(0, PW); pump(300);
        size_panel(PW - PANEL, PANEL); layout_page(PW - PANEL);
        report("new-painted");
    }
    /* docked while the container's drawing is paused, everything redrawn afterwards */
    if (wanted(argc, argv, "new-paused"))
    {
        reset();
        SendMessageA(P, WM_SETREDRAW, FALSE, 0);
        make_panel(0, PW);
        size_panel(PW - PANEL, PANEL); layout_page(PW - PANEL);
        SendMessageA(P, WM_SETREDRAW, TRUE, 0);
        redraw_all(P);
        report("new-paused");
    }
    /* made and painted, then docked while paused */
    if (wanted(argc, argv, "painted-paused"))
    {
        reset();
        make_panel(0, PW); pump(300);
        SendMessageA(P, WM_SETREDRAW, FALSE, 0);
        size_panel(PW - PANEL, PANEL); layout_page(PW - PANEL);
        SendMessageA(P, WM_SETREDRAW, TRUE, 0);
        redraw_all(P);
        report("painted-paused");
    }
    /* a panel squeezed to a sliver, widened in place (it runs off its parent), then aligned */
    if (wanted(argc, argv, "sliver"))
    {
        reset();
        make_panel(PW - 20, 20); layout_page(PW - 20); pump(300);
        place(W, PW - 20, 0, PANEL, PH); place(content, 0, 0, PANEL, PH);
        place(W, PW - PANEL, 0, PANEL, PH);
        layout_page(PW - PANEL);
        report("sliver");
    }
    /* the same with the page shrunk first */
    if (wanted(argc, argv, "sliver-page-first"))
    {
        reset();
        make_panel(PW - 20, 20); layout_page(PW - 20); pump(300);
        layout_page(PW - PANEL);
        size_panel(PW - PANEL, PANEL);
        report("sliver-page-first");
    }
    /* a panel that pops out over the document is pinned: the page shrinks beside it */
    if (wanted(argc, argv, "pin"))
    {
        reset();
        make_panel(PW - PANEL, PANEL); pump(400);
        layout_page(PW - PANEL);
        report("pin");
    }
    /* the panel is paused while the view under it goes away and comes back */
    if (wanted(argc, argv, "paused-view-hidden"))
    {
        reset();
        make_panel(PW - PANEL, PANEL); pump(400);
        SendMessageA(W, WM_SETREDRAW, FALSE, 0);
        ShowWindow(view, SW_HIDE); pump_no_paint(50);
        ShowWindow(view, SW_SHOW); draw(); pump_no_paint(50);
        SendMessageA(W, WM_SETREDRAW, TRUE, 0);
        layout_page(PW - PANEL);
        report("paused-view-hidden");
    }
    /* the same, and the panel is redrawn when its pause ends */
    if (wanted(argc, argv, "paused-view-hidden-redrawn"))
    {
        reset();
        make_panel(PW - PANEL, PANEL); pump(400);
        SendMessageA(W, WM_SETREDRAW, FALSE, 0);
        ShowWindow(view, SW_HIDE); pump_no_paint(50);
        ShowWindow(view, SW_SHOW); draw(); pump_no_paint(50);
        SendMessageA(W, WM_SETREDRAW, TRUE, 0);
        redraw_all(W);
        layout_page(PW - PANEL);
        report("paused-view-hidden-redrawn");
    }
    /* a child waiting to be painted when its parent's drawing is paused and resumed */
    if (wanted(argc, argv, "pending-child"))
    {
        reset();
        make_panel(PW - PANEL, PANEL); layout_page(PW - PANEL);
        SetWindowLongPtrA(content, GWLP_USERDATA, RGB(200, 0, 0)); pump(400);   /* painted red */
        SetWindowLongPtrA(content, GWLP_USERDATA, GREEN);
        InvalidateRect(content, NULL, TRUE);
        SendMessageA(W, WM_SETREDRAW, FALSE, 0);
        SendMessageA(W, WM_SETREDRAW, TRUE, 0);
        report("pending-child");
    }
    /* the same with the pause on the container two levels up */
    if (wanted(argc, argv, "pending-grandchild"))
    {
        reset();
        make_panel(PW - PANEL, PANEL); layout_page(PW - PANEL);
        SetWindowLongPtrA(content, GWLP_USERDATA, RGB(200, 0, 0)); pump(400);
        SetWindowLongPtrA(content, GWLP_USERDATA, GREEN);
        InvalidateRect(content, NULL, TRUE);
        SendMessageA(P, WM_SETREDRAW, FALSE, 0);
        SendMessageA(P, WM_SETREDRAW, TRUE, 0);
        report("pending-grandchild");
    }
    /* a new panel appears over the document, not painted yet, and is then moved to its dock
     * after the page has made room: its pixels are copied from where it was */
    if (wanted(argc, argv, "dock-unpainted"))
    {
        reset();
        make_panel(0, PANEL);
        layout_page(PW - PANEL);
        place(W, PW - PANEL, 0, PANEL, PH);
        report("dock-unpainted");
    }
    /* the same, but its drawing was paused and resumed while it was being filled */
    if (wanted(argc, argv, "dock-after-pause"))
    {
        reset();
        make_panel(0, PANEL); note("made");
        SendMessageA(W, WM_SETREDRAW, FALSE, 0); note("paused");
        SendMessageA(W, WM_SETREDRAW, TRUE, 0); note("resumed");
        layout_page(PW - PANEL); note("page shrunk");
        place(W, PW - PANEL, 0, PANEL, PH); note("docked");
        report("dock-after-pause");
    }
    /* and with the usual "invalidate me" afterwards, which does not reach child windows */
    if (wanted(argc, argv, "dock-after-pause-invalidate"))
    {
        reset();
        make_panel(0, PANEL);
        SendMessageA(W, WM_SETREDRAW, FALSE, 0);
        SendMessageA(W, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(W, NULL, TRUE);
        layout_page(PW - PANEL);
        place(W, PW - PANEL, 0, PANEL, PH);
        report("dock-after-pause-invalidate");
    }
    /* a painted panel moved without anything else changing: are its pixels copied, and is
     * it asked to paint again? (PROBE_VERBOSE shows both) */
    if (wanted(argc, argv, "plain-move"))
    {
        reset();
        make_panel(0, PANEL); pump(400); note("painted");
        place(W, 100, 0, PANEL, PH); note("moved 100");
        pump(400);
        layout_page(PW - PANEL); note("page shrunk");
        place(W, PW - PANEL, 0, PANEL, PH); note("docked");
        report("plain-move");
    }
    if (!failures) printf("PANELS OK\n");
    printf("done\n"); fflush(stdout);
    return failures != 0;
}
