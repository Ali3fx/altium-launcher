// Turns a Wine debug channel on or off in a program that is already running (Wine only).
// Wine keeps the channels named in WINEDEBUG in a table one or two pages after the
// process's PEB. A channel whose entry has bit 7 set is looked up there every time; without
// it a module copies the flags the first time it uses the channel, and a later change is
// not seen. So: name the channel in WINEDEBUG (for example warn+d3d9, so that it has an
// entry), run "dbgch <exe> <channel> 86" before the program first uses it, and then
// "dbgch <exe> <channel> 8f" to trace and "86" to stop, as often as wanted.
//   dbgch.exe <exe name>                   lists the table
//   dbgch.exe <exe name> <channel> <hex>   sets the channel's flags
//   dbgch.exe <exe name> dump              shows the first bytes of the pages after the PEB
// Flags: 01 fixme, 02 err, 04 warn, 08 trace, 80 looked up every time.
#include <windows.h>
#include <winternl.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>

struct channel { unsigned char flags; char name[15]; };

typedef struct { void *reserved1; void *peb; void *reserved2[2]; ULONG_PTR pid; void *reserved3; } BASIC_INFO;
typedef LONG (WINAPI *query_fn)(HANDLE, int, void *, ULONG, ULONG *);

int main(int argc, char **argv)
{
    HANDLE snap, process = NULL;
    PROCESSENTRY32 entry = { sizeof(entry) };
    BASIC_INFO info;
    query_fn query;
    char *table;
    int i, found = 0;

    if (argc < 2) { printf("dbgch <exe name> [<channel> <hex flags>]\n"); return 2; }
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (Process32First(snap, &entry))
        do
        {
            if (!lstrcmpiA(entry.szExeFile, argv[1]))
            {
                process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION,
                                      FALSE, entry.th32ProcessID);
                break;
            }
        } while (Process32Next(snap, &entry));
    CloseHandle(snap);
    if (!process) { printf("no process %s\n", argv[1]); return 1; }

    query = (query_fn)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationProcess");
    if (!query || query(process, 0, &info, sizeof(info), NULL)) { printf("no process information\n"); return 1; }
    table = (char *)info.peb + 0x1000 * (sizeof(void *) / 4);
    if (argc == 3 && !strcmp(argv[2], "dump"))
    {
        static const int offsets[] = { 0, 0x2000, 0x4000, 0x8000 };
        printf("peb %p\n", info.peb);
        {
            unsigned char *own = (unsigned char *)NtCurrentTeb()->ProcessEnvironmentBlock; int j, k;
            printf("own peb %p\n", own);
            for (k = 1; k <= 4; k++) { printf("own +%x:", k * 0x1000); for (j = 0; j < 32; j++) printf(" %02x", own[k * 0x1000 + j]); printf("\n"); }
        }
        for (i = 0; i < 4; i++)
        {
            unsigned char b[32]; SIZE_T got = 0; int j;
            ReadProcessMemory(process, (char *)info.peb + offsets[i], b, sizeof(b), &got);
            printf("+%04x (%u):", offsets[i], (unsigned)got);
            for (j = 0; j < (int)got; j++) printf(" %02x", b[j]);
            printf("\n");
        }
        return 0;
    }

    for (i = 0; i < 512; i++)
    {
        struct channel c;
        SIZE_T got;

        if (!ReadProcessMemory(process, table + i * sizeof(c), &c, sizeof(c), &got) || got != sizeof(c)) break;
        if (!c.name[0]) { if (argc < 4) printf("default %02x\n", c.flags); break; }
        if (argc < 4) printf("%-15.15s %02x\n", c.name, c.flags);
        else if (!strncmp(c.name, argv[2], sizeof(c.name)))
        {
            unsigned char flags = (unsigned char)strtoul(argv[3], NULL, 16);

            if (!WriteProcessMemory(process, table + i * sizeof(c), &flags, 1, &got)) { printf("write failed %lu\n", GetLastError()); return 1; }
            printf("%s: %02x -> %02x\n", argv[2], c.flags, flags);
            found = 1;
        }
    }
    if (argc >= 4 && !found) { printf("no channel %s in the table: name it in WINEDEBUG\n", argv[2]); return 1; }
    return 0;
}
