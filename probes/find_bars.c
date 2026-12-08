/* Lists every window (top-level and child, any visibility) shaped like a wide, short bar,
 * with class, text, styles, owner/parent and whether it is shown. For identifying stray
 * overlays such as toasts and status popups. */
#include <windows.h>
#include <stdio.h>
static void show(HWND w, int depth)
{
    WCHAR cls[80] = L"", text[80] = L""; RECT r; LONG style = GetWindowLongW(w, GWL_STYLE), ex = GetWindowLongW(w, GWL_EXSTYLE);
    int cx, cy;
    GetWindowRect(w, &r); cx = r.right - r.left; cy = r.bottom - r.top;
    if (cx < 500 || cx > 2600 || cy < 30 || cy > 260) return;
    GetClassNameW(w, cls, 80); SendMessageTimeoutW(w, WM_GETTEXT, 80, (LPARAM)text, SMTO_ABORTIFHUNG, 200, NULL);
    printf("%s %p %s%s [%.40ls] \"%.40ls\" %dx%d at %ld,%ld style=%08lx ex=%08lx parent=%p owner=%p\n", depth ? " child" : "TOP   ", w,
           IsWindowVisible(w) ? "shown " : "hidden", (ex & WS_EX_LAYERED) ? " layered" : "", cls, text, cx, cy, r.left, r.top,
           (unsigned long)style, (unsigned long)ex, GetAncestor(w, GA_PARENT), GetWindow(w, GW_OWNER));
}
static BOOL CALLBACK child(HWND w, LPARAM depth) { show(w, 1); return TRUE; }
static BOOL CALLBACK top(HWND w, LPARAM unused) { show(w, 0); EnumChildWindows(w, child, 1); return TRUE; }
int main(void) { SetProcessDPIAware(); EnumWindows(top, 0); return 0; }
