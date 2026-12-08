/* A title-bar-less popup with a sizing frame (the styles of Altium's floating
 * panels) owned by an ordinary window.  Logs what the pointer does to it, for
 * testing resizing by its edges.  floater_test.exe <log file> [seconds] */
#include <windows.h>
#include <stdio.h>
static FILE *out; static HWND floater; static RECT last; static int last_hit = -1;
static void say(const char *what, long a, long b)
{
    RECT w, c; GetWindowRect(floater, &w); GetClientRect(floater, &c);
    fprintf(out, "%-14s %5ld %5ld   window %ld,%ld-%ld,%ld client %ldx%ld\n", what, a, b, w.left, w.top, w.right, w.bottom, c.right, c.bottom);
    fflush(out);
}
static LRESULT CALLBACK float_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SETCURSOR: if (LOWORD(lp) != last_hit) { last_hit = LOWORD(lp); say("hover hit", last_hit, 0); } break;
    case WM_NCLBUTTONDOWN: say("nc left down", wp, 0); break;
    case WM_LBUTTONDOWN: say("client down", (short)LOWORD(lp), (short)HIWORD(lp)); break;
    case WM_LBUTTONUP: say("client up", (short)LOWORD(lp), (short)HIWORD(lp)); break;
    case WM_ENTERSIZEMOVE: say("enter sizemove", 0, 0); break;
    case WM_EXITSIZEMOVE: say("exit sizemove", 0, 0); break;
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); FillRect((HDC)wp, &r, GetStockObject(DKGRAY_BRUSH)); return 1; }
    }
    return DefWindowProcA(h, msg, wp, lp);
}
static LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_TIMER) { RECT w; if (wp == 2) { PostQuitMessage(0); return 0; }
        GetWindowRect(floater, &w); if (!EqualRect(&w, &last)) { last = w; say("rect", 0, 0); } return 0; }
    if (msg == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcA(h, msg, wp, lp);
}
int main(int argc, char **argv)
{
    WNDCLASSA wc = {0}; MSG msg; HWND top; int secs = argc > 2 ? atoi(argv[2]) : 20;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    out = fopen(argc > 1 ? argv[1] : "floater_test.log", "w"); if (!out) return 1;
    wc.hInstance = GetModuleHandleA(0); wc.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    wc.lpfnWndProc = main_proc; wc.lpszClassName = "FloaterTestMain"; wc.hbrBackground = GetStockObject(WHITE_BRUSH); RegisterClassA(&wc);
    wc.lpfnWndProc = float_proc; wc.lpszClassName = "FloaterTest"; wc.hbrBackground = 0; RegisterClassA(&wc);
    top = CreateWindowA("FloaterTestMain", "Resize test (closes by itself)", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 300, 1200, 900, 0, 0, wc.hInstance, 0);
    floater = CreateWindowExA(0x100, "FloaterTest", "", 0x868c0000 | WS_VISIBLE, 500, 500, 410, 400, top, 0, wc.hInstance, 0);
    fprintf(out, "dpi %u\n", GetDpiForWindow(floater)); say("start", 0, 0);
    SetTimer(top, 1, 200, 0); SetTimer(top, 2, secs * 1000, 0);
    while (GetMessageA(&msg, 0, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    say("end", 0, 0); fclose(out); return 0;
}
