/* raise_click_probe: an owned popup is shown with SW_SHOWNA and then brought to the
 * front with SetWindowPos(HWND_TOP, SWP_NOMOVE|SWP_NOSIZE), as Delphi's BringToFront
 * does, which activates it (as on Windows). Then a click in the owner window must make
 * the owner active again, as on Windows. Altium Designer's floating panel container
 * went through this; when the click did not re-activate the main window, Altium later
 * hid the still-active container and failed ("Control 'View...' has no parent window").
 *
 *   raise_click_probe.exe [ms to wait for the click, default 8000]
 * Prints where to click (screen coordinates); the test aid (WINE_MAC_TEST_MOUSE) can do it.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static HWND main_wnd, popup, child;

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ACTIVATE) printf("  WM_ACTIVATE %s %s\n", h == main_wnd ? "main " : "popup", LOWORD(w) ? "active" : "inactive");
    if (m == WM_LBUTTONDOWN) printf("  WM_LBUTTONDOWN %s\n", h == main_wnd ? "main" : h == child ? "child" : "popup");
    return DefWindowProcW(h, m, w, l);
}

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do { while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(5); }
    while (GetTickCount() < end);
}

static const char *name(HWND h) { return h == main_wnd ? "main" : h == popup ? "popup" : h ? "other" : "none"; }

int main(int argc, char **argv)
{
    int wait = argc > 1 ? atoi(argv[1]) : 8000, bad = 0;
    WNDCLASSW wc = {0};
    RECT r;

    setvbuf(stdout, NULL, _IONBF, 0);
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"RaiseClickProbe";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    main_wnd = CreateWindowW(L"RaiseClickProbe", L"main", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE,
                             100, 100, 700, 500, NULL, NULL, wc.hInstance, NULL);
    /* like Altium's docked Projects panel: a child window filling part of the main window */
    child = CreateWindowW(L"RaiseClickProbe", L"panel", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 10, 250, 400,
                          main_wnd, NULL, wc.hInstance, NULL);
    popup = CreateWindowExW(WS_EX_WINDOWEDGE, L"RaiseClickProbe", L"popup",
                            WS_POPUP | WS_BORDER | WS_THICKFRAME | WS_SYSMENU, 450, 300, 300, 200,
                            main_wnd, NULL, wc.hInstance, NULL);
    SetForegroundWindow(main_wnd);
    pump(1000);
    printf("start: active %s\n", name(GetActiveWindow()));

    ShowWindow(popup, SW_SHOWNA);
    SetWindowPos(popup, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    pump(800);
    printf("after SW_SHOWNA + BringToFront: active %s\n", name(GetActiveWindow()));

    GetWindowRect(child, &r);
    printf("CLICK %ld %ld\n", (r.left + r.right) / 2, (r.top + r.bottom) / 2);
    pump(wait);
    printf("after the click in the main window: active %s\n", name(GetActiveWindow()));
    if (GetActiveWindow() != main_wnd) { printf("CLICK DID NOT ACTIVATE MAIN (wrong)\n"); bad++; }
    else printf("RAISE CLICK OK\n");
    return bad;
}
