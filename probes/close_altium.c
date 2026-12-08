/* Asks a running Altium Designer to close normally, as if its window's close button had
 * been clicked, so it can save preferences and release its licence the way it does on
 * a normal exit. Build: x86_64-w64-mingw32-gcc close_altium.c -o close_altium.exe */
#include <windows.h>
#include <stdio.h>
static HWND found;
static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    WCHAR cls[80] = L"";
    GetClassNameW(w, cls, 80);
    if (!wcscmp(cls, L"TDocumentForm") && IsWindowVisible(w)) { found = w; return FALSE; }
    return TRUE;
}
int main(void)
{
    EnumWindows(top, 0);
    if (!found) { printf("Altium's main window was not found\n"); return 1; }
    /* the title-bar close command; a bare WM_CLOSE is ignored by Altium's main form */
    PostMessageW(found, WM_SYSCOMMAND, SC_CLOSE, 0);
    printf("asked window %p to close\n", found);
    return 0;
}
