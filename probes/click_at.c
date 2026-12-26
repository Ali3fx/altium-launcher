/* Finds the window of Altium Designer's main window that lies at a point, and with "go"
 * posts a left click to it there (the real pointer does not move).
 *   click_at.exe <x> <y> [go] [top]   x, y in pixels from the main window's top-left corner
 *   click_at.exe tops                 lists Altium's visible top-level windows, front first
 *   click_at.exe hwnd <hex> <x> <y>   posts the click to that window, at a point in it, shown
 *                                     or not (the pin of a panel that has slid back in)
 * Without "go" it only prints what is there: use that first. With "top" the point is looked
 * up in whichever of Altium's top-level windows is in front there (a panel that slid out
 * of the edge is a window of its own), not in the main window only. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HWND found;
static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    char cls[80] = "";
    GetClassNameA(w, cls, sizeof(cls));
    if (!strcmp(cls, "TDocumentForm") && IsWindowVisible(w)) { found = w; return FALSE; }
    return TRUE;
}

static DWORD main_pid;
static POINT at_point;
static HWND front;
static int list_tops;
static BOOL CALLBACK tops(HWND w, LPARAM unused)
{
    char cls[80] = ""; RECT r; DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != main_pid || !IsWindowVisible(w)) return TRUE;
    GetWindowRect(w, &r);
    GetClassNameA(w, cls, sizeof(cls));
    if (list_tops)
    {
        RECT m; GetWindowRect(found, &m);
        printf("%p [%s] %ld,%ld %ldx%ld (from the main window's corner)\n", (void *)w, cls,
               (long)(r.left - m.left), (long)(r.top - m.top), (long)(r.right - r.left), (long)(r.bottom - r.top));
        return TRUE;
    }
    if (!PtInRect(&r, at_point)) return TRUE;
    front = w;
    return FALSE;
}

int main(int argc, char **argv)
{
    RECT r; POINT screen, p; HWND h, next; char cls[80] = ""; int go;

    SetProcessDPIAware();      /* pixels, as Altium itself counts and as panel_tree prints */
    EnumWindows(top, 0);
    if (!found) { printf("no main window\n"); return 1; }
    GetWindowThreadProcessId(found, &main_pid);
    if (argc == 2 && !strcmp(argv[1], "tops")) { list_tops = 1; EnumWindows(tops, 0); return 0; }
    if (argc == 5 && !strcmp(argv[1], "hwnd"))
    {
        h = (HWND)(ULONG_PTR)strtoull(argv[2], NULL, 16);
        if (!IsWindow(h)) { printf("no such window\n"); return 1; }
        GetClassNameA(h, cls, sizeof(cls));
        p.x = atoi(argv[3]); p.y = atoi(argv[4]);
        printf("click %p [%s] visible %d, point %ld,%ld in it\n", (void *)h, cls, (int)IsWindowVisible(h), (long)p.x, (long)p.y);
        PostMessageA(h, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y)); Sleep(60);
        PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y)); Sleep(60);
        PostMessageA(h, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
        return 0;
    }
    if (argc < 3) { printf("usage: click_at <x> <y> [go] [top] | click_at tops | click_at hwnd <hex> <x> <y>\n"); return 2; }
    go = argc > 3 && !strcmp(argv[3], "go");
    GetWindowRect(found, &r);
    screen.x = r.left + atoi(argv[1]); screen.y = r.top + atoi(argv[2]);
    /* the deepest visible child at the point */
    h = found;
    if (argc > 4 && !strcmp(argv[4], "top"))
    {
        at_point = screen;
        EnumWindows(tops, 0);
        if (front) h = front;
    }
    for (;;)
    {
        p = screen; ScreenToClient(h, &p);
        next = ChildWindowFromPointEx(h, p, CWP_SKIPINVISIBLE | CWP_SKIPTRANSPARENT);
        if (!next || next == h) break;
        h = next;
    }
    p = screen; ScreenToClient(h, &p);
    GetClassNameA(h, cls, sizeof(cls));
    GetWindowRect(h, &r);
    printf("%s %p [%s] %ldx%ld, point %ld,%ld in it\n", go ? "click" : "at", (void *)h, cls,
           (long)(r.right - r.left), (long)(r.bottom - r.top), (long)p.x, (long)p.y);
    if (go)
    {
        PostMessageA(h, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y)); Sleep(60);
        PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y)); Sleep(60);
        PostMessageA(h, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
    }
    return 0;
}
