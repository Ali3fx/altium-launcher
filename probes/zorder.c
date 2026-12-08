/* Lists visible top-level windows front to back, with owner and style, plus the
 * active/foreground/focus windows. Shows why a dialog sits behind its main window. */
#include <windows.h>
#include <stdio.h>
static int n;
static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    WCHAR text[80] = L"", cls[60] = L""; RECT r; DWORD pid = 0;
    if (!IsWindowVisible(w)) return TRUE;
    GetClassNameW(w, cls, 60); GetWindowRect(w, &r); GetWindowThreadProcessId(w, &pid);
    SendMessageTimeoutW(w, WM_GETTEXT, 80, (LPARAM)text, SMTO_ABORTIFHUNG, 200, NULL);
    printf("%2d hwnd=%p pid=%04lx owner=%p style=%08lx ex=%08lx %s%s [%ls] \"%.40ls\"\n", n++, w, pid,
           GetWindow(w, GW_OWNER), (unsigned long)GetWindowLongPtrW(w, GWL_STYLE),
           (unsigned long)GetWindowLongPtrW(w, GWL_EXSTYLE), IsWindowEnabled(w) ? "enabled " : "DISABLED",
           (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) ? " topmost" : "", cls, text);
    return TRUE;
}
int main(void)
{
    GUITHREADINFO g = { sizeof(g) };
    HWND fg = GetForegroundWindow();
    EnumWindows(top, 0);
    if (GetGUIThreadInfo(GetWindowThreadProcessId(fg, NULL), &g))
        printf("foreground=%p active=%p focus=%p capture=%p\n", fg, g.hwndActive, g.hwndFocus, g.hwndCapture);
    else printf("foreground=%p\n", fg);
    return 0;
}
