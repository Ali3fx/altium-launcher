/* ExtractAssociatedIcon for a file without an extension (patch 38), as .NET's
 * Icon.ExtractAssociatedIcon() calls it at every start of Altium Designer (VaultExplorer's
 * CommonImagesManager). Windows returns shell32's generic file icon; Wine returned NULL.
 * Prints "ICON OK" when an icon comes back. */
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>

int main(void)
{
    WCHAR dir[MAX_PATH], path[MAX_PATH];
    WORD index = 0;
    HANDLE file;
    HICON icon;

    GetTempPathW(MAX_PATH, dir);
    swprintf(path, MAX_PATH, L"%sassoc_icon_probe_noext", dir);
    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    icon = ExtractAssociatedIconW(NULL, path, &index);
    DeleteFileW(path);
    printf("icon %p (%s)\n", icon, icon ? "ICON OK" : "NULL");
    return icon ? 0 : 2;
}
