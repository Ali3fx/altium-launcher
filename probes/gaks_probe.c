/* gaks_probe: does GetAsyncKeyState run window procedures? On Windows it never does.
 * Wine used to handle every pending driver event inside it, so a Mac "window got focus"
 * event ran WM_ACTIVATE etc. in the middle of the program's code (Altium Designer then
 * failed at start-up, patch 31).
 *
 *   gaks_probe.exe [seconds]
 *
 * Shows a window and calls GetAsyncKeyState in a loop without handling messages, while
 * the tester moves focus away from the app and back. Prints how many messages reached
 * the window procedure from inside GetAsyncKeyState (must be 0).
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static volatile int inside, during, total;

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    total++;
    if (inside)
    {
        if (during++ < 10) printf("  message %#x inside GetAsyncKeyState\n", m);
    }
    return DefWindowProcW(h, m, w, l);
}

int main(int argc, char **argv)
{
    int seconds = argc > 1 ? atoi(argv[1]) : 15;
    WNDCLASSW wc = {0};
    MSG msg;

    setvbuf(stdout, NULL, _IONBF, 0);
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"GaksProbe";
    wc.hbrBackground = GetStockObject(WHITE_BRUSH);
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(L"GaksProbe", L"GetAsyncKeyState probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              300, 300, 400, 200, NULL, NULL, wc.hInstance, NULL);
    for (int i = 0; i < 50; i++) { while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg); Sleep(10); }
    printf("ready\n");

    DWORD end = GetTickCount() + seconds * 1000;
    while (GetTickCount() < end)
    {
        inside = 1;
        GetAsyncKeyState(VK_SHIFT);
        inside = 0;
        Sleep(5);
    }
    printf("messages inside GetAsyncKeyState: %d (of %d to the window)\n", during, total);
    DestroyWindow(hwnd);
    return during ? 1 : 0;
}
