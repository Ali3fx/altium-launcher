/* unload_flush_probe.exe [seconds] [load threads] [flush threads] [idle threads]
 * Loads and frees DLLs that have a Unix side (Wine: dlopen and dlclose) while other threads
 * call FlushProcessWriteBuffers, as the .NET collector does. One line a second. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
static volatile LONG loads, failed, flushes, stop;
static const char *const dlls[] = { "avicap32.dll", "opencl.dll", "winscard.dll", "wpcap.dll", "qcap.dll", "ctapi32.dll" };
static DWORD WINAPI loader(void *arg)
{
    const char *name = dlls[(INT_PTR)arg % ARRAYSIZE(dlls)];
    while (!stop)
    {
        HMODULE m = LoadLibraryA(name);
        if (m) { FreeLibrary(m); InterlockedIncrement(&loads); } else { InterlockedIncrement(&failed); }
        Sleep(rand() % 10);
    }
    return 0;
}
static DWORD WINAPI flusher(void *arg) { while (!stop) { FlushProcessWriteBuffers(); InterlockedIncrement(&flushes); Sleep(0); } return 0; }
static DWORD WINAPI idler(void *arg) { while (!stop) Sleep(50); return 0; }
int main(int argc, char **argv)
{
    int secs = argc > 1 ? atoi(argv[1]) : 20, nl = argc > 2 ? atoi(argv[2]) : 4, nf = argc > 3 ? atoi(argv[3]) : 1, ni = argc > 4 ? atoi(argv[4]) : 20, i, t;
    setvbuf(stdout, NULL, _IONBF, 0);
    for (i = 0; i < ni; i++) CreateThread(0, 0, idler, 0, 0, 0);
    for (i = 0; i < nl; i++) CreateThread(0, 0, loader, (void *)(INT_PTR)i, 0, 0);
    for (i = 0; i < nf; i++) CreateThread(0, 0, flusher, 0, 0, 0);
    for (t = 1; t <= secs; t++) { Sleep(1000); printf("t=%d loads=%ld failed=%ld flushes=%ld\n", t, loads, failed, flushes); }
    printf("UNLOAD FLUSH OK: %ld loads, %ld flushes\n", loads, flushes);
    TerminateProcess(GetCurrentProcess(), 0);
}
