/* What a program receives when the user quits it from the Mac (Command-Q, the app menu, the
 * Dock): one main window that logs WM_QUERYENDSESSION, WM_ENDSESSION and WM_CLOSE, and ends
 * when it is closed. With WINE_MAC_QUIT_CLOSES_WINDOWS=1 (patch 41) quitting should arrive as
 * WM_CLOSE, as a click on the window's close button would: prints "QUIT BY WM_CLOSE".
 *   quit_probe.exe [seconds]   (gives up after the given time, default 20) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static HWND main_window;

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_QUERYENDSESSION: printf("WM_QUERYENDSESSION flags %#lx\n", (unsigned long)lp); fflush(stdout); return TRUE;
    case WM_ENDSESSION: printf("WM_ENDSESSION %d (quit by end of session)\n", (int)wp); fflush(stdout); return 0;
    case WM_CLOSE:
        if (hwnd != main_window) { printf("WM_CLOSE to the panel (wrong)\n"); fflush(stdout); return 0; }
        printf("QUIT BY WM_CLOSE\n"); fflush(stdout); DestroyWindow(hwnd); return 0;
    case WM_DESTROY: if (hwnd == main_window) PostQuitMessage(0); return 0;
    case WM_TIMER: printf("timed out\n"); fflush(stdout); PostQuitMessage(1); return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int main(int argc, char **argv)
{
    WNDCLASSA wc = {0};
    HWND hwnd, owned;
    MSG msg;

    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "QuitProbe";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassA(&wc);
    main_window = hwnd = CreateWindowA("QuitProbe", "Quit probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 400, 300, NULL, NULL, wc.hInstance, NULL);
    /* an owned tool window, like a floating panel: it must not be closed on its own */
    owned = CreateWindowExA(WS_EX_TOOLWINDOW, "QuitProbe", "Panel", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 520, 100, 200, 200, hwnd, NULL, wc.hInstance, NULL);
    (void)owned;
    SetTimer(hwnd, 1, (argc > 1 ? atoi(argv[1]) : 20) * 1000, NULL);
    printf("main window %p\n", hwnd); fflush(stdout);
    while (GetMessageA(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    printf("exiting\n");
    return 0;
}
