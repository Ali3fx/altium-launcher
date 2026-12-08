/* Prints style, extended style, window and client rectangles of the visible
 * top-level windows (and, for the largest, its direct children that are large). */
#include <windows.h>
#include <stdio.h>
static HWND biggest; static long biggest_area;
static void show(HWND h, const char *indent)
{
    char cls[64], title[64]; RECT w, c; POINT o = {0, 0};
    GetClassNameA(h, cls, sizeof(cls)); GetWindowTextA(h, title, sizeof(title));
    GetWindowRect(h, &w); GetClientRect(h, &c); ClientToScreen(h, &o);
    printf("%s[%s] style %08lx ex %08lx win %ldx%ld@%ld,%ld client %ldx%ld@%ld,%ld owner %p\n", indent, cls,
           GetWindowLongA(h, GWL_STYLE), GetWindowLongA(h, GWL_EXSTYLE), w.right - w.left, w.bottom - w.top, w.left, w.top,
           c.right, c.bottom, o.x - w.left, o.y - w.top, (void *)GetWindow(h, GW_OWNER));
}
static BOOL CALLBACK top(HWND h, LPARAM lp)
{
    RECT w; long area;
    if (!IsWindowVisible(h)) return TRUE;
    GetWindowRect(h, &w); area = labs((w.right - w.left) * (w.bottom - w.top));
    if (area < 10000) return TRUE;
    show(h, "");
    if (area > biggest_area) { biggest_area = area; biggest = h; }
    return TRUE;
}
static BOOL CALLBACK child(HWND h, LPARAM lp)
{
    RECT w;
    if (!IsWindowVisible(h) || GetParent(h) != biggest) return TRUE;
    GetWindowRect(h, &w);
    if ((w.right - w.left) * (w.bottom - w.top) > 200000) show(h, "    ");
    return TRUE;
}
int main(void)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    EnumWindows(top, 0);
    if (biggest) EnumChildWindows(biggest, child, 0);
    printf("dpi %u\n", GetDpiForSystem());
    return 0;
}
