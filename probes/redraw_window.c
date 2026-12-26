/* Asks a window (of any process) to paint itself and its children again.
 *   redraw_window.exe <hwnd in hex> [frame]     frame: also its non-client area */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
    HWND h; char cls[80] = ""; UINT flags = RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE;
    if (argc < 2) { printf("usage: redraw_window <hwnd> [frame]\n"); return 2; }
    h = (HWND)(ULONG_PTR)strtoull(argv[1], NULL, 16);
    if (argc > 2) flags |= RDW_FRAME;
    GetClassNameA(h, cls, sizeof(cls));
    printf("redraw %p [%.40s]: %d\n", (void *)h, cls, RedrawWindow(h, NULL, NULL, flags));
    return 0;
}
