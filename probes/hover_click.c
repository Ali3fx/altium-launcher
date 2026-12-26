/* Moves Wine's pointer to a point of Altium Designer's main window, keeps it there for a
 * while and optionally clicks, with injected input (SendInput). Unlike click_at.exe, which
 * posts messages, this is what the program takes for the real mouse: a panel that slides
 * out of the window edge opens only under a hovering pointer, and closes without one.
 * It moves the real pointer on the screen as well.
 *   hover_click.exe <x> <y> <hold ms> [click [ms after]]
 * x, y in pixels from the main window's top-left corner, as click_at.exe counts them. */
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

static void move_to(int x, int y)
{
    INPUT in = {0};
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    in.type = INPUT_MOUSE;
    in.mi.dx = (LONG)(((double)(x - vx) * 65535.0) / (vw - 1) + 0.5);
    in.mi.dy = (LONG)(((double)(y - vy) * 65535.0) / (vh - 1) + 0.5);
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    SendInput(1, &in, sizeof(in));
}

static void button(DWORD flag)
{
    INPUT in = {0};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = flag;
    SendInput(1, &in, sizeof(in));
}

static void hold(int x, int y, int ms)
{
    int t, i = 0;
    for (t = 0; t < ms; t += 60) { move_to(x + (i++ & 1), y); Sleep(60); }
}

int main(int argc, char **argv)
{
    RECT r; POINT p; int x, y;

    if (argc < 4) { printf("usage: hover_click <x> <y> <hold ms> [click [ms after]]\n"); return 2; }
    SetProcessDPIAware();
    EnumWindows(top, 0);
    if (!found) { printf("no main window\n"); return 1; }
    GetWindowRect(found, &r);
    x = r.left + atoi(argv[1]); y = r.top + atoi(argv[2]);
    hold(x, y, atoi(argv[3]));
    GetCursorPos(&p);
    printf("pointer at %ld,%ld of the main window\n", (long)(p.x - r.left), (long)(p.y - r.top));
    if (argc > 4 && !strcmp(argv[4], "click"))
    {
        button(MOUSEEVENTF_LEFTDOWN); Sleep(60); button(MOUSEEVENTF_LEFTUP);
        printf("clicked\n");
        if (argc > 5) hold(x, y, atoi(argv[5]));
    }
    return 0;
}
