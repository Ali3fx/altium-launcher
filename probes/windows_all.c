/* Counts every top-level window, visible or not, with size and owner process. */
#include <windows.h>
#include <stdio.h>
static int total, visible;
static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    WCHAR text[120] = L"", cls[80] = L""; RECT r; DWORD pid = 0;
    total++;
    GetClassNameW(w, cls, 80); GetWindowRect(w, &r); GetWindowThreadProcessId(w, &pid);
    if (IsWindowVisible(w)) {
        visible++;
        SendMessageTimeoutW(w, WM_GETTEXT, 120, (LPARAM)text, SMTO_ABORTIFHUNG, 300, NULL);
        printf("pid %04lx [%ls] \"%ls\" %ldx%ld at %ld,%ld\n", pid, cls, text,
               r.right - r.left, r.bottom - r.top, r.left, r.top);
    }
    return TRUE;
}
int main(void)
{
    BOOL ok = EnumWindows(top, 0);
    printf("EnumWindows=%d error=%lu total=%d visible=%d dpi=%u screen=%dx%d\n", ok, GetLastError(),
           total, visible, GetDpiForSystem(), GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    return 0;
}
