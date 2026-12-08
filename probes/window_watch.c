/* window_watch: logs every change of position, size or visibility of windows (top-level
 * and child, all processes on the desktop) for a while, with a millisecond clock.
 * Used to see how Altium animates its panels without watching the screen.
 *
 *   window_watch.exe <seconds> [class or title substring ...]
 *
 * With substrings, only windows whose class or title (or an ancestor's) contains one
 * of them are reported. Polls every 10 ms.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define MAXW 8192
typedef struct { HWND h; RECT r; BOOL vis; int seen; } entry;
static entry table[MAXW]; static int count;
static char **filters; static int nfilters;
static DWORD start, now;
static int generation;

static BOOL matches(HWND h) {
    if (!nfilters) return TRUE;
    for (HWND w = h; w; w = GetAncestor(w, GA_PARENT)) {
        char cls[128] = "", title[256] = "";
        GetClassNameA(w, cls, sizeof(cls)); GetWindowTextA(w, title, sizeof(title));
        for (int i = 0; i < nfilters; i++)
            if (strstr(cls, filters[i]) || strstr(title, filters[i])) return TRUE;
        if (w == GetDesktopWindow()) break;
    }
    return FALSE;
}

static void describe(HWND h, const char *what, const RECT *r, BOOL vis) {
    char cls[64] = "", title[64] = "";
    GetClassNameA(h, cls, sizeof(cls)); GetWindowTextA(h, title, sizeof(title));
    HWND parent = GetAncestor(h, GA_PARENT);
    printf("%6lu %-7s %p [%s] \"%s\" %s %ldx%ld@%ld,%ld parent %p style %08lx\n", now - start, what, (void *)h, cls,
           title, vis ? "V" : "-", r->right - r->left, r->bottom - r->top, r->left, r->top,
           (void *)(parent == GetDesktopWindow() ? NULL : parent), GetWindowLongA(h, GWL_STYLE));
}

static void visit(HWND h) {
    RECT r; GetWindowRect(h, &r);
    BOOL vis = IsWindowVisible(h);
    int i;
    for (i = 0; i < count; i++) if (table[i].h == h) break;
    if (i == count) {
        if (count == MAXW) return;
        table[count].h = h; table[count].r = r; table[count].vis = vis; table[count].seen = generation; count++;
        if (generation > 1 && matches(h)) describe(h, "new", &r, vis);
        return;
    }
    table[i].seen = generation;
    if (!EqualRect(&table[i].r, &r) || table[i].vis != vis) {
        if (matches(h)) describe(h, table[i].vis != vis ? (vis ? "shown" : "hidden") : "moved", &r, vis);
        table[i].r = r; table[i].vis = vis;
    }
}

static BOOL CALLBACK child(HWND h, LPARAM l) { visit(h); return TRUE; }
static BOOL CALLBACK top(HWND h, LPARAM l) { visit(h); EnumChildWindows(h, child, 0); return TRUE; }

int main(int argc, char **argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int seconds = argc > 1 ? atoi(argv[1]) : 30;
    filters = argv + 2; nfilters = argc > 2 ? argc - 2 : 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    timeBeginPeriod(1);
    start = GetTickCount();
    while ((now = GetTickCount()) - start < (DWORD)seconds * 1000) {
        generation++;
        EnumWindows(top, 0);
        for (int i = 0; i < count; i++)
            if (table[i].seen != generation && table[i].h) {
                if (matches(table[i].h) || 1) printf("%6lu gone    %p\n", now - start, (void *)table[i].h);
                table[i] = table[--count]; i--;
            }
        if (generation == 1) {
            printf("%d windows at start, tick %lu\n", count, start);
            for (int i = 0; i < count; i++) if (matches(table[i].h)) describe(table[i].h, "start", &table[i].r, table[i].vis);
        }
        Sleep(10);
    }
    return 0;
}
