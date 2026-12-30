/* What window hooks cost per message. Wine asks its server three times for every hook
 * call (start_hook_chain, get_hook_info in CallNextHookEx, finish_hook_chain); Altium
 * Designer's toolkits keep WH_CALLWNDPROC, WH_CALLWNDPROCRET and WH_GETMESSAGE hooks, so
 * every message it sends pays that six times over.
 *
 *   hook_bench.exe [hooks per kind]      default 1
 *
 * Times 20000 SendMessage calls to a window of the same thread, and 20000 posted messages
 * through PeekMessage, with no hooks and with thread hooks of the three kinds, and prints
 * microseconds per message. It also checks that the hooks were called the right number of
 * times, in the right order, and that a hook removed in the middle is not called again.
 * Build: x86_64-w64-mingw32-gcc hook_bench.c -o hook_bench.exe -luser32 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#define N 20000
#define MAXH 8
static HHOOK cwp[MAXH], ret[MAXH], getmsg[MAXH];
static unsigned int cwp_calls[MAXH], ret_calls[MAXH], get_calls[MAXH], order_errors, last;
static int check_order, self_remove = -1;    /* index of the WH_CALLWNDPROC hook that unhooks itself once */

#define HOOKPROC_N(kind, arr, calls, i) \
    static LRESULT CALLBACK kind##_proc##i(int code, WPARAM wp, LPARAM lp) \
    { \
        if (#kind[0] == 'c') { if (check_order && last != (unsigned)(i) - 1) order_errors++; last = i; \
            if (self_remove == i) { self_remove = -1; UnhookWindowsHookEx(arr[i]); arr[i] = 0; } } \
        calls[i]++; return CallNextHookEx(0, code, wp, lp); \
    }
#define ALL(kind, arr, calls) HOOKPROC_N(kind, arr, calls, 0) HOOKPROC_N(kind, arr, calls, 1) HOOKPROC_N(kind, arr, calls, 2) \
    HOOKPROC_N(kind, arr, calls, 3) HOOKPROC_N(kind, arr, calls, 4) HOOKPROC_N(kind, arr, calls, 5) \
    HOOKPROC_N(kind, arr, calls, 6) HOOKPROC_N(kind, arr, calls, 7) \
    static HOOKPROC kind##_procs[MAXH] = { kind##_proc0, kind##_proc1, kind##_proc2, kind##_proc3, kind##_proc4, kind##_proc5, kind##_proc6, kind##_proc7 };
ALL(c, cwp, cwp_calls)
ALL(r, ret, ret_calls)
ALL(g, getmsg, get_calls)

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_USER + 1) return wp + 1;
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static double now_us(void)
{
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e6 / f.QuadPart;
}

static void run(HWND hwnd, const char *label)
{
    double t; int i; MSG msg; LRESULT sum = 0;

    check_order = 1;
    t = now_us();
    for (i = 0; i < N; i++) { last = (unsigned)-1; sum += SendMessageA(hwnd, WM_USER + 1, i, 0); }
    check_order = 0;
    printf("%-22s send %6.1f us", label, (now_us() - t) / N);
    t = now_us();
    for (i = 0; i < N; i++)
    {
        PostMessageA(hwnd, WM_USER + 2, i, 0);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    }
    printf("   post+peek %6.1f us%s\n", (now_us() - t) / N, sum == (LRESULT)N * (N + 1) / 2 ? "" : "   WRONG RESULTS");
    fflush(stdout);
}

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 1, i, bad = 0; WNDCLASSA wc = {0}; HWND hwnd; DWORD tid = GetCurrentThreadId();
    unsigned int before;

    if (n < 1) n = 1; if (n > MAXH) n = MAXH;
    wc.lpfnWndProc = proc; wc.lpszClassName = "hook_bench"; wc.hInstance = GetModuleHandleA(NULL); RegisterClassA(&wc);
    hwnd = CreateWindowA("hook_bench", "", WS_OVERLAPPED, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);

    run(hwnd, "no hooks");
    /* the last one set is called first: set them from the highest index down */
    for (i = n - 1; i >= 0; i--)
    {
        cwp[i] = SetWindowsHookExA(WH_CALLWNDPROC, c_procs[i], NULL, tid);
        ret[i] = SetWindowsHookExA(WH_CALLWNDPROCRET, r_procs[i], NULL, tid);
        getmsg[i] = SetWindowsHookExA(WH_GETMESSAGE, g_procs[i], NULL, tid);
    }
    run(hwnd, n == 1 ? "1 hook of each kind" : "hooks of each kind");
    for (i = 0; i < n; i++)
    {
        if (cwp_calls[i] != N || ret_calls[i] != N) bad++;
        if (get_calls[i] < N) bad++;
    }
    printf("calls per hook: wndproc %u, wndprocret %u, getmessage %u; order errors %u%s\n",
           cwp_calls[0], ret_calls[0], get_calls[0], order_errors, bad || order_errors ? "   WRONG" : "   ok");

    /* a hook that removes itself still passes the message on, and is not called again */
    if (n >= 2)
    {
        unsigned int c0 = cwp_calls[0], c1 = cwp_calls[1];
        self_remove = 0;
        SendMessageA(hwnd, WM_USER + 1, 1, 0);
        SendMessageA(hwnd, WM_USER + 1, 1, 0);
        printf("self-removing hook: it ran %u time(s) (want 1), the next one %u (want 2)%s\n", cwp_calls[0] - c0, cwp_calls[1] - c1,
               cwp_calls[0] - c0 == 1 && cwp_calls[1] - c1 == 2 ? "   ok" : "   WRONG");
    }
    /* a hook added later is called first */
    before = cwp_calls[n - 1];
    {
        HHOOK extra = SetWindowsHookExA(WH_CALLWNDPROC, c_procs[MAXH - 1], NULL, tid); unsigned int e = cwp_calls[MAXH - 1];
        SendMessageA(hwnd, WM_USER + 1, 1, 0);
        printf("hook added later: it ran %u time(s) (want 1), the old one %u (want 1)%s\n", cwp_calls[MAXH - 1] - e, cwp_calls[n - 1] - before,
               cwp_calls[MAXH - 1] - e == 1 && cwp_calls[n - 1] - before == 1 ? "   ok" : "   WRONG");
        UnhookWindowsHookEx(extra);
        e = cwp_calls[MAXH - 1]; before = cwp_calls[n - 1];
        SendMessageA(hwnd, WM_USER + 1, 1, 0);
        printf("and removed again: it ran %u time(s) (want 0), the old one %u (want 1)%s\n", cwp_calls[MAXH - 1] - e, cwp_calls[n - 1] - before,
               cwp_calls[MAXH - 1] - e == 0 && cwp_calls[n - 1] - before == 1 ? "   ok" : "   WRONG");
    }
    for (i = 0; i < n; i++) { if (cwp[i]) UnhookWindowsHookEx(cwp[i]); UnhookWindowsHookEx(ret[i]); UnhookWindowsHookEx(getmsg[i]); }
    run(hwnd, "hooks removed");
    printf("done\n");
    return 0;
}
