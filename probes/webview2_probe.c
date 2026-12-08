/* webview2_probe: does Microsoft's WebView2 (the Edge browser Altium uses for its
 * Home page) start and render under our Wine?
 *
 *   webview2_probe.exe <WebView2Loader.dll> <user data folder> [url] [seconds] [stay]
 *   (with a fifth argument it stays up for the full time, to see later process failures)
 *
 * Creates a window, a WebView2 environment and controller, loads a small page (or the
 * URL), runs a script in it and prints each step. Browser process failures are printed
 * as they happen. Exit status 0 if the page loaded and the script ran.
 * The interfaces are declared by hand (vtable order from WebView2.idl), so no SDK
 * header is needed. Build: x86_64-w64-mingw32-gcc -O2 -o webview2_probe.exe
 * webview2_probe.c -lole32 -luser32
 */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>

typedef struct { INT64 value; } EventRegistrationToken;
typedef HRESULT (STDMETHODCALLTYPE *QI_t)(void *, REFIID, void **);
typedef ULONG (STDMETHODCALLTYPE *AR_t)(void *);
typedef struct { QI_t QueryInterface; AR_t AddRef; AR_t Release; } UnkVtbl;
#define CALL(obj, slot, type, ...) (((type)((*(void ***)(obj))[slot]))((obj), ##__VA_ARGS__))

static int done = 0, ok_nav = 0, ok_script = 0, failures = 0;
static void *controller = NULL, *webview = NULL;
static HWND hwnd;
static const wchar_t *url = NULL;

static void say(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n"); fflush(stdout);
}

/* A generic handler object: IUnknown plus one Invoke with two pointer-sized arguments. */
typedef HRESULT (STDMETHODCALLTYPE *Invoke_t)(void *, void *, void *);
typedef struct { void **vtbl; LONG ref; } Handler;
static HRESULT STDMETHODCALLTYPE h_qi(void *t, REFIID r, void **o) { *o = t; ((Handler *)t)->ref++; return S_OK; }
static ULONG STDMETHODCALLTYPE h_addref(void *t) { return ++((Handler *)t)->ref; }
static ULONG STDMETHODCALLTYPE h_release(void *t) { return --((Handler *)t)->ref; }
static Handler *make_handler(Invoke_t invoke) {
    Handler *h = calloc(1, sizeof(*h));
    void **v = calloc(4, sizeof(void *));
    v[0] = h_qi; v[1] = h_addref; v[2] = h_release; v[3] = invoke;
    h->vtbl = v; h->ref = 1; return h;
}

static HRESULT STDMETHODCALLTYPE on_script(void *t, void *hr, void *json) {
    printf("script result: hr %08lx, ", (unsigned long)(UINT_PTR)hr);
    if (json) { const wchar_t *c = json; for (; *c; c++) putchar(*c < 128 ? (int)*c : '?'); }
    printf("\n"); fflush(stdout);
    if ((HRESULT)(UINT_PTR)hr == S_OK && json) ok_script = 1;
    done = 1; return S_OK;
}

static HRESULT STDMETHODCALLTYPE on_nav(void *t, void *sender, void *args) {
    BOOL success = FALSE; int status = -1;
    CALL(args, 3, HRESULT (STDMETHODCALLTYPE *)(void *, BOOL *), &success);
    CALL(args, 4, HRESULT (STDMETHODCALLTYPE *)(void *, int *), &status);
    say("navigation completed: success %d, web error status %d", success, status);
    ok_nav = success;
    /* ICoreWebView2::ExecuteScript = slot 29 */
    /* PROBE_SCRIPT: an expression to evaluate instead (its result is printed) */
    const wchar_t *script = _wgetenv(L"PROBE_SCRIPT");
    if (!script) script = L"document.title + ' / ' + navigator.userAgent.length + ' / ' + (document.body ? document.body.innerText.length : -1)";
    if (_wgetenv(L"PROBE_SCRIPT_DELAY")) { DWORD until = GetTickCount() + _wtoi(_wgetenv(L"PROBE_SCRIPT_DELAY")); MSG m;
        while (GetTickCount() < until) { while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(10); } }
    CALL(webview, 29, HRESULT (STDMETHODCALLTYPE *)(void *, LPCWSTR, void *), script, make_handler(on_script));
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE on_failed(void *t, void *sender, void *args) {
    int kind = -1;
    CALL(args, 3, HRESULT (STDMETHODCALLTYPE *)(void *, int *), &kind);
    say("process failed: kind %d (0 browser exited, 1 render exited, 2 render unresponsive, 3 frame render exited, 4 utility exited, 5 sandbox helper, 6 gpu exited, 7 ppapi plugin, 8 ppapi broker, 9 unknown)", kind);
    failures++;
    if (kind == 0) done = 2;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE on_controller(void *t, void *hr, void *ctl) {
    say("controller: hr %08lx", (unsigned long)(UINT_PTR)hr);
    if ((HRESULT)(UINT_PTR)hr != S_OK || !ctl) { done = 2; return S_OK; }
    controller = ctl; CALL(ctl, 1, AR_t);
    RECT rc; GetClientRect(hwnd, &rc);
    CALL(ctl, 6, HRESULT (STDMETHODCALLTYPE *)(void *, RECT), rc);       /* put_Bounds */
    CALL(ctl, 25, HRESULT (STDMETHODCALLTYPE *)(void *, void **), &webview); /* get_CoreWebView2 */
    if (!webview) { say("no CoreWebView2"); done = 2; return S_OK; }
    UINT32 pid = 0;
    CALL(webview, 37, HRESULT (STDMETHODCALLTYPE *)(void *, UINT32 *), &pid); /* get_BrowserProcessId */
    say("browser process id %u", pid);
    EventRegistrationToken tok;
    CALL(webview, 15, HRESULT (STDMETHODCALLTYPE *)(void *, void *, EventRegistrationToken *), make_handler(on_nav), &tok);
    CALL(webview, 25, HRESULT (STDMETHODCALLTYPE *)(void *, void *, EventRegistrationToken *), make_handler(on_failed), &tok);
    HRESULT h;
    if (url) h = CALL(webview, 5, HRESULT (STDMETHODCALLTYPE *)(void *, LPCWSTR), url);
    else h = CALL(webview, 6, HRESULT (STDMETHODCALLTYPE *)(void *, LPCWSTR),
                  L"<html><head><title>probe-ok</title></head><body style='background:#c00;color:#fff;font:40px sans-serif'>WebView2 works</body></html>");
    say("navigate: hr %08lx", (unsigned long)h);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE on_env(void *t, void *hr, void *env) {
    say("environment: hr %08lx", (unsigned long)(UINT_PTR)hr);
    if ((HRESULT)(UINT_PTR)hr != S_OK || !env) { done = 2; return S_OK; }
    wchar_t *ver = NULL;
    CALL(env, 5, HRESULT (STDMETHODCALLTYPE *)(void *, wchar_t **), &ver);  /* get_BrowserVersionString */
    say("browser version %ls", ver ? ver : L"?");
    HRESULT h = CALL(env, 3, HRESULT (STDMETHODCALLTYPE *)(void *, HWND, void *), hwnd, make_handler(on_controller));
    say("create controller: hr %08lx", (unsigned long)h);
    return S_OK;
}

/* What the window really shows: copy its client area as Wine has it and count the
 * pixels in the test page's red (#cc0000). */
static BOOL CALLBACK list_child(HWND child, LPARAM depth) {
    wchar_t cls[128]; DWORD pid = 0; RECT r;
    GetClassNameW(child, cls, 128); GetWindowThreadProcessId(child, &pid); GetWindowRect(child, &r);
    say("  child %p class %ls pid %lu %s %ldx%ld style %08lx exstyle %08lx", child, cls, pid,
        IsWindowVisible(child) ? "visible" : "hidden", r.right - r.left, r.bottom - r.top,
        GetWindowLongW(child, GWL_STYLE), GetWindowLongW(child, GWL_EXSTYLE));
    return TRUE;
}

static void check_pixels(void) {
    say("own pid %lu; child windows:", GetCurrentProcessId());
    EnumChildWindows(hwnd, list_child, 0);
    RECT rc; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom, red = 0, white = 0, black = 0;
    HDC wdc = GetDC(hwnd), mdc = CreateCompatibleDC(wdc);
    BITMAPINFO bi = {0}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    DWORD *bits; HBITMAP bmp = CreateDIBSection(wdc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    SelectObject(mdc, bmp);
    BitBlt(mdc, 0, 0, w, h, wdc, 0, 0, SRCCOPY);
    for (int i = 0; i < w * h; i++) {
        DWORD p = bits[i] & 0xffffff;
        if (p == 0xcc0000) red++; else if (p == 0xffffff) white++; else if (p == 0) black++;
    }
    say("window pixels %dx%d: red %d%%, white %d%%, black %d%%", w, h, red * 100 / (w * h), white * 100 / (w * h), black * 100 / (w * h));
    DeleteDC(mdc); DeleteObject(bmp); ReleaseDC(hwnd, wdc);
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_SIZE && controller) { RECT rc; GetClientRect(h, &rc); CALL(controller, 6, HRESULT (STDMETHODCALLTYPE *)(void *, RECT), rc); }
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}

int wmain(int argc, wchar_t **argv) {
    if (argc < 3) { printf("usage: webview2_probe <WebView2Loader.dll> <user data folder> [url] [seconds]\n"); return 2; }
    if (argc > 3 && argv[3][0]) url = argv[3];
    int seconds = argc > 4 ? _wtoi(argv[4]) : 60;
    int stay = argc > 5;
    const wchar_t *extra = _wgetenv(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS");
    say("extra browser arguments: %ls", extra ? extra : L"(none)");
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    HMODULE loader = LoadLibraryW(argv[1]);
    if (!loader) { say("cannot load %ls (%lu)", argv[1], GetLastError()); return 2; }
    typedef HRESULT (STDAPICALLTYPE *create_t)(PCWSTR, PCWSTR, void *, void *);
    create_t create = (create_t)GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions");
    if (!create) { say("no CreateCoreWebView2EnvironmentWithOptions"); return 2; }

    WNDCLASSW wc = {0}; wc.lpfnWndProc = wndproc; wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"WebView2Probe"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    hwnd = CreateWindowW(L"WebView2Probe", L"WebView2 probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                         100, 100, 900, 600, NULL, NULL, wc.hInstance, NULL);
    HRESULT h = create(NULL, argv[2], NULL, make_handler(on_env));
    say("create environment: hr %08lx", (unsigned long)h);
    if (FAILED(h)) return 1;

    DWORD end = GetTickCount() + seconds * 1000, linger = 0;
    MSG msg;
    while (GetTickCount() < end) {
        if (done && !linger && !stay) linger = GetTickCount() + 3000;   /* keep the page up briefly */
        if (linger && GetTickCount() > linger) { check_pixels(); break; }
        if (MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_ALLINPUT) == WAIT_OBJECT_0)
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (!done) say("timed out after %d s", seconds);
    else if (stay) check_pixels();
    say("process failures seen: %d", failures);
    if (controller) CALL(controller, 24, HRESULT (STDMETHODCALLTYPE *)(void *)); /* Close */
    say(ok_nav && ok_script ? "WEBVIEW2 OK" : "WEBVIEW2 FAILED");
    return ok_nav && ok_script ? 0 : 1;
}
