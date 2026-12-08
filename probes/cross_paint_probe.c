/* cross_paint_probe: one process paints into another process's window, the way
 * Chromium's software compositor draws each page into the browser window of the host
 * program (Altium Designer's bundled CefSharp browser). Before patch 30 the drawing
 * was lost under Wine.
 *
 *   cross_paint_probe.exe              host: makes a white window, starts a painter,
 *                                      then counts red pixels in its own window
 *   cross_paint_probe.exe paint <hwnd> painter: fills that window's client area red
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static void pump(int ms)
{
    DWORD end = GetTickCount() + ms; MSG msg;
    do { while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(5); }
    while (GetTickCount() < end);
}

int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "paint"))
    {
        HWND target = (HWND)(ULONG_PTR)strtoull(argv[2], NULL, 16);
        RECT rc; HDC dc; HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
        GetClientRect(target, &rc);
        dc = GetDC(target);
        FillRect(dc, &rc, red);
        ReleaseDC(target, dc);
        printf("painter: filled %ldx%ld of %p\n", rc.right, rc.bottom, (void *)target);
        return 0;
    }

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"CrossPaint"; wc.hbrBackground = GetStockObject(WHITE_BRUSH);
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(L"CrossPaint", L"cross-process paint probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              200, 200, 400, 300, NULL, NULL, wc.hInstance, NULL);
    pump(500);

    char cmd[MAX_PATH + 64], self[MAX_PATH];
    STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi;
    GetModuleFileNameA(NULL, self, sizeof(self));
    snprintf(cmd, sizeof(cmd), "\"%s\" paint %p", self, (void *)hwnd);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { printf("cannot start painter\n"); return 2; }
    /* keep handling messages: the painter's flush is delivered to this window */
    for (int i = 0; i < 300 && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT; i++) pump(10);
    pump(500);

    RECT rc; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom, red = 0;
    HDC wdc = GetDC(hwnd), mdc = CreateCompatibleDC(wdc);
    BITMAPINFO bi = {0}; DWORD *bits;
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HBITMAP bmp = CreateDIBSection(wdc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    SelectObject(mdc, bmp);
    BitBlt(mdc, 0, 0, w, h, wdc, 0, 0, SRCCOPY);
    for (int i = 0; i < w * h; i++) if ((bits[i] & 0xffffff) == 0xff0000) red++;
    printf("host window %dx%d: %d%% red (painted by the other process)\n", w, h, red * 100 / (w * h));
    return red * 100 / (w * h) >= 90 ? 0 : 1;
}
