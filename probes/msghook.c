/* Logs the mouse-related messages that windows of one program receive, through global
 * WH_GETMESSAGE and WH_CALLWNDPROC hooks (the DLL is loaded into the program by the system).
 *   msghook.exe <seconds>
 * Writes C:\probes\msglog.txt: tick, process, thread, posted/sent, window, class, message, wParam, lParam.
 * Mouse moves are logged only while the right button is down.
 * Build: x86_64-w64-mingw32-gcc -shared -DHOOK_DLL msghook.c -o msghook.dll
 *        x86_64-w64-mingw32-gcc msghook.c -o msghook.exe */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#ifdef HOOK_DLL
static HANDLE file = INVALID_HANDLE_VALUE;
static char process[64];

static void logmsg(const char *kind, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    char cls[64] = "", line[300], path[MAX_PATH], *base;
    DWORD n;
    if (!((msg >= 0x200 && msg <= 0x20E) || msg == 0x21 || msg == 0x7B || msg == 0x215 || msg == 0x210
          || (msg >= 0x245 && msg <= 0x24F) || msg == 0x2A3 || msg == 0x8 || msg == 0x7)) return;
    if (msg == 0x200 && !(wp & 2)) return;
    if (!process[0])
    {
        GetModuleFileNameA(NULL, path, MAX_PATH);
        base = strrchr(path, '\\'); base = base ? base + 1 : path;
        lstrcpynA(process, base, sizeof(process));
    }
    if (file == INVALID_HANDLE_VALUE)
        file = CreateFileA("C:\\probes\\msglog.txt", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    GetClassNameA(hwnd, cls, sizeof(cls));
    n = snprintf(line, sizeof(line), "%lu %s %5lu %s %p [%.40s] msg %04x wp %llx lp %llx\n", GetTickCount(), process, GetCurrentThreadId(),
                 kind, hwnd, cls, msg, (unsigned long long)wp, (unsigned long long)lp);
    WriteFile(file, line, n, &n, NULL);
}

__declspec(dllexport) LRESULT CALLBACK getmsg_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0 && wp == PM_REMOVE) { MSG *m = (MSG *)lp; logmsg("post", m->hwnd, m->message, m->wParam, m->lParam); }
    return CallNextHookEx(NULL, code, wp, lp);
}

__declspec(dllexport) LRESULT CALLBACK callwnd_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0) { CWPSTRUCT *c = (CWPSTRUCT *)lp; logmsg("send", c->hwnd, c->message, c->wParam, c->lParam); }
    return CallNextHookEx(NULL, code, wp, lp);
}
#else
int main(int argc, char **argv)
{
    int seconds = argc > 1 ? atoi(argv[1]) : 60;
    HMODULE dll = LoadLibraryA("C:\\probes\\msghook.dll");
    HHOOK h1, h2; DWORD end; MSG msg;
    if (!dll) { printf("no msghook.dll\n"); return 1; }
    h1 = SetWindowsHookExA(WH_GETMESSAGE, (HOOKPROC)GetProcAddress(dll, "getmsg_proc"), dll, 0);
    h2 = SetWindowsHookExA(WH_CALLWNDPROC, (HOOKPROC)GetProcAddress(dll, "callwnd_proc"), dll, 0);
    printf("hooks %p %p, logging for %d s\n", h1, h2, seconds); fflush(stdout);
    end = GetTickCount() + seconds * 1000;
    while (GetTickCount() < end)
    {
        MsgWaitForMultipleObjects(0, NULL, FALSE, 200, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    }
    UnhookWindowsHookEx(h1); UnhookWindowsHookEx(h2);
    printf("done\n");
    return 0;
}
#endif
