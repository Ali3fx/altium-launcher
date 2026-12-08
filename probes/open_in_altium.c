/* Asks a running Altium Designer to open a file, as if it had been dropped on
 * the main window. Lets a test open a document without anyone clicking.
 *   open_in_altium.exe "C:\path\to\file.PcbDoc"
 * Build: x86_64-w64-mingw32-gcc open_in_altium.c -o open_in_altium.exe -municode
 */
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>

static HWND found;
static BOOL CALLBACK top(HWND w, LPARAM unused)
{
    WCHAR cls[80] = L"";
    GetClassNameW(w, cls, 80);
    if (!wcscmp(cls, L"TDocumentForm") && IsWindowVisible(w)) { found = w; return FALSE; }
    return TRUE;
}

int wmain(int argc, WCHAR **argv)
{
    DWORD pid = 0;
    SIZE_T chars, size;
    HANDLE process;
    BYTE *local, *remote;
    DROPFILES *drop;

    if (argc < 2) { printf("usage: open_in_altium <file>\n"); return 2; }
    {   /* Accept an unquoted path with spaces: join the arguments, drop stray quotes. */
        static WCHAR path[1024];
        WCHAR *q;
        int i;
        for (i = 1; i < argc; i++) { if (i > 1) wcscat(path, L" "); wcsncat(path, argv[i], 1000 - wcslen(path)); }
        while ((q = wcschr(path, '"'))) memmove(q, q + 1, (wcslen(q + 1) + 1) * sizeof(WCHAR));
        argv[1] = path;
    }
    EnumWindows(top, 0);
    if (!found) { printf("Altium's main window was not found\n"); return 1; }
    GetWindowThreadProcessId(found, &pid);
    chars = wcslen(argv[1]) + 2;                      /* path + double terminator */
    size = sizeof(*drop) + chars * sizeof(WCHAR);
    local = calloc(1, size);
    drop = (DROPFILES *)local;
    drop->pFiles = sizeof(*drop);
    drop->pt.x = drop->pt.y = 200;
    drop->fWide = TRUE;
    wcscpy((WCHAR *)(local + sizeof(*drop)), argv[1]);

    process = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_WRITE, FALSE, pid);
    remote = process ? VirtualAllocEx(process, NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : NULL;
    if (!remote || !WriteProcessMemory(process, remote, local, size, NULL)) {
        printf("could not write into Altium's process (error %lu)\n", GetLastError());
        return 1;
    }
    PostMessageW(found, WM_DROPFILES, (WPARAM)remote, 0);
    printf("asked window %p (pid %04lx) to open %ls\n", found, pid, argv[1]);
    return 0;
}
