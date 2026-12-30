/* What is seen of a Direct3D view when other windows of its top-level window change.
 * The view is drawn once (red) and never again, as a WPF page that does not change, so
 * its place, its clipping and whether it is shown at all depend on the driver following
 * the window operations around it. win32u has the driver look at a window's client
 * surfaces again after each window operation; since patch 57 only at those the operation
 * can concern. Every case here is an operation that does concern the view.
 *
 *   view_clip_probe.exe            (run by env/view_clip_test.sh, which photographs it)
 *
 * Layout in a magenta window of 1000x600: at 100,60 a yellow holder of 400x400 with the
 * view two windows deep (its own GDI colour is blue: blue on screen means the view is
 * gone); at 500,60 a second yellow holder; a green panel, sibling of the holders.
 * Prints "SHOT <case>" when a case is set up; the areas L (left half of the first holder),
 * R (its right half) and B (the second holder) should then show:
 *   base        red red        the view
 *   cover       red green      the panel is shown over the right half
 *   uncover     red red        and hidden again
 *   slide       red green      the panel, shown elsewhere, moves over the right half
 *   slideback   red red        and away
 *   grow        red green      the panel next to the view is made wider, over it
 *   shrink      red red        and narrower
 *   under       red red        the panel over the right half, but below the holder
 *   raise       red green      raised above it (no move, no size)
 *   lower       red red        and lowered
 *   hidemove    red green      the panel moved while hidden, then shown
 *   hidden      yellow yellow  a window between holder and view is hidden
 *   shown       red red        and shown
 *   moved       magenta magenta red   the holder moves over the second one
 *   movedback   red red yellow
 *   reparent    yellow yellow red     the view's parent goes to the second holder
 *   reparentback red red yellow
 * Build: x86_64-w64-mingw32-gcc view_clip_probe.c -o view_clip_probe.exe -ld3d9 -lgdi32 -luser32 */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>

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
    if (msg == WM_NCCREATE) SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTA *)lp)->lpCreateParams);
    if (msg == WM_ERASEBKGND)
    {
        RECT r; HBRUSH b = CreateSolidBrush(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        GetClientRect(hwnd, &r); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static HWND child(HWND parent, int x, int y, int w, int h, COLORREF colour, BOOL visible)
{
    HWND hwnd = CreateWindowExA(0, "view_clip", "", WS_CHILD | (visible ? WS_VISIBLE : 0) | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                x, y, w, h, parent, NULL, GetModuleHandleA(NULL), (void *)(ULONG_PTR)colour);
    return hwnd;
}

static void shot(const char *name)
{
    pump(500);
    printf("SHOT %s\n", name); fflush(stdout);
    pump(1200);
}

int main(void)
{
    const UINT keep = SWP_NOZORDER | SWP_NOACTIVATE;
    WNDCLASSA wc = {0}; RECT r = { 0, 0, 1000, 600 }; HWND top, holder, holder2, mid, inner, view, panel;
    IDirect3D9Ex *d3d = NULL; IDirect3DDevice9Ex *dev = NULL; D3DPRESENT_PARAMETERS pp = {0}; HRESULT hr;

    wc.hInstance = GetModuleHandleA(NULL); wc.hCursor = LoadCursorA(NULL, (const char *)IDC_ARROW);
    wc.lpfnWndProc = proc; wc.lpszClassName = "view_clip"; RegisterClassA(&wc);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    top = CreateWindowExA(0, "view_clip", "view clip probe", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                          120, 120, r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, (void *)(ULONG_PTR)RGB(255, 0, 255));
    ShowWindow(top, SW_SHOWNOACTIVATE);

    holder2 = child(top, 500, 60, 400, 400, RGB(255, 255, 0), TRUE);
    holder = child(top, 100, 60, 400, 400, RGB(255, 255, 0), TRUE);
    mid = child(holder, 0, 0, 400, 400, RGB(255, 255, 0), TRUE);
    inner = child(mid, 0, 0, 400, 400, RGB(0, 0, 255), TRUE);
    view = child(inner, 0, 0, 400, 400, RGB(0, 0, 255), TRUE);
    panel = child(top, 300, 60, 200, 400, RGB(0, 255, 0), FALSE);
    SetWindowPos(holder, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    pump(500);

    if (FAILED(hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d))) { printf("Direct3DCreate9Ex FAILED %08lx\n", hr); return 1; }
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferWidth = 400; pp.BackBufferHeight = 400; pp.hDeviceWindow = view;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    if (FAILED(hr = IDirect3D9Ex_CreateDeviceEx(d3d, 0, D3DDEVTYPE_HAL, view,
            D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &pp, NULL, &dev)))
    { printf("CreateDeviceEx FAILED %08lx\n", hr); return 1; }
    IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xffff0000, 1, 0);
    if (FAILED(hr = IDirect3DDevice9Ex_PresentEx(dev, NULL, NULL, NULL, NULL, 0))) { printf("Present FAILED %08lx\n", hr); return 1; }
    printf("ready\n"); fflush(stdout);
    shot("base");

    ShowWindow(panel, SW_SHOWNA);                                   shot("cover");
    ShowWindow(panel, SW_HIDE);                                     shot("uncover");

    SetWindowPos(panel, 0, 600, 480, 200, 100, keep | SWP_SHOWWINDOW); pump(300);
    SetWindowPos(panel, 0, 300, 60, 200, 400, keep);                shot("slide");
    SetWindowPos(panel, 0, 600, 480, 200, 100, keep);               shot("slideback");

    SetWindowPos(panel, 0, 500, 480, 100, 100, keep); pump(300);
    SetWindowPos(panel, 0, 300, 60, 300, 520, keep);                shot("grow");
    SetWindowPos(panel, 0, 500, 480, 100, 100, keep);               shot("shrink");

    SetWindowPos(panel, HWND_BOTTOM, 300, 60, 200, 400, SWP_NOACTIVATE); shot("under");
    SetWindowPos(panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); shot("raise");
    SetWindowPos(panel, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); shot("lower");
    SetWindowPos(panel, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    ShowWindow(panel, SW_HIDE);
    SetWindowPos(panel, 0, 600, 480, 200, 100, keep); pump(300);
    SetWindowPos(panel, 0, 300, 60, 200, 400, keep); pump(300);     /* hidden: nobody is told */
    ShowWindow(panel, SW_SHOWNA);                                   shot("hidemove");
    ShowWindow(panel, SW_HIDE);

    ShowWindow(mid, SW_HIDE);                                       shot("hidden");
    ShowWindow(mid, SW_SHOWNA);                                     shot("shown");

    SetWindowPos(holder, 0, 500, 60, 0, 0, keep | SWP_NOSIZE);      shot("moved");
    SetWindowPos(holder, 0, 100, 60, 0, 0, keep | SWP_NOSIZE);      shot("movedback");

    SetParent(inner, holder2);                                      shot("reparent");
    SetParent(inner, mid);                                          shot("reparentback");

    IDirect3DDevice9Ex_Release(dev); IDirect3D9Ex_Release(d3d);
    printf("done\n"); fflush(stdout);
    DestroyWindow(top);
    return 0;
}
