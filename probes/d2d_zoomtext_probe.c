/* Text while zooming, shaped like a dense schematic in Altium: the font size stays, the
 * transform changes a little with every frame, so no label has been drawn at its size before.
 *   d2d_zoomtext_probe.exe [frames=N] [runs=N] [step=F] [font=NAME] [em=F] [back=N] [trace]
 * em=F makes the font F times larger and the transform smaller to match, as Altium does (its
 * labels are about 580 units high at a transform of 0.03). back=N turns the zoom round every
 * N frames. trace prints the cost of every eighth part of the run, to see it grow.
 * Prints the milliseconds per frame for the whole drawing, for DirectWrite's part alone (the
 * pictures of the letters), and a checksum of those pictures and of their bounds, which has to
 * be the same before and after a change that is only meant to be faster.
 * Build: probes/build.sh d2d_zoomtext_probe */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const GUID iid_dwrite_factory = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
#define W 2400
#define H 1600
#define MAXRUNS 4000
static double now_ms(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return 1000.0 * c.QuadPart / f.QuadPart; }
static UINT16 glyphs[MAXRUNS][12]; static float adv[MAXRUNS][12]; static DWRITE_GLYPH_RUN runs[MAXRUNS];
static unsigned int hash = 2166136261u;
static void add(const void *p, size_t n) { const BYTE *b = p; while (n--) hash = (hash ^ *b++) * 16777619u; }
int main(int argc, char **argv)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_10_0, got; ID3D11Device *device; ID3D11DeviceContext *ctx;
    D3D11_TEXTURE2D_DESC td = {W, H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE};
    D2D1_RENDER_TARGET_PROPERTIES props = {D2D1_RENDER_TARGET_TYPE_DEFAULT, {DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
    ID3D11Texture2D *tex; IDXGISurface *surface; ID2D1Factory *factory; ID2D1RenderTarget *rt; ID2D1SolidColorBrush *brush;
    IDWriteFactory *dwrite; IDWriteFontCollection *fonts; IDWriteFontFamily *family; IDWriteFont *font; IDWriteFontFace *face;
    DWRITE_FONT_METRICS fm; D2D1_COLOR_F white = {1, 1, 1, 1}, ink = {0, 0, 0.5f, 1};
    int frames = 30, n = 860, i, j, f, pass; float step = 1.004f, scale, em = 1.0f; int back = 0, trace = 0; double part = 0; WCHAR name[64] = L"Arial"; UINT32 index; BOOL exists;
    double t, draw = 0, worst = 0, text = 0;
    for (i = 1; i < argc; i++)
        if (!strncmp(argv[i], "frames=", 7)) frames = atoi(argv[i] + 7);
        else if (!strncmp(argv[i], "runs=", 5)) n = min(atoi(argv[i] + 5), MAXRUNS);
        else if (!strncmp(argv[i], "step=", 5)) step = (float)atof(argv[i] + 5);
        else if (!strncmp(argv[i], "em=", 3)) em = (float)atof(argv[i] + 3);
        else if (!strncmp(argv[i], "back=", 5)) back = atoi(argv[i] + 5);
        else if (!strcmp(argv[i], "trace")) trace = 1;
        else if (!strncmp(argv[i], "font=", 5)) MultiByteToWideChar(CP_ACP, 0, argv[i] + 5, -1, name, 64);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, &got, &ctx))) { printf("no device\n"); return 1; }
    ID3D11Device_CreateTexture2D(device, &td, NULL, &tex); ID3D11Texture2D_QueryInterface(tex, &IID_IDXGISurface, (void **)&surface);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory);
    if (FAILED(ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &rt))) { printf("no target\n"); return 1; }
    ID2D1RenderTarget_CreateSolidColorBrush(rt, &ink, NULL, &brush);
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &iid_dwrite_factory, (IUnknown **)&dwrite);
    IDWriteFactory_GetSystemFontCollection(dwrite, &fonts, FALSE);
    IDWriteFontCollection_FindFamilyName(fonts, name, &index, &exists); if (!exists) { printf("no such font\n"); return 1; }
    IDWriteFontCollection_GetFontFamily(fonts, index, &family);
    IDWriteFontFamily_GetFirstMatchingFont(family, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font);
    IDWriteFont_CreateFontFace(font, &face); IDWriteFontFace_GetMetrics(face, &fm);
    srand(7);
    for (i = 0; i < n; i++)
    {
        static const char chars[] = "ABCDEFGHIKLMNOPRSTUVWXYZ0123456789_abcdefgnprstu"; UINT32 cp[12]; DWRITE_GLYPH_METRICS gm[12]; int len = 3 + rand() % 9;
        float size = (i % 5 == 0) ? 13.0f : (i % 7 == 0) ? 17.0f : 10.0f; size *= em;
        for (j = 0; j < len; j++) cp[j] = chars[rand() % (sizeof(chars) - 1)];
        IDWriteFontFace_GetGlyphIndices(face, cp, len, glyphs[i]); IDWriteFontFace_GetDesignGlyphMetrics(face, glyphs[i], len, gm, FALSE);
        for (j = 0; j < len; j++) adv[i][j] = gm[j].advanceWidth * size / fm.designUnitsPerEm;
        runs[i].fontFace = face; runs[i].fontEmSize = size; runs[i].glyphCount = len; runs[i].glyphIndices = glyphs[i]; runs[i].glyphAdvances = adv[i];
    }
    /* two different ranges of sizes, so that the second pass finds nothing of the first */
    for (pass = 0; pass < 2; pass++) for (f = 0, scale = pass ? 1.3f : 0.9f; f < frames; f++, scale = (back && (f / back) % 2) ? scale / step : scale * step)
    {
        D2D1_MATRIX_3X2_F m = {{{scale / em, 0, 0, scale / em, 0.3f, 0.6f}}};
        t = now_ms();
        if (!pass)
        {
            ID2D1RenderTarget_BeginDraw(rt); ID2D1RenderTarget_Clear(rt, &white); ID2D1RenderTarget_SetTransform(rt, &m);
            for (i = 0; i < n; i++) { D2D1_POINT_2F at = {(i * 37) % 2000 * em, (20 + (i * 53) % 1300) * em}; ID2D1RenderTarget_DrawGlyphRun(rt, at, &runs[i], (ID2D1Brush *)brush, DWRITE_MEASURING_MODE_NATURAL); }
            ID2D1RenderTarget_EndDraw(rt, NULL, NULL); t = now_ms() - t;
            if (f) { draw += t; if (t > worst) worst = t; }
        }
        else
        {
            static BYTE buf[1 << 22];
            for (i = 0; i < n; i++)
            {
                IDWriteGlyphRunAnalysis *a; RECT r; size_t size;
                if (FAILED(IDWriteFactory_CreateGlyphRunAnalysis(dwrite, &runs[i], 1.0f, (DWRITE_MATRIX *)&m, DWRITE_RENDERING_MODE_CLEARTYPE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL, (i * 37) % 2000 * em, (20 + (i * 53) % 1300) * em, &a))) { hash = 1; continue; }
                IDWriteGlyphRunAnalysis_GetAlphaTextureBounds(a, DWRITE_TEXTURE_CLEARTYPE_3x1, &r); size = (size_t)(r.right - r.left) * (r.bottom - r.top) * 3;
                if (size && size <= sizeof(buf)) IDWriteGlyphRunAnalysis_CreateAlphaTexture(a, DWRITE_TEXTURE_CLEARTYPE_3x1, &r, buf, size);
                { double h = now_ms(); add(&r, sizeof(r)); if (size <= sizeof(buf)) add(buf, size); t += now_ms() - h; } /* the checksum is not counted */
                IDWriteGlyphRunAnalysis_Release(a);
            }
            t = now_ms() - t; if (f) text += t;
        }
        part += t;
        if (trace && frames >= 8 && f % (frames / 8) == frames / 8 - 1) { printf("  %s frame %d: %.1f ms/frame\n", pass ? "DirectWrite" : "drawing", f + 1, part / (frames / 8)); part = 0; }
    }
    printf("ZOOM TEXT: %d runs, whole drawing %.1f ms/frame (worst %.1f), DirectWrite alone %.1f ms/frame, pictures %08x\n", n, draw / (frames - 1), worst, text / (frames - 1), hash);
    return 0;
}
