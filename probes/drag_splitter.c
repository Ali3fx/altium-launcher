/* Drags one of Altium Designer's dock splitters by posting mouse messages to the splitter
 * window itself (the real pointer does not move, and no other window gets a message), to
 * resize a docked panel in a test.
 *   drag_splitter.exe <hwnd in hex> <dx in pixels> [steps]
 * Refuses any window that is not a TXPcxSplitter. Prints where the splitter was and is. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    HWND h; char cls[80] = ""; RECT r0, r1; POINT start, p; int dx, steps, i;

    if (argc < 3) { printf("usage: drag_splitter <hwnd> <dx> [steps]\n"); return 2; }
    SetProcessDPIAware();      /* pixels, as Altium itself counts and as panel_tree prints */
    h = (HWND)(ULONG_PTR)strtoull(argv[1], NULL, 16);
    dx = atoi(argv[2]); steps = argc > 3 ? atoi(argv[3]) : 12; if (steps < 1) steps = 1;
    GetClassNameA(h, cls, sizeof(cls));
    if (strcmp(cls, "TXPcxSplitter")) { printf("not a splitter: %s\n", cls); return 1; }
    GetWindowRect(h, &r0);
    start.x = (r0.left + r0.right) / 2; start.y = (r0.top + r0.bottom) / 2;

    p = start; ScreenToClient(h, &p);
    PostMessageA(h, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y)); Sleep(60);
    PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y)); Sleep(120);
    for (i = 1; i <= steps; i++)
    {
        p.x = start.x + dx * i / steps; p.y = start.y; ScreenToClient(h, &p);
        PostMessageA(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((short)p.x, (short)p.y)); Sleep(40);
    }
    Sleep(120);
    PostMessageA(h, WM_LBUTTONUP, 0, MAKELPARAM((short)p.x, (short)p.y));
    Sleep(600);
    GetWindowRect(h, &r1);
    printf("splitter left %ld -> %ld (asked %+d)\n", (long)r0.left, (long)r1.left, dx);
    return 0;
}
