/* Direct2D benchmark shaped like Altium's schematic repaint (from a +d2d trace):
 * many small filled/stroked geometries, rectangles, lines, short text layouts and
 * small bitmaps, each issued as its own call. Prints milliseconds per frame for each
 * kind of call on its own, then for a mixed frame.
 *   d2d_bench.exe [aliased] [frames=N]
 * Build: x86_64-w64-mingw32-gcc -O2 d2d_bench.c -o d2d_bench.exe -ld3d11 -ld2d1 -ldwrite -ldxgi -ldxguid -luuid -lgdi32 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <stdio.h>
#include <string.h>

static ID2D1Factory *factory; static ID2D1RenderTarget *rt; static IDXGISwapChain *swapchain;
static ID2D1SolidColorBrush *brush; static IDWriteFactory *dwrite; static IDWriteTextFormat *format;
static ID3D11DeviceContext *context;
/* not in mingw's import libraries */
static const GUID iid_dwrite_factory = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
#define W 1600
#define H 1000

static double now_ms(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return 1000.0 * c.QuadPart / f.QuadPart; }
static float px(int i, int n) { return 10.0f + (float)((i * 37) % (W - 60)); }
static float py(int i, int n) { return 10.0f + (float)((i * 53) % (H - 60)); }

static void rects(int n) { int i; for (i = 0; i < n; i++) { D2D1_RECT_F r = {px(i,n), py(i,n), px(i,n) + 30, py(i,n) + 18}; ID2D1RenderTarget_FillRectangle(rt, &r, (ID2D1Brush *)brush); } }
static void lines(int n) { int i; for (i = 0; i < n; i++) { D2D1_POINT_2F a = {px(i,n), py(i,n)}, b = {px(i,n) + 40, py(i,n)}; ID2D1RenderTarget_DrawLine(rt, a, b, (ID2D1Brush *)brush, 1.0f, NULL); } }
static void rect_geoms(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        D2D1_RECT_F r = {px(i,n), py(i,n), px(i,n) + 30, py(i,n) + 18}; ID2D1RectangleGeometry *g;
        ID2D1Factory_CreateRectangleGeometry(factory, &r, &g);
        if (i & 1) ID2D1RenderTarget_FillGeometry(rt, (ID2D1Geometry *)g, (ID2D1Brush *)brush, NULL);
        else ID2D1RenderTarget_DrawGeometry(rt, (ID2D1Geometry *)g, (ID2D1Brush *)brush, 1.0f, NULL);
        ID2D1RectangleGeometry_Release(g);
    }
}
static void path_geoms(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        float x = px(i,n), y = py(i,n); ID2D1PathGeometry *g; ID2D1GeometrySink *sink;
        D2D1_POINT_2F p0 = {x, y}, pts[3] = {{x + 24, y}, {x + 30, y + 9}, {x, y + 18}};
        ID2D1Factory_CreatePathGeometry(factory, &g);
        ID2D1PathGeometry_Open(g, &sink);
        ID2D1GeometrySink_BeginFigure(sink, p0, D2D1_FIGURE_BEGIN_FILLED);
        ID2D1GeometrySink_AddLines(sink, pts, 3);
        ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
        ID2D1GeometrySink_Close(sink); ID2D1GeometrySink_Release(sink);
        if (i & 1) ID2D1RenderTarget_FillGeometry(rt, (ID2D1Geometry *)g, (ID2D1Brush *)brush, NULL);
        else ID2D1RenderTarget_DrawGeometry(rt, (ID2D1Geometry *)g, (ID2D1Brush *)brush, 1.0f, NULL);
        ID2D1PathGeometry_Release(g);
    }
}
static void texts(int n)
{
    int i; WCHAR text[16];
    for (i = 0; i < n; i++) {
        IDWriteTextLayout *layout; D2D1_POINT_2F at = {px(i,n), py(i,n)};
        swprintf(text, 16, L"NET_%d", i % 97);
        IDWriteFactory_CreateTextLayout(dwrite, text, wcslen(text), format, 200.0f, 30.0f, &layout);
        ID2D1RenderTarget_DrawTextLayout(rt, at, layout, (ID2D1Brush *)brush, D2D1_DRAW_TEXT_OPTIONS_NONE);
        IDWriteTextLayout_Release(layout);
    }
}
static void text_create_only(int n)
{
    int i; WCHAR text[16];
    for (i = 0; i < n; i++) {
        IDWriteTextLayout *layout;
        swprintf(text, 16, L"NET_%d", i % 97);
        IDWriteFactory_CreateTextLayout(dwrite, text, wcslen(text), format, 200.0f, 30.0f, &layout);
        IDWriteTextLayout_Release(layout);
    }
}
static IDWriteTextLayout *kept[97];
static void text_draw_only(int n)
{
    int i; WCHAR text[16];
    for (i = 0; i < n; i++) {
        D2D1_POINT_2F at = {px(i,n), py(i,n)};
        if (!kept[i % 97]) { swprintf(text, 16, L"NET_%d", i % 97); IDWriteFactory_CreateTextLayout(dwrite, text, wcslen(text), format, 200.0f, 30.0f, &kept[i % 97]); }
        ID2D1RenderTarget_DrawTextLayout(rt, at, kept[i % 97], (ID2D1Brush *)brush, D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
}
static void bitmaps(int n)
{
    static UINT32 pixels[16 * 16]; int i;
    D2D1_BITMAP_PROPERTIES bp = {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96.0f, 96.0f};
    D2D1_SIZE_U size = {16, 16};
    if (!pixels[0]) memset(pixels, 0x80, sizeof(pixels));
    for (i = 0; i < n; i++) {
        ID2D1Bitmap *bitmap; ID2D1BitmapBrush *bb; D2D1_RECT_F r = {px(i,n), py(i,n), px(i,n) + 16, py(i,n) + 16};
        if (FAILED(ID2D1RenderTarget_CreateBitmap(rt, size, pixels, 64, &bp, &bitmap))) continue;
        rt->lpVtbl->CreateBitmapBrush(rt, bitmap, NULL, NULL, &bb);  /* the C macro in mingw's header has the wrong arity */
        ID2D1RenderTarget_FillRectangle(rt, &r, (ID2D1Brush *)bb);
        ID2D1BitmapBrush_Release(bb); ID2D1Bitmap_Release(bitmap);
    }
}
static void mixed(int n) { rects(n * 6); rect_geoms(n * 8); path_geoms(n * 5); lines(n * 2); texts(n * 2); bitmaps(n * 2); }

static void bench(const char *name, void (*fn)(int), int n, int frames, int calls)
{
    D2D1_COLOR_F white = {1, 1, 1, 1}; double t0, total = 0, worst = 0; int f; HRESULT hr = S_OK;
    for (f = -2; f < frames; f++) {           /* two warm-up frames */
        double t;
        t0 = now_ms();
        ID2D1RenderTarget_BeginDraw(rt); ID2D1RenderTarget_Clear(rt, &white);
        fn(n);
        hr = ID2D1RenderTarget_EndDraw(rt, NULL, NULL);
        ID3D11DeviceContext_Flush(context);
        t = now_ms() - t0;                    /* drawing only; Present waits for the display */
        IDXGISwapChain_Present(swapchain, 0, 0);
        if (f >= 0) { total += t; if (t > worst) worst = t; }
    }
    printf("%-26s %5d calls  %8.2f ms/frame  (worst %7.2f)  %7.1f us/call%s\n", name, calls, total / frames, worst,
           1000.0 * total / frames / calls, FAILED(hr) ? "  ENDDRAW FAILED" : "");
    fflush(stdout);
}

int main(int argc, char **argv)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_10_0, got; ID3D11Device *device; IDXGIDevice *dd; IDXGIAdapter *ad; IDXGIFactory *dxgi;
    DXGI_SWAP_CHAIN_DESC sd = {0}; ID3D11Texture2D *back; IDXGISurface *surface; D2D1_RENDER_TARGET_PROPERTIES props = {0};
    D2D1_COLOR_F ink = {0.1f, 0.1f, 0.6f, 1}; WNDCLASSA wc = {0}; HWND window; int i, frames = 20, aliased = 0, keepface = 0, textonly = 0; float textsize = 12.0f, scale = 1.0f; WCHAR font[64] = L"Arial";

    for (i = 1; i < argc; i++) { if (!strcmp(argv[i], "aliased")) aliased = 1; else if (!strcmp(argv[i], "keepface")) keepface = 1;
        else if (!strncmp(argv[i], "textsize=", 9)) { textsize = (float)atof(argv[i] + 9); textonly = 1; }
        else if (!strncmp(argv[i], "font=", 5)) { MultiByteToWideChar(CP_ACP, 0, argv[i] + 5, -1, font, 64); textonly = 1; }
        else if (!strncmp(argv[i], "scale=", 6)) { scale = (float)atof(argv[i] + 6); textonly = 1; } else if (!strncmp(argv[i], "frames=", 7)) frames = atoi(argv[i] + 7); }
    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "bench"; wc.hInstance = GetModuleHandleA(NULL); RegisterClassA(&wc);
    window = CreateWindowA("bench", "Direct2D benchmark", WS_POPUP | WS_VISIBLE, 60, 60, W, H, NULL, NULL, wc.hInstance, NULL);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) { printf("no device\n"); return 1; }
    ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dd); IDXGIDevice_GetAdapter(dd, &ad); IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&dxgi);
    sd.BufferDesc.Width = W; sd.BufferDesc.Height = H; sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = window; sd.Windowed = TRUE;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
    if (FAILED(IDXGIFactory_CreateSwapChain(dxgi, (IUnknown *)device, &sd, &swapchain))) { printf("no swap chain\n"); return 1; }
    IDXGISwapChain_GetBuffer(swapchain, 0, &IID_ID3D11Texture2D, (void **)&back); ID3D11Texture2D_QueryInterface(back, &IID_IDXGISurface, (void **)&surface);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory);
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE; props.usage = D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE;
    if (FAILED(ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &rt))) { printf("no render target\n"); return 1; }
    if (aliased) ID2D1RenderTarget_SetAntialiasMode(rt, D2D1_ANTIALIAS_MODE_ALIASED);
    ID2D1RenderTarget_CreateSolidColorBrush(rt, &ink, NULL, &brush);
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &iid_dwrite_factory, (IUnknown **)&dwrite);
    IDWriteFactory_CreateTextFormat(dwrite, font, NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, textsize, L"en-us", &format);

    if (keepface)   /* keep one laid-out text object alive, so its font face is never released */
    {
        D2D1_POINT_2F at = {0, 0};
        ID2D1RenderTarget_BeginDraw(rt); text_draw_only(1); (void)at; ID2D1RenderTarget_EndDraw(rt, NULL, NULL);
    }
    printf("Direct2D benchmark, %dx%d, %s, %d frames each%s\n", W, H, aliased ? "aliased" : "antialiased", frames,
           keepface ? ", one text layout kept alive" : "");
    if (textonly)   /* text at a chosen size and zoom, as when a schematic is zoomed in */
    {
        D2D1_MATRIX_3X2_F m = {{{scale, 0, 0, scale, 0, 0}}};
        char name[64];
        ID2D1RenderTarget_SetTransform(rt, &m);
        sprintf(name, "%ls %gpx zoom %g", font, textsize, scale);
        bench(name, texts, 200, frames, 200);
        return 0;
    }
    bench("FillRectangle", rects, 600, frames, 600);
    bench("DrawLine", lines, 200, frames, 200);
    bench("rectangle geometry", rect_geoms, 800, frames, 800);
    bench("path geometry", path_geoms, 500, frames, 500);
    bench("text: create + draw", texts, 200, frames, 200);
    bench("text: create layout only", text_create_only, 200, frames, 200);
    bench("text: draw kept layout", text_draw_only, 200, frames, 200);
    bench("bitmap + brush", bitmaps, 200, frames, 200);
    bench("mixed (one repaint)", mixed, 100, frames, 2500);
    return 0;
}
