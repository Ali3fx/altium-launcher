/* Lists the visible windows in this Wine environment, with the text of their
 * controls. Lets us follow an installer's progress from logs, without screenshots.
 * Build: i686-w64-mingw32-gcc windows_probe.c -o windows_probe.exe
 */
#include <windows.h>
#include <stdio.h>

static BOOL CALLBACK child(HWND w, LPARAM depth)
{
    WCHAR text[200] = L"", cls[80] = L"";
    RECT r;
    if (!IsWindowVisible(w)) return TRUE;
    SendMessageTimeoutW(w, WM_GETTEXT, 200, (LPARAM)text, SMTO_ABORTIFHUNG, 300, NULL);
    GetClassNameW(w, cls, 80);
    GetWindowRect(w, &r);
    if (text[0] || !depth)
        printf("%*s[%ls] \"%ls\" %ldx%ld%s\n", (int)depth * 2, "", cls, text,
               r.right - r.left, r.bottom - r.top, IsWindowEnabled(w) ? "" : " (disabled)");
    return TRUE;
}

static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    RECT r;
    if (!IsWindowVisible(w)) return TRUE;
    GetWindowRect(w, &r);
    if (r.right - r.left < 20) return TRUE;
    {
        DWORD pid = 0, len = 260;
        WCHAR image[260] = L"?";
        HANDLE process;
        GetWindowThreadProcessId(w, &pid);
        if ((process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid))) {
            QueryFullProcessImageNameW(process, 0, image, &len);
            CloseHandle(process);
        }
        printf("-- pid %04lx  %ls\n", pid, image);
    }
    child(w, 0);
    EnumChildWindows(w, child, 1);
    return TRUE;
}

int main(void)
{
    EnumWindows(top, 0);
    return 0;
}
