/* Prints class, style, extended style, rectangle, owner and visibility of
 * every top-level window, hidden ones included. */
#include <windows.h>
#include <stdio.h>
static BOOL CALLBACK top(HWND h, LPARAM unused)
{
    char cls[64]; WCHAR title[64] = L""; RECT w, c; DWORD pid;
    GetClassNameA(h, cls, sizeof(cls)); GetWindowRect(h, &w); GetClientRect(h, &c);
    GetWindowThreadProcessId(h, &pid);
    InternalGetWindowText(h, title, 64);
    printf("%p %c [%s] \"%ls\" style %08lx ex %08lx win %ldx%ld@%ld,%ld client %ldx%ld owner %p pid %lx\n", (void *)h,
           IsWindowVisible(h) ? 'V' : '-', cls, title, GetWindowLongA(h, GWL_STYLE), GetWindowLongA(h, GWL_EXSTYLE),
           w.right - w.left, w.bottom - w.top, w.left, w.top, c.right, c.bottom, (void *)GetWindow(h, GW_OWNER), pid);
    return TRUE;
}
int main(void) { SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); EnumWindows(top, 0); return 0; }
