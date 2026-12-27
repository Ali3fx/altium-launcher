/* fork_flush_probe.exe [seconds] [flush threads] [spawn threads] [idle threads] [collectors]
 *
 * Races the two calls that froze Altium Designer on 27 Dec: FlushProcessWriteBuffers (the
 * .NET garbage collector calls it; on the Mac Wine asks the kernel for the registers of
 * every thread) against CreateProcess (Wine forks). Some threads flush in a loop, some
 * start this program again with "child" (which exits at once) and wait for it, and some
 * only sleep, to give the flush more threads to walk. A "collector" does what the .NET
 * collector does: it suspends the threads that start processes, flushes, and lets them go
 * on, so a thread stopped in the middle of a process start must not hold up the flush.
 *
 * Prints one line a second and at the end
 *   FORK FLUSH OK: N processes started, M flushes in S s
 * or, when no process start has finished for 15 s,
 *   FORK FLUSH FROZEN after N processes, M flushes
 * and ends itself either way.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile LONG flushes, spawns, stop;
static char self[MAX_PATH];
static HANDLE spawners[64];
static int nspawners;

static DWORD WINAPI flusher(void *arg)
{
    while (!stop) { FlushProcessWriteBuffers(); InterlockedIncrement(&flushes); }
    return 0;
}

static DWORD WINAPI spawner(void *arg)
{
    char cmd[MAX_PATH + 16];
    while (!stop)
    {
        STARTUPINFOA si = { sizeof(si) };
        PROCESS_INFORMATION pi;
        snprintf(cmd, sizeof(cmd), "\"%s\" child", self);
        if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { Sleep(50); continue; }
        WaitForSingleObject(pi.hProcess, 20000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        InterlockedIncrement(&spawns);
    }
    return 0;
}

static DWORD WINAPI collector(void *arg)
{
    int i;
    while (!stop)
    {
        for (i = 0; i < nspawners; i++) SuspendThread(spawners[i]);
        FlushProcessWriteBuffers(); InterlockedIncrement(&flushes);
        for (i = 0; i < nspawners; i++) ResumeThread(spawners[i]);
        Sleep(1);
    }
    return 0;
}

static DWORD WINAPI idler(void *arg)
{
    while (!stop) Sleep(100);
    return 0;
}

int main(int argc, char **argv)
{
    int seconds = argc > 1 ? atoi(argv[1]) : 60, nflush = argc > 2 ? atoi(argv[2]) : 2;
    int nspawn = argc > 3 ? atoi(argv[3]) : 2, nidle = argc > 4 ? atoi(argv[4]) : 40;
    int ncollect = argc > 5 ? atoi(argv[5]) : 1;
    LONG last = -1;
    int i, t, quiet = 0;

    if (argc > 1 && !strcmp(argv[1], "child")) return 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    GetModuleFileNameA(NULL, self, sizeof(self));
    for (i = 0; i < nidle; i++) CloseHandle(CreateThread(NULL, 0, idler, NULL, 0, NULL));
    for (i = 0; i < nflush; i++) CloseHandle(CreateThread(NULL, 0, flusher, NULL, 0, NULL));
    if (nspawn > 64) nspawn = 64;
    for (i = 0; i < nspawn; i++) spawners[i] = CreateThread(NULL, 0, spawner, NULL, 0, NULL);
    nspawners = nspawn;
    for (i = 0; i < ncollect; i++) CloseHandle(CreateThread(NULL, 0, collector, NULL, 0, NULL));

    for (t = 1; t <= seconds; t++)
    {
        Sleep(1000);
        printf("t=%d processes=%ld flushes=%ld\n", t, spawns, flushes);
        if (spawns == last) quiet++; else quiet = 0;
        last = spawns;
        if (quiet >= 15)
        {
            printf("FORK FLUSH FROZEN after %ld processes, %ld flushes\n", spawns, flushes);
            TerminateProcess(GetCurrentProcess(), 1);
        }
    }
    /* Let the process starts under way finish, so that no half-started child is left. */
    stop = 1;
    if (nspawners && WaitForMultipleObjects(nspawners, spawners, TRUE, 15000) == WAIT_TIMEOUT)
    {
        printf("FORK FLUSH FROZEN at the end, after %ld processes, %ld flushes\n", spawns, flushes);
        TerminateProcess(GetCurrentProcess(), 1);
    }
    printf("FORK FLUSH OK: %ld processes started, %ld flushes in %d s\n", spawns, flushes, seconds);
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}
