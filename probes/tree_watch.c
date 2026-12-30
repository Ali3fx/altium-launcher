/* Read-only: what a program does to its child windows over a few seconds, with times.
 * Polls the window tree of the largest visible top-level window of a class every few
 * milliseconds and prints each change: a window made or destroyed, shown or hidden, moved,
 * resized, given another parent, another place in the z-order. Used to learn the order in
 * which Altium Designer rebuilds a dock when a panel is pinned or unpinned, to repeat that
 * order in a test program. Prints classes, never window texts.
 *
 *   tree_watch.exe [ms=6000] [left%=50] [class=TDocumentForm]
 *     left%: only windows that are, before or after the change, right of this share of the
 *            main window's width
 * Build: x86_64-w64-mingw32-gcc tree_watch.c -o tree_watch.exe -luser32 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXW 8192
struct win { HWND hwnd, parent; RECT r; BOOL visible; int z; char cls[40]; BOOL seen; };
static struct win prev[MAXW], cur[MAXW];
static int nprev, ncur;
static HWND mainwnd; static int best_area; static const char *want = "TDocumentForm";

static BOOL CALLBACK top(HWND hwnd, LPARAM lp)
{
    char cls[64]; RECT r;
    if (!IsWindowVisible(hwnd)) return TRUE;
    GetClassNameA(hwnd, cls, sizeof(cls));
    if (strcmp(cls, want)) return TRUE;
    GetWindowRect(hwnd, &r);
    if ((r.right - r.left) * (r.bottom - r.top) > best_area) { best_area = (r.right - r.left) * (r.bottom - r.top); mainwnd = hwnd; }
    return TRUE;
}

static BOOL CALLBACK child(HWND hwnd, LPARAM lp)
{
    struct win *w; POINT o = {0, 0}; HWND prev_sib; int z = 0;
    if (ncur >= MAXW) return FALSE;
    w = &cur[ncur++];
    w->hwnd = hwnd; w->parent = GetParent(hwnd); w->visible = (GetWindowLongA(hwnd, GWL_STYLE) & WS_VISIBLE) != 0;
    GetWindowRect(hwnd, &w->r); ClientToScreen(mainwnd, &o); OffsetRect(&w->r, -o.x, -o.y);
    for (prev_sib = hwnd; (prev_sib = GetWindow(prev_sib, GW_HWNDPREV)); z++) ;
    w->z = z;
    GetClassNameA(hwnd, w->cls, sizeof(w->cls));
    if (!strncmp(w->cls, "WindowsForms10", 14)) strcpy(w->cls, "WinForms");
    if (!strncmp(w->cls, "HwndWrapper", 11)) strcpy(w->cls, "HwndWrapper(WPF)");
    return TRUE;
}

static int cmp(const void *a, const void *b)
{
    HWND x = ((const struct win *)a)->hwnd, y = ((const struct win *)b)->hwnd;
    return x < y ? -1 : x > y;
}

int main(int argc, char **argv)
{
    int ms = argc > 1 ? atoi(argv[1]) : 6000, left = argc > 2 ? atoi(argv[2]) : 50, i, j, limit;
    DWORD t0; RECT mr; char line[256];
    if (argc > 3) want = argv[3];
    SetProcessDPIAware();
    EnumWindows(top, 0);
    if (!mainwnd) { printf("no window of class %s\n", want); return 1; }
    GetClientRect(mainwnd, &mr); limit = mr.right * left / 100;
    printf("main %ldx%ld, watching x >= %d for %d ms\n", mr.right, mr.bottom, limit, ms); fflush(stdout);
    EnumChildWindows(mainwnd, child, 0); qsort(cur, ncur, sizeof(cur[0]), cmp);
    memcpy(prev, cur, sizeof(cur[0]) * ncur); nprev = ncur;
    t0 = GetTickCount();
    while ((int)(GetTickCount() - t0) < ms)
    {
        DWORD t;
        Sleep(3);
        ncur = 0; EnumChildWindows(mainwnd, child, 0); qsort(cur, ncur, sizeof(cur[0]), cmp);
        t = GetTickCount() - t0;
        for (i = j = 0; i < nprev || j < ncur; )
        {
            struct win *p = i < nprev ? &prev[i] : NULL, *c = j < ncur ? &cur[j] : NULL;
#define RIGHT(w) ((w)->r.right > limit)
#define RC(w) (int)(w)->r.left, (int)(w)->r.top, (int)((w)->r.right - (w)->r.left), (int)((w)->r.bottom - (w)->r.top)
            if (p && (!c || p->hwnd < c->hwnd))
            { if (RIGHT(p)) printf("t=%5lu %08lx %-18s GONE (was %d,%d %dx%d)\n", t, (unsigned long)(ULONG_PTR)p->hwnd, p->cls, RC(p)); i++; continue; }
            if (c && (!p || c->hwnd < p->hwnd))
            { if (RIGHT(c)) printf("t=%5lu %08lx %-18s NEW in %08lx %s %d,%d %dx%d z%d\n", t, (unsigned long)(ULONG_PTR)c->hwnd, c->cls,
                                   (unsigned long)(ULONG_PTR)c->parent, c->visible ? "visible" : "hidden", RC(c), c->z); j++; continue; }
            line[0] = 0;
            if (p->parent != c->parent) sprintf(line + strlen(line), " parent %08lx->%08lx", (unsigned long)(ULONG_PTR)p->parent, (unsigned long)(ULONG_PTR)c->parent);
            if (p->visible != c->visible) sprintf(line + strlen(line), " %s", c->visible ? "SHOWN" : "HIDDEN");
            if (memcmp(&p->r, &c->r, sizeof(RECT))) sprintf(line + strlen(line), " %d,%d %dx%d -> %d,%d %dx%d", RC(p), RC(c));
            if (p->z != c->z && p->parent == c->parent) sprintf(line + strlen(line), " z%d->z%d", p->z, c->z);
            if (line[0] && (RIGHT(p) || RIGHT(c)))
                printf("t=%5lu %08lx %-18s%s%s\n", t, (unsigned long)(ULONG_PTR)c->hwnd, c->cls, line, c->visible ? "" : " (hidden)");
            i++; j++;
        }
        memcpy(prev, cur, sizeof(cur[0]) * ncur); nprev = ncur;
    }
    printf("done\n");
    return 0;
}
