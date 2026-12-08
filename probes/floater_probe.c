/* For every top-level window of a class (default TClientBarControl): window
 * region, what WM_NCHITTEST answers along its edges, min/max track size. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
static const char *want = "TClientBarControl";
static BOOL CALLBACK top(HWND h, LPARAM unused)
{
    char cls[64]; RECT w, c, box; HRGN rgn; int type, i; MINMAXINFO mm = {0}; POINT o = {0, 0};
    DWORD_PTR res;
    GetClassNameA(h, cls, sizeof(cls));
    if (strcmp(cls, want)) return TRUE;
    GetWindowRect(h, &w); GetClientRect(h, &c); ClientToScreen(h, &o);
    printf("%p %s style %08lx ex %08lx win %ldx%ld@%ld,%ld client %ldx%ld@+%ld,+%ld enabled %d\n", (void *)h,
           IsWindowVisible(h) ? "visible" : "hidden", GetWindowLongA(h, GWL_STYLE), GetWindowLongA(h, GWL_EXSTYLE),
           w.right - w.left, w.bottom - w.top, w.left, w.top, c.right, c.bottom, o.x - w.left, o.y - w.top, IsWindowEnabled(h));
    rgn = CreateRectRgn(0, 0, 0, 0); type = GetWindowRgn(h, rgn);
    if (type) { GetRgnBox(rgn, &box); printf("  region type %d box %ld,%ld-%ld,%ld\n", type, box.left, box.top, box.right, box.bottom); }
    else printf("  no window region\n");
    {
        int xs[3] = { w.left + 1, (w.left + w.right) / 2, w.right - 2 }, ys[3] = { w.top + 1, (w.top + w.bottom) / 2, w.bottom - 2 };
        int j;
        for (j = 0; j < 3; j++) { printf("  hit test:");
            for (i = 0; i < 3; i++) { res = 99;
                SendMessageTimeoutA(h, WM_NCHITTEST, 0, MAKELPARAM(xs[i], ys[j]), SMTO_ABORTIFHUNG, 500, &res);
                printf(" %2ld", (long)res); }
            printf("\n"); }
        for (i = 0; i < 12; i++) { res = 99; SendMessageTimeoutA(h, WM_NCHITTEST, 0, MAKELPARAM(w.left + i, ys[1]), SMTO_ABORTIFHUNG, 500, &res); printf(" x+%d:%ld", i, (long)res); }
        printf("\n");
    }
    if (SendMessageTimeoutA(h, WM_GETMINMAXINFO, 0, (LPARAM)&mm, SMTO_ABORTIFHUNG, 500, &res))
        printf("  min track %ldx%ld max track %ldx%ld\n", mm.ptMinTrackSize.x, mm.ptMinTrackSize.y, mm.ptMaxTrackSize.x, mm.ptMaxTrackSize.y);
    return TRUE;
}
int main(int argc, char **argv) { SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); if (argc > 1) want = argv[1]; EnumWindows(top, 0); return 0; }
