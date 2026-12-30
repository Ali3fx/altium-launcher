/* What a window operation costs in a window that also holds Direct3D views.
 * Altium Designer rebuilds a dock (pin, unpin, a tab switch) with hundreds of SetWindowPos,
 * ShowWindow and SetParent calls on plain windows. After each one win32u has the driver look
 * at every OpenGL/Direct3D surface of the top-level window again (update_client_surfaces),
 * so the cost of one plain window operation grows with the number of views in the window.
 *
 *   winpos_bench.exe [views [children [depth]]]     default 8 views, 60 children, depth 6
 *
 * Makes a main window with <children> plain child windows, <views> panels each nested
 * <depth> windows deep with a Direct3D 9Ex swap chain of their own on one device (as WPF
 * does it) and one frame presented, then times, on plain children only:
 *   move     SetWindowPos by one pixel            x 400
 *   size     SetWindowPos to another size         x 400
 *   show     ShowWindow hide, then show           x 200 pairs
 *   parent   SetParent to another child and back  x 100 pairs
 * and prints the time per call in microseconds. Run it with 0 views for the baseline.
 * Build: x86_64-w64-mingw32-gcc winpos_bench.c -o winpos_bench.exe -ld3d9 -lgdi32 -luser32 */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        Sleep(5);
    } while ((int)(end - GetTickCount()) > 0);
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND)
    {
        RECT r; HBRUSH b = CreateSolidBrush(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        GetClientRect(hwnd, &r); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static double now_us(void)
{
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e6 / f.QuadPart;
}

static HWND child(HWND parent, int x, int y, int w, int h, COLORREF colour)
{
    HWND hwnd = CreateWindowExA(0, "winpos_bench", "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                x, y, w, h, parent, NULL, GetModuleHandleA(NULL), NULL);
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, colour);
    return hwnd;
}

int main(int argc, char **argv)
{
    int views = argc > 1 ? atoi(argv[1]) : 8, children = argc > 2 ? atoi(argv[2]) : 60, depth = argc > 3 ? atoi(argv[3]) : 6;
    WNDCLASSA wc = {0}; RECT r = { 0, 0, 1200, 800 }; HWND top, *kids, *panels, spare;
    IDirect3D9Ex *d3d = NULL; IDirect3DDevice9Ex *dev = NULL; IDirect3DSwapChain9 **chains;
    int i, j, drawn = 0; double t;

    wc.hInstance = GetModuleHandleA(NULL); wc.hCursor = LoadCursorA(NULL, (const char *)IDC_ARROW);
    wc.lpfnWndProc = proc; wc.lpszClassName = "winpos_bench"; RegisterClassA(&wc);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    top = CreateWindowExA(0, "winpos_bench", "winpos bench", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                          80, 80, r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    SetWindowLongPtrA(top, GWLP_USERDATA, RGB(60, 60, 60));
    ShowWindow(top, SW_SHOWNOACTIVATE);

    kids = calloc(children + 1, sizeof(*kids)); panels = calloc(views + 1, sizeof(*panels)); chains = calloc(views + 1, sizeof(*chains));
    for (i = 0; i < children; i++)
        kids[i] = child(top, 10 + (i % 12) * 48, 420 + (i / 12) * 44, 40, 36, RGB(90, 120, 90 + i));
    spare = child(top, 700, 420, 300, 200, RGB(120, 90, 90));
    for (i = 0; i < views; i++)
    {
        HWND parent = top;
        /* a view sits several windows deep, like a WPF page in its hosts */
        for (j = 0; j < depth; j++)
            parent = child(parent, j ? 0 : 10 + (i % 8) * 146, j ? 0 : 10 + (i / 8) * 130, 140, 120, RGB(40, 40, 90));
        panels[i] = parent;
    }
    pump(400);

    if (views)
    {
        D3DPRESENT_PARAMETERS pp = {0};
        if (FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d))) { printf("Direct3DCreate9Ex FAILED\n"); return 1; }
        pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_A8R8G8B8;
        pp.BackBufferWidth = 1; pp.BackBufferHeight = 1; pp.hDeviceWindow = panels[0];
        pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
        if (FAILED(IDirect3D9Ex_CreateDeviceEx(d3d, 0, D3DDEVTYPE_HAL, panels[0],
                D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &pp, NULL, &dev)))
        { printf("CreateDeviceEx FAILED\n"); return 1; }
        for (i = 0; i < views; i++)
        {
            IDirect3DSurface9 *bb;
            pp.SwapEffect = D3DSWAPEFFECT_COPY; pp.BackBufferWidth = 140; pp.BackBufferHeight = 120; pp.hDeviceWindow = panels[i];
            if (FAILED(IDirect3DDevice9Ex_CreateAdditionalSwapChain(dev, &pp, &chains[i]))) { printf("swap chain %d FAILED\n", i); continue; }
            IDirect3DSwapChain9_GetBackBuffer(chains[i], 0, D3DBACKBUFFER_TYPE_MONO, &bb);
            IDirect3DDevice9Ex_SetRenderTarget(dev, 0, bb);
            IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff2060c0, 1, 0);
            if (SUCCEEDED(IDirect3DSwapChain9_Present(chains[i], NULL, NULL, panels[i], NULL, 0))) drawn++;
            IDirect3DSurface9_Release(bb);
        }
    }
    pump(600);
    printf("views %d (drawn %d), plain children %d, depth %d\n", views, drawn, children, depth); fflush(stdout);

    t = now_us();
    for (i = 0; i < 400; i++)
        SetWindowPos(kids[i % children], 0, 10 + (i % 12) * 48 + (i / children) % 2, 420 + ((i % children) / 12) * 44, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    printf("move    %7.0f us per call\n", (now_us() - t) / 400); fflush(stdout);
    pump(200);

    t = now_us();
    for (i = 0; i < 400; i++)
        SetWindowPos(kids[i % children], 0, 0, 0, 40 - (i / children) % 2, 36, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    printf("size    %7.0f us per call\n", (now_us() - t) / 400); fflush(stdout);
    pump(200);

    t = now_us();
    for (i = 0; i < 200; i++) { ShowWindow(kids[i % children], SW_HIDE); ShowWindow(kids[i % children], SW_SHOWNA); }
    printf("show    %7.0f us per call\n", (now_us() - t) / 400); fflush(stdout);
    pump(200);

    t = now_us();
    for (i = 0; i < 100; i++) { SetParent(kids[i % children], spare); SetParent(kids[i % children], top); }
    printf("parent  %7.0f us per call\n", (now_us() - t) / 200); fflush(stdout);
    pump(200);

    for (i = 0; i < views; i++) if (chains[i]) IDirect3DSwapChain9_Release(chains[i]);
    if (dev) IDirect3DDevice9Ex_Release(dev);
    if (d3d) IDirect3D9Ex_Release(d3d);
    printf("done\n"); fflush(stdout);
    DestroyWindow(top);
    return 0;
}
