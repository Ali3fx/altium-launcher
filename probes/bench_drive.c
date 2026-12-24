/* Drives Altium's document view with synthetic input at an exact rate, for comparing the same
 * Altium on different hosts (Wine here, Windows in a virtual machine). Unlike drive_view.c it
 * does not rely on Sleep(): Windows rounds sleeps to its timer tick, Wine does not, so each
 * step is scheduled against the performance counter after asking for a 1 ms resolution.
 *   bench_drive.exe info                      main window, screen size, DPI
 *   bench_drive.exe pan   <seconds> [rate]    right-button drag in an ellipse (default 120/s)
 *   bench_drive.exe orbit <seconds> [rate]    Shift + right-button drag (3D rotate)
 *   bench_drive.exe hover <seconds> [rate]    the same path with no button: a control run
 *   bench_drive.exe zoom  <seconds> [rate]    Ctrl+wheel in and out (default 30 steps/s)
 *   bench_drive.exe key   <character>         press one key (3 = 3D mode, 2 = 2D mode)
 *   bench_drive.exe click <x> <y>             left click (gives the view the keyboard focus)
 *   bench_drive.exe esc                       release Shift/Ctrl/Alt and press Escape
 *   bench_drive.exe fit                       Ctrl+PgDn, fit all objects
 *   bench_drive.exe ctrltab                   Ctrl+Tab to the next document; prints the new title
 *   bench_drive.exe children                  large visible child windows (to find the view)
 *   bench_drive.exe size <x> <y> <w> <h>      restore and place the main window; "max" maximises
 * pan, orbit and hover take two more arguments, the centre of the path in screen pixels (the
 * path is 740 x 440 pixels, to the left of the centre); the default is 35%/55% of Altium's
 * main window. It prints how many steps it
 * sent and how long they took, so the offered rate can be checked on each host. */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
static HWND found;
static BOOL CALLBACK top(HWND h, LPARAM lp)
{
    char cls[64];
    GetClassNameA(h, cls, sizeof(cls));
    if (!strcmp(cls, "TDocumentForm") && IsWindowVisible(h)) { found = h; return FALSE; }
    return TRUE;
}
static BOOL CALLBACK child(HWND h, LPARAM lp)
{
    char cls[64]; RECT r;
    if (!IsWindowVisible(h)) return TRUE;
    GetWindowRect(h, &r);
    if (r.right - r.left < 900 || r.bottom - r.top < 700) return TRUE;
    GetClassNameA(h, cls, sizeof(cls));
    printf("child [%s] %ldx%ld at %ld,%ld\n", cls, r.right - r.left, r.bottom - r.top, r.left, r.top);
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
static double now(void)
{
    static LARGE_INTEGER f; LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}
static void wait_until(double t)
{
    while (now() < t - 0.0015) Sleep(1);
    while (now() < t) YieldProcessor();
}
int main(int argc, char **argv)
{
    RECT r; int cx, cy, w, h, i, n, seconds, rate; double t0, t1; char title[160] = "";
    const char *mode = argc > 1 ? argv[1] : "";
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    EnumWindows(top, 0);
    if (!found) { printf("no main window\n"); return 1; }
    GetWindowRect(found, &r); w = r.right - r.left; h = r.bottom - r.top;
    if (!strcmp(mode, "info"))
    {
        SendMessageTimeoutA(found, WM_GETTEXT, sizeof(title), (LPARAM)title, SMTO_ABORTIFHUNG, 500, NULL);
        printf("window %dx%d at %ld,%ld screen %dx%d dpi %u zoomed %d title \"%s\"\n", w, h, r.left, r.top,
               GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), GetDpiForWindow(found),
               IsZoomed(found), title);
        return 0;
    }
    if (!strcmp(mode, "children")) { EnumChildWindows(found, child, 0); return 0; }
    if (!strcmp(mode, "max")) { ShowWindow(found, SW_MAXIMIZE); return 0; }
    if (!strcmp(mode, "size") && argc > 5)
    {
        ShowWindow(found, SW_RESTORE);
        SetWindowPos(found, NULL, atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    cx = r.left + w * 35 / 100; cy = r.top + h * 55 / 100;
    if (argc > 5) { cx = atoi(argv[4]); cy = atoi(argv[5]); }      /* explicit centre, screen pixels */
    SetForegroundWindow(found);
    move_to(cx, cy); Sleep(200);
    if (!strcmp(mode, "key") && argc > 2)
    {
        WORD vk = (WORD)toupper((unsigned char)argv[2][0]);
        key(vk, TRUE); Sleep(40); key(vk, FALSE);
        printf("pressed %c\n", argv[2][0]);
        return 0;
    }
    if (!strcmp(mode, "click") && argc > 3)      /* left click, to give the view the keyboard focus */
    {
        move_to(atoi(argv[2]), atoi(argv[3])); Sleep(150);
        mouse(MOUSEEVENTF_LEFTDOWN, 0); Sleep(40); mouse(MOUSEEVENTF_LEFTUP, 0); Sleep(200);
        printf("clicked\n");
        return 0;
    }
    if (!strcmp(mode, "esc"))                    /* release modifiers, close a stray pop-up menu */
    {
        key(VK_SHIFT, FALSE); key(VK_CONTROL, FALSE); key(VK_MENU, FALSE); Sleep(30);
        key(VK_ESCAPE, TRUE); Sleep(40); key(VK_ESCAPE, FALSE); Sleep(150);
        printf("escaped\n");
        return 0;
    }
    if (!strcmp(mode, "fit"))                    /* Ctrl+PgDn: fit all objects, the same view on every host */
    {
        key(VK_CONTROL, TRUE); Sleep(30); key(VK_NEXT, TRUE); Sleep(40); key(VK_NEXT, FALSE); Sleep(30); key(VK_CONTROL, FALSE);
        printf("fitted\n");
        return 0;
    }
    if (!strcmp(mode, "ctrltab"))        /* next document tab */
    {
        key(VK_CONTROL, TRUE); Sleep(30); key(VK_TAB, TRUE); Sleep(40); key(VK_TAB, FALSE); Sleep(30); key(VK_CONTROL, FALSE);
        Sleep(700);
        SendMessageTimeoutA(found, WM_GETTEXT, sizeof(title), (LPARAM)title, SMTO_ABORTIFHUNG, 500, NULL);
        printf("%s\n", title);
        return 0;
    }
    seconds = argc > 2 ? atoi(argv[2]) : 5;
    timeBeginPeriod(1);
    if (!strcmp(mode, "zoom"))
    {
        rate = argc > 3 ? atoi(argv[3]) : 30; n = seconds * rate;
        key(VK_CONTROL, TRUE);
        t0 = now();
        for (i = 0; i < n; i++)
        {
            wait_until(t0 + (double)i / rate);
            mouse(MOUSEEVENTF_WHEEL, (i * 3 / (2 * rate)) % 2 ? -120 : 120);   /* 2/3 s in, 2/3 s out */
        }
        t1 = now();
        key(VK_CONTROL, FALSE);
    }
    else if (!strcmp(mode, "pan") || !strcmp(mode, "orbit") || !strcmp(mode, "hover"))
    {
        BOOL orbit = !strcmp(mode, "orbit"), hover = !strcmp(mode, "hover");
        int rx = 370, ry = 220;
        rate = argc > 3 ? atoi(argv[3]) : 120; n = seconds * rate;
        if (orbit) key(VK_SHIFT, TRUE);
        if (!hover) { mouse(MOUSEEVENTF_RIGHTDOWN, 0); Sleep(50); }
        t0 = now();
        for (i = 0; i < n; i++)
        {
            double a = 3.0 * i / rate;       /* about one turn every two seconds */
            wait_until(t0 + (double)i / rate);
            move_to(cx + (int)(rx * cos(a)) - rx, cy + (int)(ry * sin(a)));
        }
        t1 = now();
        if (!hover) mouse(MOUSEEVENTF_RIGHTUP, 0);
        if (orbit) key(VK_SHIFT, FALSE);
    }
    else { timeEndPeriod(1); printf("unknown mode\n"); return 1; }
    timeEndPeriod(1);
    printf("%s: %d steps in %.2f s (%.1f per second)\n", mode, n, t1 - t0, n / (t1 - t0));
    return 0;
}
