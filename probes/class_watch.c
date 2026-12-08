/* class_watch: prints style, extended style, owner and position of every top-level
 * window of a class the moment it first appears (polls every 5 ms), e.g. Altium's
 * floating panel container that only exists for a moment while a layout changes.
 *
 *   class_watch.exe <seconds> <class name>
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static WCHAR want[128];
static HWND seen[256]; static int nseen;

static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    WCHAR cls[128] = L""; RECT r; int i;
    GetClassNameW(w, cls, 128);
    if (wcscmp(cls, want)) return TRUE;
    for (i = 0; i < nseen; i++) if (seen[i] == w) return TRUE;
    if (nseen < 256) seen[nseen++] = w;
    GetWindowRect(w, &r);
    printf("%lu %p %s style %08lx ex %08lx owner %p (%ld,%ld)-(%ld,%ld)\n", GetTickCount(), w,
           IsWindowVisible(w) ? "visible" : "hidden", GetWindowLongW(w, GWL_STYLE),
           GetWindowLongW(w, GWL_EXSTYLE), GetWindow(w, GW_OWNER), r.left, r.top, r.right, r.bottom);
    return TRUE;
}

int main(int argc, char **argv)
{
    DWORD end;
    if (argc < 3) { printf("usage: class_watch <seconds> <class>\n"); return 2; }
    setvbuf(stdout, NULL, _IONBF, 0);
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, want, 128);
    end = GetTickCount() + atoi(argv[1]) * 1000;
    while (GetTickCount() < end) { EnumWindows(top, 0); Sleep(5); }
    return 0;
}
