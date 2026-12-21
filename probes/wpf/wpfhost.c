/* Starts a .NET (Core) app with a given runtime folder, the way Altium Designer starts its
 * bundled .NET 10: hostfxr from <exe dir>\dotnet, app <exe name>.dll next to the exe.
 * Build: x86_64-w64-mingw32-gcc -municode wpfhost.c -o wpftest.exe */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

struct hostfxr_initialize_parameters { size_t size; const wchar_t *host_path; const wchar_t *dotnet_root; };
typedef int (__cdecl *init_fn)(int, const wchar_t **, const struct hostfxr_initialize_parameters *, void **);
typedef int (__cdecl *run_fn)(void *);

int wmain(int argc, wchar_t **argv)
{
    wchar_t exe[MAX_PATH], dir[MAX_PATH], root[MAX_PATH], fxr[MAX_PATH], app[MAX_PATH], pattern[MAX_PATH];
    const wchar_t **args = calloc(argc + 2, sizeof(*args));
    struct hostfxr_initialize_parameters params = {sizeof(params)};
    WIN32_FIND_DATAW fd; HANDLE find; HMODULE lib; init_fn init; run_fn run; void *handle; int rc, i;

    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wcscpy(dir, exe); *wcsrchr(dir, L'\\') = 0;
    swprintf(root, MAX_PATH, L"%ls\\dotnet", dir);
    swprintf(pattern, MAX_PATH, L"%ls\\host\\fxr\\*", root);
    fxr[0] = 0;
    if ((find = FindFirstFileW(pattern, &fd)) != INVALID_HANDLE_VALUE) {
        do if (fd.cFileName[0] != L'.') swprintf(fxr, MAX_PATH, L"%ls\\host\\fxr\\%ls\\hostfxr.dll", root, fd.cFileName);
        while (FindNextFileW(find, &fd));
        FindClose(find);
    }
    if (!fxr[0] || !(lib = LoadLibraryW(fxr))) { fwprintf(stderr, L"no hostfxr under %ls\n", root); return 1; }
    init = (init_fn)GetProcAddress(lib, "hostfxr_initialize_for_dotnet_command_line");
    run = (run_fn)GetProcAddress(lib, "hostfxr_run_app");
    wcscpy(app, exe); wcscpy(wcsrchr(app, L'.'), L".dll");
    args[0] = app;
    for (i = 1; i < argc; i++) args[i] = argv[i];
    params.host_path = exe; params.dotnet_root = root;
    if ((rc = init(argc, args, &params, &handle)) < 0) { fwprintf(stderr, L"hostfxr init failed %#x\n", rc); return 1; }
    return run(handle);
}
