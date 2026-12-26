/* Read-only: prints the child windows of Altium's main window that lie in a given part of
 * it, in z-order (front first), with what Windows thinks of each: visible or not, clipped
 * against siblings or not, waiting for a paint or not. Changes nothing and sends no input.
 *
 *   panel_tree.exe [left%] [min width] [min height]     default 55 60 12
 *
 * left%: only windows whose left edge is at or right of that share of the main window's
 * width. Window texts are printed only for panel names, otherwise as a length. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static RECT mainr;
static int left_limit, min_w = 60, min_h = 12, count;

static int known(const WCHAR *t)
{
    static const WCHAR *names[] = { L"Properties", L"Components", L"Comments", L"Projects",
                                    L"Navigator", L"PCB", L"PCB Filter", L"Messages", NULL };
    int i;
    for (i = 0; names[i]; i++) if (!wcscmp(t, names[i])) return 1;
    return 0;
}

static void walk(HWND parent, int depth)
{
    HWND w; int z = 0;
    for (w = GetWindow(parent, GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT), z++)
    {
        WCHAR cls[64] = L"", text[64] = L""; RECT r, u; LONG st, ex; char label[80];
        GetWindowRect(w, &r);
        if (r.right <= left_limit) continue;
        if (r.right - r.left < min_w || r.bottom - r.top < min_h) continue;
        if (count++ > 600) return;
        GetClassNameW(w, cls, 64); GetWindowTextW(w, text, 64);
        st = GetWindowLongW(w, GWL_STYLE); ex = GetWindowLongW(w, GWL_EXSTYLE);
        if (known(text)) snprintf(label, sizeof(label), "\"%ls\"", text);
        else snprintf(label, sizeof(label), "(%d chars)", (int)wcslen(text));
        printf("%*sz%-2d %08lx %c%c%c%c%s %-34ls %-14s %ld,%ld %ldx%ld\n", depth * 2, "", z, (unsigned long)(ULONG_PTR)w,
               (st & WS_VISIBLE) ? 'V' : '-', IsWindowVisible(w) ? 'S' : '-',
               (st & WS_CLIPSIBLINGS) ? 's' : '-', (st & WS_CLIPCHILDREN) ? 'c' : '-',
               GetUpdateRect(w, &u, FALSE) ? " PAINT" : "      ", cls, label,
               r.left - mainr.left, r.top - mainr.top, r.right - r.left, r.bottom - r.top);
        if (depth < 14) walk(w, depth + 1);
    }
}

static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    WCHAR cls[64] = L"";
    GetClassNameW(w, cls, 64);
    if (!wcscmp(cls, L"TDocumentForm") && IsWindowVisible(w))
    {
        GetWindowRect(w, &mainr);
        left_limit = mainr.left + (mainr.right - mainr.left) * left_limit / 100;
        printf("main %ldx%ld; columns: z-order, handle, V=WS_VISIBLE S=shown s=clipsiblings c=clipchildren, class, text, x,y wxh\n",
               mainr.right - mainr.left, mainr.bottom - mainr.top);
        walk(w, 1);
        return FALSE;
    }
    return TRUE;
}

int main(int argc, char **argv)
{
    left_limit = argc > 1 ? atoi(argv[1]) : 55;
    if (argc > 2) min_w = atoi(argv[2]);
    if (argc > 3) min_h = atoi(argv[3]);
    SetProcessDPIAware();
    EnumWindows(top, 0);
    return 0;
}
