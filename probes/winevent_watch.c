/* winevent_watch: logs, in the order they happened, the accessibility events of a
 * program's windows: foreground changes, focus, show/hide, re-parenting, destruction.
 * Out-of-context WinEvent hooks queue events in order, so this shows the exact sequence
 * of what polling sees as simultaneous. Used to compare Altium Designer on Windows and
 * on Wine when its floating panel container is hidden while active.
 *
 *   winevent_watch.exe <seconds>
 * Follows the process that owns the visible TDocumentForm.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static DWORD pid, t0;

static void describe(HWND h, char *out, int len)
{
    WCHAR cls[64] = L"";
    if (!h) { snprintf(out, len, "none"); return; }
    GetClassNameW(h, cls, 64);
    snprintf(out, len, "%p[%ls]", h, cls);
}

static const char *ev_name(DWORD e)
{
    switch (e)
    {
    case EVENT_SYSTEM_FOREGROUND: return "foreground";
    case EVENT_OBJECT_FOCUS: return "focus";
    case EVENT_OBJECT_SHOW: return "show";
    case EVENT_OBJECT_HIDE: return "hide";
    case EVENT_OBJECT_PARENTCHANGE: return "parent";
    case EVENT_OBJECT_DESTROY: return "destroy";
    case EVENT_OBJECT_CREATE: return "create";
    default: return "?";
    }
}

static void CALLBACK hook(HWINEVENTHOOK h, DWORD event, HWND hwnd, LONG obj, LONG child, DWORD thread, DWORD time)
{
    char d[128], p[128], a[128];
    WCHAR cls[64] = L"";
    GUITHREADINFO gi = { sizeof(gi) };
    if (!hwnd || obj != OBJID_WINDOW || child != CHILDID_SELF) return;
    GetClassNameW(hwnd, cls, 64);
    /* show/hide/create/destroy of every child is a lot: keep panels, forms, views, containers */
    if ((event == EVENT_OBJECT_SHOW || event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_CREATE || event == EVENT_OBJECT_DESTROY) &&
        !wcsstr(cls, L"Form") && !wcsstr(cls, L"ClientBar") && !wcsstr(cls, L"View") && !wcsstr(cls, L"Panel")) return;
    describe(hwnd, d, sizeof(d));
    describe(GetAncestor(hwnd, GA_PARENT), p, sizeof(p));
    GetGUIThreadInfo(thread, &gi);
    describe(gi.hwndActive, a, sizeof(a));
    printf("%6lu %-10s %s parent %s active-now %s\n", time - t0, ev_name(event), d, p, a);
}

static HWND main_wnd;
static BOOL CALLBACK find_main(HWND w, LPARAM l)
{
    WCHAR cls[64] = L"";
    GetClassNameW(w, cls, 64);
    if (!wcscmp(cls, L"TDocumentForm") && IsWindowVisible(w)) { main_wnd = w; return FALSE; }
    return TRUE;
}

int main(int argc, char **argv)
{
    DWORD end; MSG msg;
    setvbuf(stdout, NULL, _IONBF, 0);
    while (!main_wnd) { EnumWindows(find_main, 0); if (!main_wnd) Sleep(500); }
    GetWindowThreadProcessId(main_wnd, &pid);
    t0 = GetTickCount();
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, hook, pid, 0, WINEVENT_OUTOFCONTEXT);
    SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_FOCUS, NULL, hook, pid, 0, WINEVENT_OUTOFCONTEXT);
    SetWinEventHook(EVENT_OBJECT_PARENTCHANGE, EVENT_OBJECT_PARENTCHANGE, NULL, hook, pid, 0, WINEVENT_OUTOFCONTEXT);
    printf("watching process %lx; open the project now\n", pid);
    end = GetTickCount() + (argc > 1 ? atoi(argv[1]) : 300) * 1000;
    while (GetTickCount() < end)
    {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
    return 0;
}
