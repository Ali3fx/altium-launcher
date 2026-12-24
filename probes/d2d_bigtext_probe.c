/* Text under a large zoom, as in Altium's schematic editor zoomed far in: the transform
 * carries the zoom, the font stays small. Wine's Direct2D draws a glyph run from one
 * texture covering the whole run, so a long line under a large zoom asks for a texture
 * wider than Direct3D allows; on DXMT that request reached Metal and ended the process.
 *
 *   d2d_bigtext_probe.exe [scale=100] [chars=30] [aliased] [repeat=20] [out=C:\path.bmp] [nohuge]
 *
 * Draws one line of text into a 4096x1536 texture, prints the time per draw and the
 * share of inked pixels, optionally saves the picture at a quarter of the size, then
 * asks for a bitmap larger than the limit and prints the result (not with "nohuge").
 * "BIG TEXT OK" when text was drawn and the bitmap refused.
 * Build: probes/build.sh d2d_bigtext_probe */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <stdio.h>
#include <string.h>

#define W 4096
#define H 1536
static const GUID iid_dwrite_factory = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
static double now_ms(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return 1000.0 * c.QuadPart / f.QuadPart; }

int main(int argc, char **argv)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_10_0, got; ID3D11Device *device; ID3D11DeviceContext *context;
    D3D11_TEXTURE2D_DESC td = {0}; ID3D11Texture2D *target, *staging; IDXGISurface *surface; D3D11_MAPPED_SUBRESOURCE map;
    D2D1_RENDER_TARGET_PROPERTIES props = {0}; ID2D1Factory *factory; ID2D1RenderTarget *rt; ID2D1SolidColorBrush *brush;
    IDWriteFactory *dwrite; IDWriteTextFormat *format; ID2D1Bitmap *bitmap = NULL;
    D2D1_COLOR_F ink = {0, 0, 0, 1}, paper = {1, 1, 1, 1}; D2D1_BITMAP_PROPERTIES bp = {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96, 96};
    D2D1_SIZE_U huge = {40000, 16}; D2D1_MATRIX_3X2_F m; D2D1_RECT_F box;
    float scale = 100.0f; int i, chars = 30, aliased = 0, repeat = 20, nohuge = 0, x, y; const char *out = NULL; WCHAR text[256];
    double t0, t1; unsigned int dark = 0; HRESULT hr;

    for (i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "scale=", 6)) scale = (float)atof(argv[i] + 6); else if (!strncmp(argv[i], "chars=", 6)) chars = atoi(argv[i] + 6);
        else if (!strcmp(argv[i], "aliased")) aliased = 1; else if (!strncmp(argv[i], "repeat=", 7)) repeat = atoi(argv[i] + 7);
        else if (!strncmp(argv[i], "out=", 4)) out = argv[i] + 4; else if (!strcmp(argv[i], "nohuge")) nohuge = 1; }
    if (chars > 255) chars = 255;
    for (i = 0; i < chars; i++) text[i] = L"Rg8@"[i % 4];
    text[chars] = 0;

    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, &got, &context))) { printf("no device\n"); return 1; }
    td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(ID3D11Device_CreateTexture2D(device, &td, NULL, &target))) { printf("no target\n"); return 1; }
    td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(ID3D11Device_CreateTexture2D(device, &td, NULL, &staging))) { printf("no staging texture\n"); return 1; }
    ID3D11Texture2D_QueryInterface(target, &IID_IDXGISurface, (void **)&surface);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory);
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM; props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
    if (FAILED(ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &rt))) { printf("no render target\n"); return 1; }
    if (aliased) ID2D1RenderTarget_SetTextAntialiasMode(rt, D2D1_TEXT_ANTIALIAS_MODE_ALIASED);
    ID2D1RenderTarget_CreateSolidColorBrush(rt, &ink, NULL, &brush);
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &iid_dwrite_factory, (IUnknown **)&dwrite);
    IDWriteFactory_CreateTextFormat(dwrite, L"Arial", NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"en-us", &format);
    IDWriteTextFormat_SetWordWrapping(format, DWRITE_WORD_WRAPPING_NO_WRAP);

    /* the text starts a little inside the picture, whatever the zoom */
    m._11 = scale; m._12 = 0; m._21 = 0; m._22 = scale; m._31 = 40; m._32 = 40;
    box.left = 0; box.top = 0; box.right = 100000; box.bottom = 100;
    t0 = now_ms();
    for (i = 0; i < repeat; i++) {
        ID2D1RenderTarget_BeginDraw(rt);
        ID2D1RenderTarget_SetTransform(rt, &m);
        ID2D1RenderTarget_Clear(rt, &paper);
        ID2D1RenderTarget_DrawText(rt, text, chars, format, &box, (ID2D1Brush *)brush, D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
        hr = ID2D1RenderTarget_EndDraw(rt, NULL, NULL);
        if (FAILED(hr)) { printf("EndDraw failed %#lx\n", hr); return 1; }
    }
    ID3D11DeviceContext_CopyResource(context, (ID3D11Resource *)staging, (ID3D11Resource *)target);
    if (FAILED(ID3D11DeviceContext_Map(context, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &map))) { printf("no read-back\n"); return 1; }
    t1 = now_ms();
    for (y = 0; y < H; y++) { const BYTE *row = (const BYTE *)map.pData + (size_t)y * map.RowPitch; for (x = 0; x < W; x++) if (row[x * 4 + 1] < 128) dark++; }
    printf("zoom %g, %d characters, %s: %.2f ms per draw, %.1f %% of the picture inked\n", scale, chars, aliased ? "aliased" : "antialiased",
           (t1 - t0) / repeat, 100.0 * dark / ((double)W * H));
    fflush(stdout);
    if (out) {
        BITMAPFILEHEADER fh = {0}; BITMAPINFOHEADER ih = {0}; FILE *f = fopen(out, "wb"); int ow = W / 4, oh = H / 4;
        if (!f) { printf("cannot write %s\n", out); return 1; }
        fh.bfType = 0x4d42; fh.bfOffBits = sizeof(fh) + sizeof(ih); fh.bfSize = fh.bfOffBits + ow * oh * 4;
        ih.biSize = sizeof(ih); ih.biWidth = ow; ih.biHeight = -oh; ih.biPlanes = 1; ih.biBitCount = 32;
        fwrite(&fh, sizeof(fh), 1, f); fwrite(&ih, sizeof(ih), 1, f);
        for (y = 0; y < oh; y++) { const BYTE *row = (const BYTE *)map.pData + (size_t)(y * 4) * map.RowPitch; for (x = 0; x < ow; x++) fwrite(row + x * 16, 4, 1, f); }
        fclose(f);
    }
    ID3D11DeviceContext_Unmap(context, (ID3D11Resource *)staging, 0);

    if (nohuge) return 0;
    hr = ID2D1RenderTarget_CreateBitmap(rt, huge, NULL, 0, &bp, &bitmap);
    printf("a 40000x16 bitmap: %s, result %#lx\n", FAILED(hr) ? "refused" : "created", hr);
    if (dark && FAILED(hr)) printf("BIG TEXT OK\n");
    return 0;
}
