/* showna_probe: does a window shown with SW_SHOWNA ("show, don't activate") get activated?
 * Altium shows panel windows that way and later hides them; if Wine activated them on
 * show, hiding them moved activation back to the main form and Altium's form-deactivate
 * code ran mid-way ("Control 'View...' has no parent window" when opening a PCB).
 *
 *   showna_probe.exe [ex style in hex for the popup, default 100]
 *
 * Prints the active window and the activation messages after each step.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static HWND main_wnd, popup;
static int activations_main, activations_popup;

static int noactivate;   /* the popup answers WM_MOUSEACTIVATE with MA_NOACTIVATE */

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_MOUSEACTIVATE && h == popup && noactivate) { printf("  WM_MOUSEACTIVATE popup -> MA_NOACTIVATE\n"); return MA_NOACTIVATE; }
    if (m == WM_ACTIVATE)
    {
        if (h == main_wnd && LOWORD(w)) activations_main++;
        if (h == popup && LOWORD(w)) activations_popup++;
        printf("  WM_ACTIVATE %s %s\n", h == main_wnd ? "main " : "popup", LOWORD(w) ? "active" : "inactive");
    }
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
    DWORD ex = argc > 1 ? strtoul(argv[1], NULL, 16) : 0x100;
    int click_wait = argc > 2 ? atoi(argv[2]) : 0;   /* ms to wait for a click on the popup */
    noactivate = argc > 3 && atoi(argv[3]);
    WNDCLASSW wc = {0};
    int bad = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"ShowNaProbe";
    wc.hbrBackground = GetStockObject(WHITE_BRUSH);
    RegisterClassW(&wc);
    main_wnd = CreateWindowW(L"ShowNaProbe", L"main", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 200, 600, 400,
                             NULL, NULL, wc.hInstance, NULL);
    /* like Altium's floating panel container: WS_POPUP | WS_CAPTION-less sizing frame, owned */
    popup = CreateWindowExW(ex, L"ShowNaProbe", L"popup", WS_POPUP | WS_THICKFRAME | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                            300, 300, 300, 200, main_wnd, NULL, wc.hInstance, NULL);
    SetForegroundWindow(main_wnd);
    pump(800);
    printf("start: active %s, foreground %s\n", name(GetActiveWindow()), name(GetForegroundWindow()));

    activations_main = activations_popup = 0;
    ShowWindow(popup, SW_SHOWNA);
    pump(800);
    printf("after ShowWindow(SW_SHOWNA): active %s, foreground %s, popup activated %d time(s)\n",
           name(GetActiveWindow()), name(GetForegroundWindow()), activations_popup);
    if (activations_popup || GetActiveWindow() != main_wnd) bad++;

    if (click_wait)
    {
        RECT r; GetWindowRect(popup, &r);
        printf("click the popup now: %ld,%ld-%ld,%ld\n", r.left, r.top, r.right, r.bottom);
        activations_popup = 0;
        pump(click_wait);
        printf("after the click: active %s, popup activated %d time(s)\n", name(GetActiveWindow()), activations_popup);
        if (noactivate && (activations_popup || GetActiveWindow() == popup)) bad++;
        if (GetActiveWindow() == popup)
        {
            /* the user now clicks in the main window: on Windows that makes it active again */
            RECT m; GetWindowRect(main_wnd, &m);
            printf("click the main window now: %ld,%ld-%ld,%ld\n", m.left + 20, m.top + 40, m.left + 80, m.top + 90);
            activations_main = 0;
            pump(click_wait);
            printf("after clicking main: active %s, main activated %d time(s)\n", name(GetActiveWindow()), activations_main);
            if (GetActiveWindow() != main_wnd) { printf("MAIN NOT ACTIVATED BY CLICK (wrong)\n"); bad++; }
        }
    }

    activations_main = 0;
    ShowWindow(popup, SW_HIDE);
    pump(500);
    printf("after ShowWindow(SW_HIDE): active %s, main re-activated %d time(s)\n", name(GetActiveWindow()), activations_main);
    if (activations_main) bad++;

    printf(bad ? "SHOWNA ACTIVATES (wrong)\n" : "SHOWNA OK\n");
    return bad;
}
