/* Prints the large child windows of Altium's main window in z-order (front first), with
 * their visibility. Shows whether a view that should be gone is hidden or merely covered. */
#include <windows.h>
#include <stdio.h>
static void walk(HWND parent, int depth)
{
    HWND w;
    for (w = GetWindow(parent, GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT)) {
        WCHAR cls[80] = L"", text[60] = L""; RECT r;
        GetWindowRect(w, &r);
        if (r.right - r.left < 600 || r.bottom - r.top < 300) continue;
        GetClassNameW(w, cls, 80); GetWindowTextW(w, text, 60);
        printf("%*s%p %-7s %s [%.44ls] \"%.30ls\" %ldx%ld\n", depth * 2, "", w,
               (GetWindowLongW(w, GWL_STYLE) & WS_VISIBLE) ? "visible" : "HIDDEN",
               IsWindowVisible(w) ? "shown  " : "not-shown", cls, text, r.right - r.left, r.bottom - r.top);
        if (depth < 9) walk(w, depth + 1);
    }
}
static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    WCHAR cls[80] = L"";
    GetClassNameW(w, cls, 80);
    if (!wcscmp(cls, L"TDocumentForm") && IsWindowVisible(w)) { printf("main window %p\n", w); walk(w, 1); }
    return TRUE;
}
int main(void) { SetProcessDPIAware(); EnumWindows(top, 0); return 0; }
