/* activation_watch: records, from outside, how a program's active window, focus window
 * and floating panel containers change (polls every 5 ms). Run it next to Altium
 * Designer on Windows and on Wine and compare the two logs.
 *
 *   activation_watch.exe <seconds> [container class, default TClientBarControl]
 *
 * Follows the thread that owns the visible TDocumentForm (Altium's main window).
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static WCHAR container[64] = L"TClientBarControl";
static struct { HWND h; BOOL vis; } boxes[64]; static int nboxes;
static DWORD t0;

static void describe(HWND h, char *out, int len)
{
    WCHAR cls[64] = L"";
    if (!h) { snprintf(out, len, "none"); return; }
    GetClassNameW(h, cls, 64);
    snprintf(out, len, "%p[%ls]", h, cls);
}

static HWND main_wnd;
static BOOL CALLBACK find_main(HWND w, LPARAM l)
{
    WCHAR cls[64] = L"";
    GetClassNameW(w, cls, 64);
    if (!wcscmp(cls, L"TDocumentForm") && IsWindowVisible(w)) { main_wnd = w; return FALSE; }
    return TRUE;
}

static BOOL CALLBACK scan(HWND w, LPARAM l)
{
    WCHAR cls[64] = L""; int i; BOOL vis; RECT r; char d[128];
    GetClassNameW(w, cls, 64);
    if (wcscmp(cls, container)) return TRUE;
    vis = IsWindowVisible(w);
    for (i = 0; i < nboxes; i++) if (boxes[i].h == w) break;
    if (i == nboxes) { if (nboxes == 64) return TRUE; boxes[nboxes].h = w; boxes[nboxes].vis = -1; nboxes++; }
    if (boxes[i].vis != vis)
    {
        GetWindowRect(w, &r); describe(GetWindow(w, GW_OWNER), d, sizeof(d));
        printf("%6lu container %p %s style %08lx ex %08lx owner %s (%ld,%ld)-(%ld,%ld)\n", GetTickCount() - t0, w,
               vis ? "shown" : "hidden", GetWindowLongW(w, GWL_STYLE), GetWindowLongW(w, GWL_EXSTYLE), d,
               r.left, r.top, r.right, r.bottom);
        boxes[i].vis = vis;
    }
    return TRUE;
}

int main(int argc, char **argv)
{
    DWORD end, tid = 0;
    HWND last_active = (HWND)-1, last_focus = (HWND)-1, last_fg = (HWND)-1;
    char a[128], f[128], g[128];

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 2) MultiByteToWideChar(CP_ACP, 0, argv[2], -1, container, 64);
    t0 = GetTickCount();
    end = t0 + (argc > 1 ? atoi(argv[1]) : 300) * 1000;
    printf("watching; open the project now\n");
    while (GetTickCount() < end)
    {
        GUITHREADINFO gi = { sizeof(gi) };
        HWND fg = GetForegroundWindow();
        if (!main_wnd || !IsWindow(main_wnd)) { main_wnd = 0; EnumWindows(find_main, 0); tid = main_wnd ? GetWindowThreadProcessId(main_wnd, NULL) : 0; }
        if (tid && GetGUIThreadInfo(tid, &gi))
        {
            if (gi.hwndActive != last_active || gi.hwndFocus != last_focus || fg != last_fg)
            {
                describe(gi.hwndActive, a, sizeof(a)); describe(gi.hwndFocus, f, sizeof(f)); describe(fg, g, sizeof(g));
                printf("%6lu active %s focus %s foreground %s\n", GetTickCount() - t0, a, f, g);
                last_active = gi.hwndActive; last_focus = gi.hwndFocus; last_fg = fg;
            }
        }
        EnumWindows(scan, 0);
        Sleep(5);
    }
    return 0;
}
