/* Posts a left click to the middle of a window (no real pointer movement).
 *   click_window.exe <hwnd in hex> */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    HWND h = (HWND)(ULONG_PTR)strtoull(argv[1], NULL, 16);
    RECT r; GetClientRect(h, &r);
    LPARAM pt = MAKELPARAM(r.right / 2, r.bottom / 2);
    PostMessageA(h, WM_MOUSEMOVE, 0, pt);
    PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, pt);
    Sleep(60);
    PostMessageA(h, WM_LBUTTONUP, 0, pt);
    printf("clicked %p at %ld,%ld\n", (void *)h, r.right / 2, r.bottom / 2);
    return 0;
}
