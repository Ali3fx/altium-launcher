/* Which key presses a Windows program gets for the Mac's keys: prints every key-down message
 * with the state of Control, Alt and Shift, and WM_COMMAND-style clipboard messages.
 *
 *   key_log_probe.exe [seconds]
 *
 * Used with winemac's test aid (WINE_MAC_TEST_MOUSE, lines "100 key <Mac key code> <modifiers>
 * <characters>", modifiers 1 = control, 2 = shift, 4 = option, 8 = command) to see what
 * Command-C, Command-S and so on turn into, with and without the Mac driver's
 * LeftCommandIsCtrl/RightCommandIsCtrl settings.
 *
 * Build: probes/build.sh key_log_probe */
#include <windows.h>
#include <stdio.h>

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN)
    {
        if (wp != VK_CONTROL && wp != VK_MENU && wp != VK_SHIFT && wp != VK_LWIN && wp != VK_RWIN)
        {
            printf("KEY %s%s%s%s%c (vkey %02x)\n",
                   GetKeyState(VK_CONTROL) < 0 ? "Ctrl+" : "", GetKeyState(VK_MENU) < 0 ? "Alt+" : "",
                   GetKeyState(VK_SHIFT) < 0 ? "Shift+" : "", (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) ? "Win+" : "",
                   (wp >= 'A' && wp <= 'Z') || (wp >= '0' && wp <= '9') ? (char)wp : '?', (unsigned)wp);
            fflush(stdout);
        }
        return 0;   /* no menu mode for Alt combinations */
    }
    if (msg == WM_SYSCHAR || msg == WM_SYSKEYUP) return 0;
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int main(int argc, char **argv)
{
    WNDCLASSA wc = {0}; MSG m; HWND hwnd; DWORD end = GetTickCount() + (argc > 1 ? atoi(argv[1]) : 15) * 1000;

    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "keylog";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassA(&wc);
    hwnd = CreateWindowA("keylog", "key log", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 400, 200, NULL, NULL, wc.hInstance, NULL);
    SetForegroundWindow(hwnd); SetFocus(hwnd);
    printf("ready\n"); fflush(stdout);
    while ((int)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(10);
    }
    printf("done\n");
    return 0;
}
