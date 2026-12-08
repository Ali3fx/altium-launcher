/* 32-bit HTTPS check through WinINet, the same API Altium's installer uses. */
#include <windows.h>
#include <wininet.h>
#include <stdio.h>
int main(int argc, char **argv)
{
    const char *url = argc > 1 ? argv[1] : "https://www.altium.com/";
    HINTERNET net = InternetOpenA("probe", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    HINTERNET req = InternetOpenUrlA(net, url, NULL, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_SECURE, 0);
    char buf[64]; DWORD len = sizeof(buf), code = 0, n = 0, total = 0;
    if (!req) { printf("%s: FAILED, error %lu\n", url, GetLastError()); return 1; }
    len = sizeof(code);
    HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &len, NULL);
    while (InternetReadFile(req, buf, sizeof(buf), &n) && n) total += n;
    printf("%s: HTTP %lu, %lu bytes, pointer size %d\n", url, code, total, (int)sizeof(void *));
    return 0;
}
