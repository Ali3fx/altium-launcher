/* Lists what GetAdaptersInfo() reports: per adapter its description, type,
 * whether it has IPv4, and the kind of hardware address (never the address).
 * Also prints how long Altium's "MAC<...>" identity list would be. */
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
    ULONG size = 0, n = 0, chars = 0; DWORD err;
    IP_ADAPTER_INFO *info, *a;
    GetAdaptersInfo(NULL, &size);
    info = malloc(size ? size : 1);
    err = GetAdaptersInfo(info, &size);
    if (err) { printf("GetAdaptersInfo error %lu\n", err); return 1; }
    for (a = info; a; a = a->Next, n++)
    {
        const char *kind = !a->AddressLength ? "none" :
            (a->AddressLength == 6 && !memcmp(a->Address, "\2\0\0\0\0\0", 6)) ? "placeholder" :
            (a->Address[0] & 2) ? "random/local" : "hardware";
        printf("%-10s type %-3u mac %-12s ipv4 %s\n", a->Description, a->Type, kind,
               strcmp(a->IpAddressList.IpAddress.String, "0.0.0.0") ? "yes" : "no");
        chars += a->AddressLength * 2 + 1;
    }
    printf("%lu adapters; identity list about %lu chars\n", n, chars ? chars - 1 + 10 : 10);
    return 0;
}
