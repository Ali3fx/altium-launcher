/* focus_showna_probe: a hidden owned popup gets the focused control (SetParent keeps the
 * focus on it), then is shown with SW_SHOWNA. On Windows the main window stays active.
 * Altium does this when it moves a panel into a floating container while the panel has
 * the focus; Wine's Mac driver then made the container active, and hiding it again
 * later ran Altium's form-deactivate code too early ("Control 'View...' has no parent
 * window" when opening a PCB).
 *
 *   focus_showna_probe.exe
 */
#include <windows.h>
#include <stdio.h>

static HWND main_wnd, popup, edit;
static int popup_activations;

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ACTIVATE && h == popup && LOWORD(w)) popup_activations++;
    return DefWindowProcW(h, m, w, l);
}

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do { while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(5); }
    while (GetTickCount() < end);
}

static const char *name(HWND h) { return h == main_wnd ? "main" : h == popup ? "popup" : h == edit ? "edit" : h ? "other" : "none"; }

int main(void)
{
    WNDCLASSW wc = {0};
    int bad = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"FocusShowNaProbe";
    wc.hbrBackground = GetStockObject(WHITE_BRUSH);
    RegisterClassW(&wc);
    main_wnd = CreateWindowW(L"FocusShowNaProbe", L"main", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 200, 600, 400,
                             NULL, NULL, wc.hInstance, NULL);
    edit = CreateWindowW(L"EDIT", L"panel", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 10, 200, 30,
                         main_wnd, NULL, wc.hInstance, NULL);
    popup = CreateWindowExW(0, L"FocusShowNaProbe", L"popup", WS_POPUP | WS_THICKFRAME | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                            300, 300, 300, 200, main_wnd, NULL, wc.hInstance, NULL);
    SetForegroundWindow(main_wnd);
    SetFocus(edit);
    pump(1000);
    printf("start: active %s, focus %s\n", name(GetActiveWindow()), name(GetFocus()));
    if (GetActiveWindow() != main_wnd) { printf("main window not active at start; run again with the window in front\n"); return 2; }

    SetParent(edit, popup);     /* the focused control moves into the hidden popup */
    pump(300);
    printf("after SetParent: active %s, focus %s\n", name(GetActiveWindow()), name(GetFocus()));

    ShowWindow(popup, SW_SHOWNA);
    pump(1000);
    printf("after ShowWindow(popup, SW_SHOWNA): active %s, foreground %s, popup activated %d time(s)\n",
           name(GetActiveWindow()), name(GetForegroundWindow()), popup_activations);
    if (popup_activations || GetActiveWindow() != main_wnd) bad++;

    printf(bad ? "FOCUSED SHOWNA ACTIVATES (wrong)\n" : "FOCUSED SHOWNA OK\n");
    DestroyWindow(popup); DestroyWindow(main_wnd);
    return bad;
}
