/* Window hook behaviour, for patch 58 (the thread keeps its hook chains instead of asking
 * the server for every call). Each case prints one line: the order in which hook
 * procedures ran, and the values they saw or returned, then "ok" or "WRONG" against what
 * Windows does. Run it twice and compare, the second time with WINE_NO_HOOK_CACHE=1 (the
 * server is asked each time, as before the patch): the output must be the same.
 *
 *   hook_test.exe
 *
 * Build: x86_64-w64-mingw32-gcc hook_test.c -o hook_test.exe -luser32 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static char trace[512];
static HHOOK hooks[8];
static HWND hwnd;
static int stop_at = -1, remove_self = -1, remove_next = -1, add_from = -1, nest_from = -1, twice = -1;
static int failures;

static void note(char c) { size_t n = strlen(trace); if (n < sizeof(trace) - 1) { trace[n] = c; trace[n + 1] = 0; } }

static void check(const char *name, const char *want)
{
    int ok = !strcmp(trace, want);
    if (!ok) failures++;
    printf("%-34s %-28s %s\n", name, trace, ok ? "ok" : "WRONG, want"); if (!ok) printf("%-34s %s\n", "", want);
    fflush(stdout); trace[0] = 0;
}

static LRESULT CALLBACK late_proc(int code, WPARAM wp, LPARAM lp)
{
    CWPSTRUCT *cwp = (CWPSTRUCT *)lp;
    if (code == HC_ACTION && cwp->message >= WM_USER) note('L');
    return CallNextHookEx(0, code, wp, lp);
}

static LRESULT cwp_common(int i, int code, WPARAM wp, LPARAM lp)
{
    CWPSTRUCT *cwp = (CWPSTRUCT *)lp;
    LRESULT ret;

    if (code != HC_ACTION || cwp->message < WM_USER) return CallNextHookEx(0, code, wp, lp);
    note('a' + i);
    if (cwp->message == WM_USER + 7) return CallNextHookEx(0, code, wp, lp);  /* the nested message */
    if (remove_self == i) { remove_self = -1; UnhookWindowsHookEx(hooks[i]); hooks[i] = 0; note('-'); }
    if (remove_next == i) { remove_next = -1; UnhookWindowsHookEx(hooks[i + 1]); hooks[i + 1] = 0; note('x'); }
    if (add_from == i) { add_from = -1; hooks[7] = SetWindowsHookExW(WH_CALLWNDPROC, late_proc, NULL, GetCurrentThreadId()); note('+'); }
    if (nest_from == i) { nest_from = -1; note('('); SendMessageW(hwnd, WM_USER + 7, 0, 0); note(')'); }
    if (stop_at == i) { note('!'); return 0; }
    ret = CallNextHookEx(0, code, wp, lp);
    if (twice == i) { twice = -1; note('2'); CallNextHookEx(0, code, wp, lp); }
    return ret;
}
static LRESULT CALLBACK cwp0(int code, WPARAM wp, LPARAM lp) { return cwp_common(0, code, wp, lp); }
static LRESULT CALLBACK cwp1(int code, WPARAM wp, LPARAM lp) { return cwp_common(1, code, wp, lp); }
static LRESULT CALLBACK cwp2(int code, WPARAM wp, LPARAM lp) { return cwp_common(2, code, wp, lp); }
static const HOOKPROC cwp_procs[3] = { cwp0, cwp1, cwp2 };

static void set_three(void)
{
    int i;
    /* the hook set last is called first: a, b, c */
    for (i = 0; i < 3; i++) if (hooks[i]) { UnhookWindowsHookEx(hooks[i]); hooks[i] = 0; }
    if (hooks[7]) { UnhookWindowsHookEx(hooks[7]); hooks[7] = 0; }
    for (i = 2; i >= 0; i--) hooks[i] = SetWindowsHookExW(WH_CALLWNDPROC, cwp_procs[i], NULL, GetCurrentThreadId());
}

/* WH_CALLWNDPROCRET: sees the result */
static LRESULT CALLBACK ret_proc(int code, WPARAM wp, LPARAM lp)
{
    CWPRETSTRUCT *r = (CWPRETSTRUCT *)lp;
    if (code == HC_ACTION && r->message == WM_USER + 1) { note('r'); note('0' + (int)r->lResult); }
    return CallNextHookEx(0, code, wp, lp);
}

/* WH_GETMESSAGE: two hooks, each changes the message it is shown */
static LRESULT CALLBACK get1(int code, WPARAM wp, LPARAM lp)
{
    MSG *msg = (MSG *)lp;
    if (code == HC_ACTION && wp == PM_REMOVE && msg->message == WM_USER + 2) { note('g'); note('0' + (int)msg->wParam); msg->wParam += 1; }
    return CallNextHookEx(0, code, wp, lp);
}
static LRESULT CALLBACK get2(int code, WPARAM wp, LPARAM lp)
{
    MSG *msg = (MSG *)lp;
    if (code == HC_ACTION && wp == PM_REMOVE && msg->message == WM_USER + 2) { note('h'); note('0' + (int)msg->wParam); msg->wParam += 2; }
    return CallNextHookEx(0, code, wp, lp);
}

/* WH_CBT: sees a window being made, and can refuse it */
static int refuse;
static LRESULT CALLBACK cbt_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_CREATEWND)
    {
        CBT_CREATEWNDA *c = (CBT_CREATEWNDA *)lp;
        note('C'); note(c->lpcs->cx == 123 ? 's' : '?');
        if (refuse) return 1;
    }
    return CallNextHookEx(0, code, wp, lp);
}
static LRESULT CALLBACK cbt_once(int code, WPARAM wp, LPARAM lp)
{
    /* the usual one-shot hook: removes itself, then passes the call on */
    if (code == HCBT_CREATEWND) { note('o'); UnhookWindowsHookEx(hooks[5]); hooks[5] = 0; }
    return CallNextHookEx(0, code, wp, lp);
}

/* an ANSI and a Unicode hook see the same text message */
static LRESULT CALLBACK text_a(int code, WPARAM wp, LPARAM lp)
{
    CWPSTRUCT *cwp = (CWPSTRUCT *)lp;
    if (code == HC_ACTION && cwp->message == WM_SETTEXT) { note('A'); note(!strcmp((const char *)cwp->lParam, "text") ? 'y' : 'n'); }
    return CallNextHookEx(0, code, wp, lp);
}
static LRESULT CALLBACK text_w(int code, WPARAM wp, LPARAM lp)
{
    CWPSTRUCT *cwp = (CWPSTRUCT *)lp;
    if (code == HC_ACTION && cwp->message == WM_SETTEXT) { note('W'); note(!lstrcmpW((const WCHAR *)cwp->lParam, L"text") ? 'y' : 'n'); }
    return CallNextHookEx(0, code, wp, lp);
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_USER + 1) { note('.'); return 5; }
    if (msg == WM_USER + 2) { note('p'); note('0' + (int)wp); return 0; }
    if (msg == WM_USER + 7) { note(','); return 0; }
    return DefWindowProcW(h, msg, wp, lp);
}

/* another thread sets and removes a hook for the main thread, and has hooks of its own */
static DWORD main_tid;
static HANDLE step, stepped;
static HHOOK foreign;
static LRESULT CALLBACK foreign_proc(int code, WPARAM wp, LPARAM lp)
{
    CWPSTRUCT *cwp = (CWPSTRUCT *)lp;
    if (code == HC_ACTION && cwp->message >= WM_USER) note('F');
    return CallNextHookEx(0, code, wp, lp);
}
static unsigned int own_calls;
static LRESULT CALLBACK own_proc(int code, WPARAM wp, LPARAM lp) { own_calls++; return CallNextHookEx(0, code, wp, lp); }
static DWORD WINAPI other_thread(void *arg)
{
    WaitForSingleObject(step, INFINITE);
    foreign = SetWindowsHookExW(WH_CALLWNDPROC, foreign_proc, GetModuleHandleW(NULL), main_tid);
    SetEvent(stepped);
    WaitForSingleObject(step, INFINITE);
    UnhookWindowsHookEx(foreign);
    SetEvent(stepped);
    return 0;
}
static DWORD WINAPI short_thread(void *arg)
{
    HHOOK a = SetWindowsHookExW(WH_CALLWNDPROC, own_proc, NULL, GetCurrentThreadId());
    HHOOK b = SetWindowsHookExW(WH_GETMESSAGE, own_proc, NULL, GetCurrentThreadId());
    HWND w = CreateWindowA("hook_test", "", WS_OVERLAPPED, 0, 0, 10, 10, NULL, NULL, GetModuleHandleA(NULL), NULL);
    MSG msg; int i;
    for (i = 0; i < 20; i++) SendMessageW(w, WM_USER + 9, 0, 0);
    PostMessageW(w, WM_USER + 9, 0, 0);
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    if ((ULONG_PTR)arg & 1) { UnhookWindowsHookEx(a); UnhookWindowsHookEx(b); DestroyWindow(w); }
    return 0;   /* every other thread leaves its hooks and window to be cleaned up */
}

int main(void)
{
    WNDCLASSA wc = {0}; MSG msg; HWND child; HANDLE thread; int i;

    wc.lpfnWndProc = proc; wc.lpszClassName = "hook_test"; wc.hInstance = GetModuleHandleA(NULL); RegisterClassA(&wc);
    hwnd = CreateWindowA("hook_test", "", WS_OVERLAPPED, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);
    main_tid = GetCurrentThreadId();

    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("no hooks", ".");
    set_three();
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("three hooks", "abc.");
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("again", "abc.");
    stop_at = 1; SendMessageW(hwnd, WM_USER + 1, 0, 0); stop_at = -1;
                                                                  check("the second does not pass it on", "ab!.");
    remove_self = 0; SendMessageW(hwnd, WM_USER + 1, 0, 0);       check("the first removes itself", "a-bc.");
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("and is gone", "bc.");
    set_three();
    remove_self = 1; SendMessageW(hwnd, WM_USER + 1, 0, 0);       check("the second removes itself", "ab-c.");
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("and is gone", "ac.");
    set_three();
    remove_next = 0; SendMessageW(hwnd, WM_USER + 1, 0, 0);       check("the first removes the second", "axc.");
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("and it stays gone", "ac.");
    set_three();
    remove_next = 1; SendMessageW(hwnd, WM_USER + 1, 0, 0);       check("the second removes the last", "abx.");
    set_three();
    add_from = 1; SendMessageW(hwnd, WM_USER + 1, 0, 0);          check("the second sets a new hook", "ab+c.");
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("which runs first from then on", "Labc.");
    set_three();
    nest_from = 1; SendMessageW(hwnd, WM_USER + 1, 0, 0);         check("the second sends a message", "ab(abc,)c.");
    nest_from = 0; remove_self = 0; SendMessageW(hwnd, WM_USER + 1, 0, 0);
                                                                  check("removes itself, then sends one", "a-(bc,)bc.");
    set_three();
    twice = 0; SendMessageW(hwnd, WM_USER + 1, 0, 0);             check("the first passes it on twice", "abc2bc.");
    trace[0] = 0; CallNextHookEx(0, HC_ACTION, 0, 0);             check("CallNextHookEx outside a hook", "");
    for (i = 0; i < 3; i++) { UnhookWindowsHookEx(hooks[i]); hooks[i] = 0; }
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("all removed", ".");

    hooks[3] = SetWindowsHookExW(WH_CALLWNDPROCRET, ret_proc, NULL, main_tid);
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("a hook on the result", ".r5");
    UnhookWindowsHookEx(hooks[3]);

    hooks[3] = SetWindowsHookExW(WH_GETMESSAGE, get2, NULL, main_tid);
    hooks[4] = SetWindowsHookExW(WH_GETMESSAGE, get1, NULL, main_tid);
    PostMessageW(hwnd, WM_USER + 2, 1, 0);
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
                                                                  check("two hooks change a posted message", "g1h2p4");
    UnhookWindowsHookEx(hooks[3]); UnhookWindowsHookEx(hooks[4]);

    hooks[3] = SetWindowsHookExA(WH_CBT, cbt_proc, NULL, main_tid);
    child = CreateWindowA("hook_test", "", WS_OVERLAPPED, 0, 0, 123, 50, NULL, NULL, wc.hInstance, NULL);
    note(child ? 'w' : '0');                                      check("a hook sees a window made", "Csw");
    if (child) DestroyWindow(child);
    refuse = 1; child = CreateWindowA("hook_test", "", WS_OVERLAPPED, 0, 0, 123, 50, NULL, NULL, wc.hInstance, NULL); refuse = 0;
    note(child ? 'w' : '0');                                      check("and refuses one", "Cs0");
    hooks[5] = SetWindowsHookExA(WH_CBT, cbt_once, NULL, main_tid);
    child = CreateWindowA("hook_test", "", WS_OVERLAPPED, 0, 0, 123, 50, NULL, NULL, wc.hInstance, NULL);
    note(child ? 'w' : '0');                                      check("a one-shot hook before it", "oCsw");
    if (child) DestroyWindow(child);
    child = CreateWindowA("hook_test", "", WS_OVERLAPPED, 0, 0, 123, 50, NULL, NULL, wc.hInstance, NULL);
    note(child ? 'w' : '0');                                      check("which is gone the next time", "Csw");
    if (child) DestroyWindow(child);
    UnhookWindowsHookEx(hooks[3]);

    hooks[3] = SetWindowsHookExW(WH_CALLWNDPROC, text_w, NULL, main_tid);
    hooks[4] = SetWindowsHookExA(WH_CALLWNDPROC, text_a, NULL, main_tid);
    /* the text is not converted for a hook: each sees what the sender passed */
    SendMessageW(hwnd, WM_SETTEXT, 0, (LPARAM)L"text");           check("ANSI then Unicode hook, W message", "AnWy");
    SendMessageA(hwnd, WM_SETTEXT, 0, (LPARAM)"text");            check("ANSI then Unicode hook, A message", "AyWn");
    UnhookWindowsHookEx(hooks[3]); UnhookWindowsHookEx(hooks[4]);

    step = CreateEventA(NULL, FALSE, FALSE, NULL); stepped = CreateEventA(NULL, FALSE, FALSE, NULL);
    thread = CreateThread(NULL, 0, other_thread, NULL, 0, NULL);
    set_three();
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("before another thread's hook", "abc.");
    SetEvent(step); WaitForSingleObject(stepped, 5000);
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("another thread set one for us", "Fabc.");
    SetEvent(step); WaitForSingleObject(stepped, 5000);
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("and removed it", "abc.");
    WaitForSingleObject(thread, 5000); CloseHandle(thread);

    for (i = 0; i < 200; i++)
    {
        thread = CreateThread(NULL, 0, short_thread, (void *)(ULONG_PTR)i, 0, NULL);
        WaitForSingleObject(thread, 5000); CloseHandle(thread);
    }
    note(own_calls >= 200 * 21 ? 'y' : 'n');                      check("200 threads with hooks come and go", "y");
    SendMessageW(hwnd, WM_USER + 1, 0, 0);                        check("our hooks are as they were", "abc.");
    for (i = 0; i < 3; i++) UnhookWindowsHookEx(hooks[i]);

    printf(failures ? "HOOKS: %d WRONG\n" : "HOOKS OK\n", failures);
    return failures != 0;
}
