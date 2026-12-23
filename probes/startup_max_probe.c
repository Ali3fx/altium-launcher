/* Altium Designer's main window at start-up, as a Mac driver trace showed it: made hidden,
 * placed at its normal size with its top close to the menu bar, shown, and maximized
 * straight after (ShowWindow SW_SHOWMAXIMIZED), with no caption of its own (WM_NCCALCSIZE
 * makes the client area the whole window). Its window procedure may look at the message
 * queue while that happens, as Delphi programs do, which lets the Mac driver handle
 * events in the middle of the maximize.
 * Prints every position the window takes and whether it is maximized, then the final state;
 * a correct run ends maximized at the work area, in one step.
 *   startup_max_probe.exe [peek] [top <y>]
 * "peek": PeekMessage(PM_NOREMOVE) from WM_WINDOWPOSCHANGING and WM_NCACTIVATE, which
 * come after ShowWindow has set the maximized style, as Altium's did.  "top <y>": the normal position's top (default 43, as Altium's).
 * Build: probes/build.sh startup_max_probe */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static DWORD start;
static int peek;
static FILE *out;

static void say(const char *fmt, ...)
{
    va_list ap;
    fprintf(out, "%6lu ms  ", GetTickCount() - start);
    va_start(ap, fmt); vfprintf(out, fmt, ap); va_end(ap);
    fputc('\n', out); fflush(out);
}

static void pump(void)
{
    MSG msg;
    if (peek) PeekMessageA(&msg, 0, 0, 0, PM_NOREMOVE);
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_NCCALCSIZE:
        if (wp) return 0;           /* client area = whole window, as Altium's */
        break;
    case WM_NCACTIVATE:
        pump();
        break;
    case WM_WINDOWPOSCHANGING:
    {
        WINDOWPOS *p = (WINDOWPOS *)lp;
        if (!(p->flags & (SWP_NOMOVE | SWP_NOSIZE)) || !(p->flags & SWP_NOSIZE) || !(p->flags & SWP_NOMOVE))
            say("changing to %d,%d %dx%d flags %04x", p->x, p->y, p->cx, p->cy, p->flags);
        pump();
        break;
    }
    case WM_WINDOWPOSCHANGED:
    {
        WINDOWPOS *p = (WINDOWPOS *)lp; RECT r;
        GetWindowRect(hwnd, &r);
        if (!(p->flags & SWP_NOSIZE) || !(p->flags & SWP_NOMOVE) || (p->flags & (SWP_SHOWWINDOW | 0x8000)))
            say("now (%ld,%ld)-(%ld,%ld) %s flags %04x", r.left, r.top, r.right, r.bottom,
                IsZoomed(hwnd) ? "maximized" : "normal", p->flags);
        break;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        HBRUSH b = CreateSolidBrush(RGB(40, 40, 48));
        FillRect(dc, &ps.rcPaint, b); DeleteObject(b);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int main(int argc, char **argv)
{
    WNDCLASSA wc = {0};
    HWND hwnd; MSG msg; RECT r, work; int i, top = 43;

    out = fopen("C:\\probes\\startup_max.txt", "w");
    if (!out) out = stdout;
    for (i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "peek")) peek = 1;
        else if (!strcmp(argv[i], "top") && i + 1 < argc) top = atoi(argv[++i]);
    }
    SetProcessDPIAware();
    start = GetTickCount();
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    say("work area (%ld,%ld)-(%ld,%ld), peek %d, caption %d", work.left, work.top, work.right, work.bottom,
        peek, GetSystemMetrics(SM_CYCAPTION));

    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "StartupMax";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassA(&wc);
    hwnd = CreateWindowExA(WS_EX_APPWINDOW | WS_EX_CONTROLPARENT | WS_EX_WINDOWEDGE, "StartupMax", "Start-up maximize probe",
                           WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                           work.left, work.top, work.right - work.left, work.bottom - work.top, 0, 0, wc.hInstance, 0);
    /* the normal (restored) position Altium uses */
    SetWindowPos(hwnd, 0, work.left + 57, top, (work.right - work.left) * 61 / 100, (work.bottom - work.top) * 75 / 100,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    SetWindowPos(hwnd, 0, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE);
    UpdateWindow(hwnd);
    Sleep(25);   /* Altium's work between showing and maximizing; Cocoa reacts meanwhile */
    say("ShowWindow(SW_SHOWMAXIMIZED)");
    ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    say("ShowWindow returned");

    SetTimer(hwnd, 1, 1500, NULL);
    while (GetMessageA(&msg, 0, 0, 0))
    {
        if (msg.message == WM_TIMER && msg.hwnd == hwnd)
        {
            GetWindowRect(hwnd, &r);
            say("final (%ld,%ld)-(%ld,%ld) %s", r.left, r.top, r.right, r.bottom, IsZoomed(hwnd) ? "maximized" : "normal");
            DestroyWindow(hwnd);
            continue;
        }
        TranslateMessage(&msg); DispatchMessageA(&msg);
    }
    if (out != stdout) fclose(out);
    return 0;
}
