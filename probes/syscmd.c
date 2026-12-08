/* Sends a system command to Altium's main window, or moves/resizes it.
 *   syscmd.exe restore | maximize | minimize
 *   syscmd.exe pos <x> <y> <width> <height>      (physical pixels) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static HWND found;
static BOOL CALLBACK top(HWND h, LPARAM lp)
{
    char cls[64];
    GetClassNameA(h, cls, sizeof(cls));
    if (!strcmp(cls, "TDocumentForm") && IsWindowVisible(h)) { found = h; return FALSE; }
    return TRUE;
}
int main(int argc, char **argv)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    EnumWindows(top, 0);
    if (!found || argc < 2) { printf("no main window or no command\n"); return 1; }
    if (!strcmp(argv[1], "pos") && argc >= 6)
        printf("SetWindowPos -> %d\n", SetWindowPos(found, 0, atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), SWP_NOZORDER | SWP_NOACTIVATE));
    else
    {
        WPARAM cmd = !strcmp(argv[1], "restore") ? SC_RESTORE : !strcmp(argv[1], "maximize") ? SC_MAXIMIZE : SC_MINIMIZE;
        printf("post %s -> %d\n", argv[1], PostMessageW(found, WM_SYSCOMMAND, cmd, 0));
    }
    return 0;
}
