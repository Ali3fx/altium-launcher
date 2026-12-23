/* The ways Altium Designer rebuilds parts of its main window, as seen in traces and
 * screen recordings of it, each of which showed black (or white) for a while under Wine:
 *
 *   ui_churn_probe.exe panel     a side panel: each document has its own panel contents,
 *                                parked on the desktop as a hidden window. A switch hides
 *                                the panel's container (Windows erases the dock there at
 *                                once, black), destroys it, makes a new one, moves the other
 *                                contents in and shows it; the contents draw 300 ms later.
 *   ui_churn_probe.exe doc       document tabs: a Direct3D page (red or blue) with a GDI
 *                                tool bar over it, and a GDI page (green) with a search box.
 *                                Leaving the GDI page hides its parts one by one, each hide
 *                                erasing black; the Direct3D page is shown and drawn 700 ms
 *                                later and its tool bar 300 ms after that. Entering the GDI page draws the
 *                                search box at once and the rest 600 ms later.
 *   ui_churn_probe.exe startup   a main window that is shown, maximized 25 ms later, and
 *                                then built over three and a half seconds: white, then
 *                                black parts, then the panels, then the document.
 *
 * Prints "ready", "STEP ..." lines and "done". env/glitch_test.sh records the window and
 * prints what each part of it showed, and for how long.
 * Build: probes/build.sh ui_churn_probe */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 640
#define H 400
static DWORD start;
static HINSTANCE inst;

static void mark(const char *what) { printf("t=%lu %s\n", GetTickCount() - start, what); fflush(stdout); }
static void pump(int ms)
{
    MSG m; DWORD end = GetTickCount() + ms;
    while ((int)(end - GetTickCount()) > 0) { while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(5); }
}
/* everything but painting, as a program busy with its own work does */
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

/* a window that erases with the colour in its user data and paints nothing else */
static LRESULT CALLBACK erase_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) { fill(hwnd, (HDC)wp, (COLORREF)GetWindowLongPtrA(hwnd, GWLP_USERDATA)); return 1; }
    if (msg == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(hwnd, &ps); EndPaint(hwnd, &ps); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}
/* a window that never erases and paints the colour in its user data */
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
/* a window that erases black and paints the colour in its user data later, as a form full
 * of controls does */
static LRESULT CALLBACK late_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) { fill(hwnd, (HDC)wp, RGB(0, 0, 0)); return 1; }
    return paint_proc(hwnd, msg, wp, lp);
}
/* a Direct3D view paints nothing with GDI */
static LRESULT CALLBACK d3d_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) { ValidateRect(hwnd, NULL); return 0; }
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcA(hwnd, msg, wp, lp);
}
static HWND make(const char *cls, DWORD style, int x, int y, int w, int h, HWND parent, COLORREF colour)
{
    HWND hwnd = CreateWindowA(cls, cls, style, x, y, w, h, parent, NULL, inst, NULL);
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, colour);
    return hwnd;
}
static void register_classes(void)
{
    WNDCLASSA wc = {0};
    wc.hInstance = inst; wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.lpfnWndProc = erase_proc; wc.lpszClassName = "erase"; RegisterClassA(&wc);
    wc.lpfnWndProc = paint_proc; wc.lpszClassName = "paint"; RegisterClassA(&wc);
    wc.lpfnWndProc = late_proc; wc.lpszClassName = "late"; RegisterClassA(&wc);
    wc.lpfnWndProc = d3d_proc; wc.lpszClassName = "d3dview"; RegisterClassA(&wc);
}

/* ---- panel ---- */
/* early: the dock is erased black as soon as the container is hidden. Otherwise (what
 * Altium does) hiding the container changes nothing on screen; the black comes 160 ms
 * later, when the new container is shown and its contents are erased, and by then the
 * window has been flushed with the old picture still in place. */
static int run_panel(int early)
{
    const char *frame = early ? "erase" : "paint", *form = early ? "paint" : "late";
    HWND main, dock, container, content[2]; int i, cur = 0;

    main = make("erase", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 60, 60, W + 16, H + 39, NULL, RGB(0, 0, 0));
    dock = make(frame, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, W, H, main, RGB(0, 0, 0));
    container = make(frame, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, W, H, dock, RGB(0, 0, 0));
    for (i = 0; i < 2; i++)
    {
        content[i] = make(form, WS_CHILD | WS_CLIPCHILDREN, 0, 0, W, H, main, i ? RGB(0, 0, 255) : RGB(0, 200, 0));
        SetParent(content[i], NULL);    /* parked on the desktop, hidden */
    }
    SetParent(content[0], container); ShowWindow(content[0], SW_SHOW); ShowWindow(container, SW_SHOW);
    ShowWindow(main, SW_SHOW);
    start = GetTickCount(); printf("ready\n"); fflush(stdout);
    pump(2500);
    for (i = 0; i < 4; i++)
    {
        int next = !cur;
        mark(next ? "STEP panel to blue" : "STEP panel to green");
        ShowWindow(container, SW_HIDE);                 /* early: the dock is erased here, black */
        SetWindowLongA(content[cur], GWL_STYLE, GetWindowLongA(content[cur], GWL_STYLE) & ~WS_VISIBLE);
        SetParent(content[cur], NULL);
        DestroyWindow(container);
        container = make(frame, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, W, H, dock, RGB(0, 0, 0));
        SetParent(content[next], container);
        ShowWindow(content[next], SW_SHOW);
        if (early) Sleep(160);
        else
        {
            /* other drawing in the window whose bounds take in the panel; it gets to the screen */
            HDC dc = GetDC(main); RECT r;
            SetRect(&r, 0, 0, 3, 3); FillRect(dc, &r, GetStockObject(GRAY_BRUSH));
            SetRect(&r, W - 3, H - 3, W, H); FillRect(dc, &r, GetStockObject(GRAY_BRUSH));
            ReleaseDC(main, dc);
            pump_no_paint(160);
        }
        ShowWindow(container, SW_SHOW);                 /* late: the contents are erased here, black */
        pump_no_paint(30);                              /* other work; the black gets to the screen */
        Sleep(300);
        pump(1700);                                     /* now the contents are painted */
        cur = next;
    }
    mark("done");
    return 0;
}

/* ---- doc ---- */
static ID3D11Device *device; static ID3D11DeviceContext *context; static IDXGIFactory *dxgi;
struct page { HWND page, view, bar, grid, search; IDXGISwapChain *sc; ID3D11RenderTargetView *rtv; float colour[4]; const char *name; };

static void make_swap_chain(struct page *p)
{
    DXGI_SWAP_CHAIN_DESC sd = {0}; ID3D11Texture2D *back;
    sd.BufferDesc.Width = W; sd.BufferDesc.Height = H; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2;
    sd.OutputWindow = p->view; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &p->sc);
    IDXGISwapChain_GetBuffer(p->sc, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, NULL, &p->rtv);
    ID3D11Texture2D_Release(back);
}
static int init_d3d(void)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0, got; IDXGIDevice *dd; IDXGIAdapter *ad;
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) return 0;
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);
    return 1;
}
static void draw(struct page *p)
{
    ID3D11DeviceContext_ClearRenderTargetView(context, p->rtv, p->colour);
    IDXGISwapChain_Present(p->sc, 0, 0);
}
static void make_d3d_page(struct page *p, HWND area, const char *name, float r, float b)
{
    p->name = name; p->colour[0] = r; p->colour[2] = b; p->colour[3] = 1;
    p->page = make("erase", WS_CHILD | WS_CLIPCHILDREN, 0, 0, W, H, area, RGB(0, 0, 0));
    p->view = make("d3dview", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, W, H, p->page, 0);
    p->bar = make("paint", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 220, 8, 200, 24, p->page, RGB(255, 255, 0));
    SetWindowPos(p->bar, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    make_swap_chain(p);
}
/* late: the page is only shown once the program has loaded the document, as Altium does
 * coming from a GDI page; otherwise at once, drawing its first frame after the same wait */
static void show_d3d(struct page *on, int late)
{
    if (!late) ShowWindow(on->page, SW_SHOW);
    pump_no_paint(30); Sleep(670);
    if (late) ShowWindow(on->page, SW_SHOW);
    draw(on); mark("drawn");
    pump_no_paint(30); Sleep(270);      /* the tool bar is painted later still */
    pump(1500);
}
static int run_doc(void)
{
    struct page red = {0}, blue = {0}, green = {0}; HWND main, area;

    main = make("erase", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 60, 60, W + 16, H + 39, NULL, RGB(0, 0, 0));
    area = make("erase", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, W, H, main, RGB(0, 0, 0));
    if (!init_d3d()) return 1;
    make_d3d_page(&red, area, "red", 1, 0); make_d3d_page(&blue, area, "blue", 0, 1);
    green.name = "green";
    green.page = make("erase", WS_CHILD | WS_CLIPCHILDREN, 0, 0, W, H, area, RGB(0, 0, 0));
    green.grid = make("paint", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 40, W, H - 40, green.page, RGB(0, 200, 0));
    green.search = make("paint", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 520, 8, 100, 24, green.page, RGB(255, 255, 255));
    make("paint", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 500, 40, green.page, RGB(0, 200, 0));

    ShowWindow(main, SW_SHOW);
    start = GetTickCount(); printf("ready\n"); fflush(stdout);
    ShowWindow(red.page, SW_SHOW); draw(&red); pump(2500);

    mark("STEP red to blue");           /* Direct3D to Direct3D: only the tool bar is at risk */
    ShowWindow(red.page, SW_HIDE); show_d3d(&blue, 0);

    mark("STEP blue to green");         /* Direct3D to GDI: search box at once, the rest late */
    ShowWindow(blue.page, SW_HIDE);
    ShowWindow(green.page, SW_SHOW);
    UpdateWindow(green.search);
    pump_no_paint(30); Sleep(570);
    pump(1500);

    mark("STEP green to red");          /* GDI to Direct3D: the parts are hidden one by one */
    ShowWindow(green.grid, SW_HIDE);
    pump_no_paint(30);
    ShowWindow(green.page, SW_HIDE);
    ShowWindow(green.grid, SW_SHOW);    /* under the hidden page: ready for next time */
    show_d3d(&red, 1);

    mark("STEP red to green");
    ShowWindow(red.page, SW_HIDE);
    ShowWindow(green.page, SW_SHOW);
    UpdateWindow(green.search);
    pump_no_paint(30); Sleep(570);
    pump(1500);
    mark("done");
    return 0;
}

/* ---- startup ---- */
static int run_startup(void)
{
    RECT work; HWND main, left, right, doc, backdrop; struct page home = {0};

    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    /* something of the probe's own to record before the main window appears */
    backdrop = make("erase", WS_POPUP, work.left, work.top, work.right - work.left, work.bottom - work.top, NULL, RGB(90, 60, 120));
    ShowWindow(backdrop, SW_SHOWNOACTIVATE);
    printf("ready\n"); fflush(stdout);
    pump(3000);
    main = make("erase", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, work.left, work.top,
                work.right - work.left, work.bottom - work.top, NULL, RGB(255, 255, 255));
    SetWindowPos(main, 0, 57, 43, (work.right - work.left) * 61 / 100, (work.bottom - work.top) * 75 / 100, SWP_NOZORDER | SWP_NOACTIVATE);
    start = GetTickCount();
    mark("STEP show");
    SetWindowPos(main, 0, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    Sleep(25);
    ShowWindow(main, SW_SHOWMAXIMIZED);
    pump(300);                                          /* all white */
    {
        RECT c; int w, h;
        GetClientRect(main, &c); w = c.right; h = c.bottom;
        /* a Direct3D view in the middle, as Altium's Home page is there early (yellow) */
        if (init_d3d())
        {
            home.colour[0] = home.colour[1] = home.colour[3] = 1;
            home.view = make("d3dview", WS_CHILD | WS_VISIBLE, w / 4, h / 10, 640, 400, main, 0);
            make_swap_chain(&home); draw(&home);
        }
        pump(1200);
        left = make("paint", WS_CHILD | WS_VISIBLE, 0, 0, w / 5, h, main, RGB(0, 200, 0));
        right = make("erase", WS_CHILD | WS_VISIBLE, w * 4 / 5, 0, w - w * 4 / 5, h, main, RGB(0, 0, 0));
        pump(500);                                      /* left panel drawn, right one black */
        if (home.view) DestroyWindow(home.view);
        doc = make("erase", WS_CHILD | WS_VISIBLE, w / 5, 0, w * 3 / 5, h, main, RGB(0, 0, 0));
        pump(900);                                      /* the document area black too */
        DestroyWindow(right);
        right = make("paint", WS_CHILD | WS_VISIBLE, w * 4 / 5, 0, w - w * 4 / 5, h, main, RGB(0, 0, 255));
        pump(900);
        DestroyWindow(doc);
        doc = make("paint", WS_CHILD | WS_VISIBLE, w / 5, 0, w * 3 / 5, h, main, RGB(255, 0, 0));
        mark("STEP built");
        pump(3000);
    }
    mark("done");
    return 0;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "panel";
    inst = GetModuleHandleA(NULL);
    register_classes();
    if (!strcmp(mode, "panel")) return run_panel(0);
    if (!strcmp(mode, "panel-early")) return run_panel(1);
    if (!strcmp(mode, "doc")) return run_doc();
    if (!strcmp(mode, "startup")) return run_startup();
    fprintf(stderr, "usage: ui_churn_probe.exe panel|doc|startup\n");
    return 2;
}
