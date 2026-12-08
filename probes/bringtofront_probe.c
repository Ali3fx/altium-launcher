/* bringtofront_probe: does SetWindowPos(HWND_TOP, SWP_NOMOVE|SWP_NOSIZE) - Delphi's
 * BringToFront - activate an owned popup that is already visible and was shown with
 * SW_SHOWNA? Run on Windows and on Wine and compare. Altium Designer brings its floating
 * panel container to the front this way after the Open Project dialog closes, then hides
 * it; if the container is active at that point, Altium fails with "Control 'View...' has
 * no parent window".
 *
 *   bringtofront_probe.exe
 */
#include <windows.h>
#include <stdio.h>

static HWND main_wnd, popup;

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ACTIVATE) printf("    WM_ACTIVATE %s %s\n", h == main_wnd ? "main " : "popup", LOWORD(w) ? "active" : "inactive");
    return DefWindowProcW(h, m, w, l);
}

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do { while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(5); }
    while (GetTickCount() < end);
}

static const char *name(HWND h) { return h == main_wnd ? "main" : h == popup ? "popup" : h ? "other" : "none"; }

static void run(const char *title, BOOL showna_first, BOOL owner_disabled)
{
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"BringToFrontProbe";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    main_wnd = CreateWindowW(L"BringToFrontProbe", L"main", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                             100, 100, 700, 500, NULL, NULL, wc.hInstance, NULL);
    popup = CreateWindowExW(WS_EX_WINDOWEDGE, L"BringToFrontProbe", L"popup",
                            WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_BORDER | WS_SYSMENU | WS_THICKFRAME,
                            400, 300, 300, 200, main_wnd, NULL, wc.hInstance, NULL);
    SetForegroundWindow(main_wnd);
    pump(800);
    printf("%s\n  start: active %s, foreground %s\n", title, name(GetActiveWindow()), name(GetForegroundWindow()));
    if (owner_disabled) EnableWindow(main_wnd, FALSE);
    if (showna_first) { ShowWindow(popup, SW_SHOWNA); pump(300); printf("  after SW_SHOWNA: active %s\n", name(GetActiveWindow())); }
    SetWindowPos(popup, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    pump(500);
    printf("  after SetWindowPos(HWND_TOP, NOMOVE|NOSIZE): active %s, foreground %s, popup visible %d\n",
           name(GetActiveWindow()), name(GetForegroundWindow()), IsWindowVisible(popup));
    if (owner_disabled) { EnableWindow(main_wnd, TRUE); pump(200); printf("  after re-enabling main: active %s\n", name(GetActiveWindow())); }
    ShowWindow(popup, SW_HIDE);
    pump(300);
    printf("  after hiding the popup: active %s\n", name(GetActiveWindow()));
    DestroyWindow(popup); DestroyWindow(main_wnd);
    UnregisterClassW(L"BringToFrontProbe", wc.hInstance);
    pump(300);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    run("A: popup shown with SW_SHOWNA, then brought to front", TRUE, FALSE);
    run("B: same with the owner disabled (modal dialog still open)", TRUE, TRUE);
    run("C: popup hidden, brought to front without showing", FALSE, FALSE);
    return 0;
}
