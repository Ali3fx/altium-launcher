/* What the screen shows while a program rebuilds a docked panel with its drawing paused,
 * as Altium Designer does with its panel docks at every document tab switch: it sends
 * WM_SETREDRAW FALSE to the dock, replaces the panel's windows, sends WM_SETREDRAW TRUE
 * and repaints. While the dock is paused its parent no longer leaves it out when painting,
 * so anything the parent paints lands on the dock (here: black, as Altium's main window
 * showed). On Windows the screen keeps the dock's old picture until it has been repainted.
 * The dock fills the window. Its panel is four blocks, green and blue in turn; each block
 * takes a while to paint, so a repaint shows up piece by piece.
 *   panel_pause_probe.exe [<ms per block>]   (default 80)
 * Record it with env/tab_flash_test.sh (PROBE=panel_pause_probe): a correct run shows
 * green and blue only, no BLACK and no long "mixed".
 * Build: probes/build.sh panel_pause_probe */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#define W 640
#define H 400
static HWND main_window, dock, blocks[4];
static int block_ms = 80, colour;   /* 0 green, 1 blue */
static DWORD start;

static void mark(const char *what)
{
    printf("%5lu %s\n", GetTickCount() - start, what);
    fflush(stdout);
}

static LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND)
    {
        RECT r; GetClientRect(hwnd, &r);
        FillRect((HDC)wp, &r, GetStockObject(BLACK_BRUSH));
        return 1;
    }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK dock_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) return 1;   /* its panel covers it */
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK block_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps; RECT r; HDC dc = BeginPaint(hwnd, &ps);
        HBRUSH b = CreateSolidBrush(GetWindowLongPtrA(hwnd, GWLP_USERDATA) ? RGB(20, 20, 230) : RGB(20, 200, 20));
        GetClientRect(hwnd, &r); FillRect(dc, &r, b); DeleteObject(b);
        Sleep(block_ms);   /* a slow control */
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void make_blocks(void)
{
    int i;
    for (i = 0; i < 4; i++)
    {
        blocks[i] = CreateWindowA("pp_block", "", WS_CHILD | WS_VISIBLE, 0, i * H / 4, W, H / 4, dock, NULL, NULL, NULL);
        SetWindowLongPtrA(blocks[i], GWLP_USERDATA, colour);
    }
}

static void pump(DWORD ms)
{
    DWORD until = GetTickCount() + ms; MSG msg;
    while ((int)(until - GetTickCount()) > 0)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        Sleep(10);
    }
}

static void rebuild(void)
{
    int i;
    char text[64];

    colour = !colour;
    snprintf(text, sizeof(text), "STEP rebuild to %s", colour ? "blue" : "green"); mark(text);
    SendMessageA(dock, WM_SETREDRAW, FALSE, 0);
    for (i = 0; i < 4; i++) DestroyWindow(blocks[i]);
    /* something makes the main window repaint meanwhile; the paused dock is not left out */
    InvalidateRect(main_window, NULL, TRUE);
    UpdateWindow(main_window);
    pump(600);               /* building the new panel, handling messages now and then */
    make_blocks();
    SendMessageA(dock, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(dock, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
    mark("resumed");
}

int main(int argc, char **argv)
{
    WNDCLASSA wc = {0};
    int step;

    if (argc > 1) block_ms = atoi(argv[1]);
    start = GetTickCount();
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.lpfnWndProc = main_proc; wc.lpszClassName = "pp_main"; RegisterClassA(&wc);
    wc.lpfnWndProc = dock_proc; wc.lpszClassName = "pp_dock"; RegisterClassA(&wc);
    wc.lpfnWndProc = block_proc; wc.lpszClassName = "pp_block"; RegisterClassA(&wc);
    main_window = CreateWindowA("pp_main", "panel pause probe", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                60, 60, W + 16, H + 39, NULL, NULL, NULL, NULL);
    dock = CreateWindowA("pp_dock", "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, W, H, main_window, NULL, NULL, NULL);
    colour = 0;
    make_blocks();
    ShowWindow(main_window, SW_SHOW);
    UpdateWindow(main_window);
    pump(1500);
    printf("ready\n"); fflush(stdout);
    pump(1500);
    for (step = 0; step < 4; step++) { rebuild(); pump(1800); }
    DestroyWindow(main_window);
    return 0;
}
