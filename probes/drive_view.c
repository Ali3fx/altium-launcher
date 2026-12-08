/* Drives Altium's document view with synthetic input, for repeatable speed tests.
 *   drive_view.exe zoom  <seconds>     Ctrl+wheel in and out over the view, 30 steps/s
 *   drive_view.exe pan   <seconds>     right-button drag in a circle, 60 steps/s
 *   drive_view.exe orbit <seconds>     Shift + right-button drag (3D rotate)
 *   drive_view.exe key   <character>   press one key (e.g. 3 = 3D mode, 2 = 2D mode)
 * The pointer is put at 45%/55% of Altium's main window, normally inside the document. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
static HWND found;
static BOOL CALLBACK top(HWND h, LPARAM lp)
{
    char cls[64];
    GetClassNameA(h, cls, sizeof(cls));
    if (!strcmp(cls, "TDocumentForm") && IsWindowVisible(h)) { found = h; return FALSE; }
    return TRUE;
}
static void move_to(int x, int y)
{
    INPUT in = {0};
    in.type = INPUT_MOUSE;
    in.mi.dx = (x * 65535) / (GetSystemMetrics(SM_CXSCREEN) - 1);
    in.mi.dy = (y * 65535) / (GetSystemMetrics(SM_CYSCREEN) - 1);
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
    SendInput(1, &in, sizeof(in));
}
static void mouse(DWORD flags, int data)
{
    INPUT in = {0};
    in.type = INPUT_MOUSE; in.mi.dwFlags = flags; in.mi.mouseData = data;
    SendInput(1, &in, sizeof(in));
}
static void key(WORD vk, BOOL down)
{
    INPUT in = {0};
    in.type = INPUT_KEYBOARD; in.ki.wVk = vk; in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(in));
}
int main(int argc, char **argv)
{
    RECT r; int cx, cy, i, steps; const char *mode = argc > 1 ? argv[1] : "";
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    EnumWindows(top, 0);
    if (!found) { printf("no main window\n"); return 1; }
    GetWindowRect(found, &r);
    cx = r.left + (r.right - r.left) * 45 / 100; cy = r.top + (r.bottom - r.top) * 55 / 100;
    SetForegroundWindow(found);
    move_to(cx, cy); Sleep(200);
    if (!strcmp(mode, "key") && argc > 2)
    {
        WORD vk = (WORD)toupper((unsigned char)argv[2][0]);
        key(vk, TRUE); Sleep(40); key(vk, FALSE);
        printf("pressed %c at window %ldx%ld\n", argv[2][0], r.right - r.left, r.bottom - r.top);
        return 0;
    }
    steps = (argc > 2 ? atoi(argv[2]) : 5);
    if (!strcmp(mode, "zoom"))
    {
        key(VK_CONTROL, TRUE);
        for (i = 0; i < steps * 30; i++) { mouse(MOUSEEVENTF_WHEEL, (i / 20) % 2 ? -120 : 120); Sleep(33); }
        key(VK_CONTROL, FALSE);
    }
    else if (!strcmp(mode, "pan") || !strcmp(mode, "orbit"))
    {
        BOOL orbit = !strcmp(mode, "orbit");
        if (orbit) key(VK_SHIFT, TRUE);
        mouse(MOUSEEVENTF_RIGHTDOWN, 0); Sleep(50);
        for (i = 0; i < steps * 60; i++)
        {
            double a = i * 0.05;
            move_to(cx + (int)(300 * cos(a)) - 300, cy + (int)(200 * sin(a)));
            Sleep(16);
        }
        mouse(MOUSEEVENTF_RIGHTUP, 0);
        if (orbit) key(VK_SHIFT, FALSE);
    }
    else { printf("unknown mode\n"); return 1; }
    printf("%s for %d s done\n", mode, steps);
    return 0;
}
