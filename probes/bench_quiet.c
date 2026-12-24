/* Times Altium from inside Windows, for the host comparison (see bench_drive.c). "Quiet" means
 * the Altium process used less than 0.35 CPU-seconds in each half second for three seconds,
 * the same rule env/bench_installed.sh applies from the Mac side.
 *   bench_quiet.exe wait [limit]            from now until Altium is quiet: wall and CPU seconds
 *   bench_quiet.exe load [limit]            the same, but first waits for the work to begin
 *   bench_quiet.exe start "<X2.exe>" [limit]  start Altium; time to the main window and to quiet
 *   bench_quiet.exe cpu <seconds>           average CPU use of the Altium process, % of one core */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static HWND found; static DWORD want_pid;
static BOOL CALLBACK top(HWND h, LPARAM lp)
{
    char cls[64]; DWORD pid = 0;
    GetClassNameA(h, cls, sizeof(cls)); GetWindowThreadProcessId(h, &pid);
    if (!strcmp(cls, "TDocumentForm") && IsWindowVisible(h) && (!want_pid || pid == want_pid)) { found = h; return FALSE; }
    return TRUE;
}
static double now(void)
{
    static LARGE_INTEGER f; LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}
static void cpu(HANDLE p, double *user, double *kernel)
{
    FILETIME c, e, k, u; ULARGE_INTEGER a;
    *user = *kernel = 0;
    if (!GetProcessTimes(p, &c, &e, &k, &u)) return;
    a.LowPart = u.dwLowDateTime; a.HighPart = u.dwHighDateTime; *user = a.QuadPart / 1e7;
    a.LowPart = k.dwLowDateTime; a.HighPart = k.dwHighDateTime; *kernel = a.QuadPart / 1e7;
}
static void until_quiet(HANDLE p, double t0, double limit, const char *label)
{
    double u0, k0, u, k, lu, lk, bu, bk, busy_end = now(); int quiet = 0;
    cpu(p, &u0, &k0); lu = bu = u0; lk = bk = k0;
    while (now() - t0 < limit)
    {
        Sleep(500); cpu(p, &u, &k);
        if ((u - lu) + (k - lk) < 0.35) quiet++;
        else { quiet = 0; busy_end = now(); bu = u; bk = k; }
        lu = u; lk = k;
        if (quiet >= 6) break;
    }
    printf("%s %5.1f s wall   %5.1f s program + %4.1f s kernel CPU%s\n", label, busy_end - t0, bu - u0, bk - k0,
           quiet >= 6 ? "" : "   (limit reached)");
}
int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : ""; HANDLE p; DWORD pid = 0; double t0;
    if (!strcmp(mode, "start") && argc > 2)
    {
        STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi; char cmd[600]; int i;
        snprintf(cmd, sizeof(cmd), "\"%s\"", argv[2]);
        t0 = now();
        if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { printf("could not start (%lu)\n", GetLastError()); return 1; }
        want_pid = pi.dwProcessId;
        for (i = 0; i < 3000 && !found; i++) { Sleep(100); EnumWindows(top, 0); }
        if (!found) { printf("no main window after 300 s\n"); return 1; }
        printf("main window after   %5.1f s\n", now() - t0);
        until_quiet(pi.hProcess, t0, argc > 3 ? atof(argv[3]) : 240, "start-up          ");
        return 0;
    }
    EnumWindows(top, 0);
    if (!found) { printf("Altium's main window was not found\n"); return 1; }
    GetWindowThreadProcessId(found, &pid);
    p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) { printf("cannot open process %lu (%lu)\n", pid, GetLastError()); return 1; }
    if (!strcmp(mode, "wait")) until_quiet(p, now(), argc > 2 ? atof(argv[2]) : 90, "until quiet       ");
    else if (!strcmp(mode, "load"))
    {   /* a request handed over by another process can take seconds to arrive: wait for work to begin */
        double u0, k0, u, k, began; int i;
        t0 = now(); cpu(p, &u0, &k0);
        for (i = 0; i < 160; i++) { Sleep(250); cpu(p, &u, &k); if ((u - u0) + (k - k0) >= 0.12) break; u0 = u; k0 = k; }
        began = now() - 0.25 - t0;
        if (i == 160) { printf("no activity within 40 s\n"); return 1; }
        printf("began after %.1f s; ", began);
        until_quiet(p, t0 + began, argc > 2 ? atof(argv[2]) : 120, "busy for");
    }
    else if (!strcmp(mode, "cpu"))
    {
        double u0, k0, u1, k1, secs = argc > 2 ? atof(argv[2]) : 30; t0 = now();
        cpu(p, &u0, &k0); Sleep((DWORD)(secs * 1000)); cpu(p, &u1, &k1);
        printf("altium %.1f %% of one core over %.0f s\n", 100 * ((u1 - u0) + (k1 - k0)) / (now() - t0), secs);
    }
    else { printf("usage: wait [limit] | start <exe> [limit] | cpu <seconds>\n"); return 1; }
    return 0;
}
