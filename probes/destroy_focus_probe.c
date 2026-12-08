/* destroy_focus_probe: where does the focus go when the focused child window is
 * destroyed after its parent was hidden? Altium Designer hides the view that holds its
 * Messages panel and then destroys the panel, which has the focus. Under Wine the focus
 * moved to the hidden view (WM_SETFOCUS), the VCL made the view's form the focused form,
 * and later deactivating that form touched the destroyed view ("Control 'View...' has no
 * parent window"). Run on Windows and on Wine and compare.
 *
 *   destroy_focus_probe.exe
 * Windows 11 and Wine with patch 33 print the same messages in all four cases.
 */
#include <windows.h>
#include <stdio.h>

static HWND top, view, panel;
static int bad;

static const char *name(HWND h) { return h == top ? "top" : h == view ? "view" : h == panel ? "panel" : h ? "other" : "none"; }

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SETFOCUS) printf("    WM_SETFOCUS %s (from %s)\n", name(h), name((HWND)w));
    if (m == WM_KILLFOCUS) printf("    WM_KILLFOCUS %s (to %s)\n", name(h), name((HWND)w));
    return DefWindowProcW(h, m, w, l);
}

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do { while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg); Sleep(5); }
    while (GetTickCount() < end);
}

static void run(const char *title, int how)
{
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"DestroyFocusProbe";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    top = CreateWindowW(L"DestroyFocusProbe", L"top", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 500, 400, NULL, NULL, wc.hInstance, NULL);
    view = CreateWindowW(L"DestroyFocusProbe", L"view", WS_CHILD | WS_VISIBLE, 10, 10, 300, 300, top, NULL, wc.hInstance, NULL);
    panel = CreateWindowW(L"DestroyFocusProbe", L"panel", WS_CHILD | WS_VISIBLE, 10, 10, 200, 200, view, NULL, wc.hInstance, NULL);
    SetForegroundWindow(top);
    pump(500);
    SetFocus(panel);
    pump(100);
    printf("%s\n  start: focus %s\n", title, name(GetFocus()));
    if (how == 0 || how == 2) ShowWindow(view, SW_HIDE);
    else if (how == 1) SetWindowPos(view, 0, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (how < 3) printf("  after hiding the view: focus %s\n", name(GetFocus()));
    if (how < 2)
    {
        DestroyWindow(panel); panel = (HWND)1;
        printf("  after destroying the focused panel: focus %s\n", name(GetFocus()));
    }
    DestroyWindow(view); view = (HWND)2;
    printf("  after destroying the view: focus %s\n", name(GetFocus()));
    if (GetFocus() != top) { printf("  FOCUS LOST (Windows moves it to the parent)\n"); bad++; }
    DestroyWindow(top);
    UnregisterClassW(L"DestroyFocusProbe", wc.hInstance);
    pump(200);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    run("A: view hidden with ShowWindow(SW_HIDE)", 0);
    run("B: view hidden with SetWindowPos(SWP_HIDEWINDOW)", 1);
    run("C: hidden view destroyed while the panel inside it has the focus", 2);
    run("D: visible view destroyed while the panel inside it has the focus", 3);
    printf(bad ? "DESTROY FOCUS WRONG\n" : "DESTROY FOCUS OK\n");
    return bad;
}
