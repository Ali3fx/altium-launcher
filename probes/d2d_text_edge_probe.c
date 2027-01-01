/* Text at and beyond the edges of a Direct2D target: labels at random places in and far around
 * it, at random sizes, turned, mirrored and slanted, left to right and right to left, with glyph
 * offsets, in several fonts and styles, with and without a clip. Every picture goes into a
 * checksum, so a Direct2D that leaves out what is out of sight can be compared with one that
 * draws everything.
 *   d2d_text_edge_probe.exe [pictures=N]
 * Prints TEXT EDGE: N pictures, L labels, P with something on them, pixels XXXXXXXX
 * Build: probes/build.sh d2d_text_edge_probe */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const GUID iid_dwrite_factory = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
#define W 400
#define H 300
static unsigned int seed = 12345;
static float rnd(float a, float b) { seed = seed * 1103515245u + 12345u; return a + (b - a) * ((seed >> 8) & 0xffff) / 65535.0f; }
int main(int argc, char **argv)
{
    static const WCHAR *names[] = {L"Arial", L"Times New Roman", L"Courier New", L"Tahoma", L"Zapfino", L"Arial Narrow"};
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_10_0, got; ID3D11Device *device; ID3D11DeviceContext *ctx;
    D3D11_TEXTURE2D_DESC td = {W, H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE};
    D2D1_RENDER_TARGET_PROPERTIES props = {D2D1_RENDER_TARGET_TYPE_DEFAULT, {DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
    ID3D11Texture2D *tex, *staging; IDXGISurface *surface; ID2D1Factory *factory; ID2D1RenderTarget *rt; ID2D1SolidColorBrush *brush;
    IDWriteFactory *dwrite; IDWriteFontCollection *fonts; IDWriteFontFace *faces[24]; DWRITE_FONT_METRICS fm[24]; D3D11_MAPPED_SUBRESOURCE map;
    D2D1_COLOR_F white = {1, 1, 1, 1}, ink = {0, 0, 0.4f, 1}; unsigned int hash = 2166136261u; int pictures = 400, nfaces = 0, labels = 0, filled = 0, i, j, p; UINT32 index; BOOL exists; HRESULT hr = S_OK;
    for (i = 1; i < argc; i++) if (!strncmp(argv[i], "pictures=", 9)) pictures = atoi(argv[i] + 9);
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, &got, &ctx))) { printf("no device\n"); return 1; }
    ID3D11Device_CreateTexture2D(device, &td, NULL, &tex); td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; ID3D11Device_CreateTexture2D(device, &td, NULL, &staging);
    ID3D11Texture2D_QueryInterface(tex, &IID_IDXGISurface, (void **)&surface);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory);
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &iid_dwrite_factory, (IUnknown **)&dwrite); IDWriteFactory_GetSystemFontCollection(dwrite, &fonts, FALSE);
    for (i = 0; i < ARRAYSIZE(names); i++) for (j = 0; j < 4; j++)
    {
        IDWriteFontFamily *family; IDWriteFont *font;
        IDWriteFontCollection_FindFamilyName(fonts, names[i], &index, &exists); if (!exists) break;
        IDWriteFontCollection_GetFontFamily(fonts, index, &family);
        IDWriteFontFamily_GetFirstMatchingFont(family, j & 1 ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, j & 2 ? DWRITE_FONT_STYLE_OBLIQUE : DWRITE_FONT_STYLE_NORMAL, &font);
        IDWriteFont_CreateFontFace(font, &faces[nfaces]); IDWriteFontFace_GetMetrics(faces[nfaces], &fm[nfaces]); nfaces++;
    }
    for (p = 0; p < pictures; p++)
    {
        int clip = p % 3 == 2, ink_seen = 0; D2D1_MATRIX_3X2_F id = {{{1, 0, 0, 1, 0, 0}}};
        props.dpiX = props.dpiY = p % 4 == 3 ? 144 : 96;
        if (FAILED(ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &rt))) { printf("no target\n"); return 1; }
        ID2D1RenderTarget_CreateSolidColorBrush(rt, &ink, NULL, &brush);
        ID2D1RenderTarget_BeginDraw(rt); ID2D1RenderTarget_Clear(rt, &white);
        if (clip) { D2D1_RECT_F r = {rnd(0, 150), rnd(0, 100), rnd(160, 380), rnd(110, 290)}; ID2D1RenderTarget_PushAxisAlignedClip(rt, &r, D2D1_ANTIALIAS_MODE_ALIASED); }
        for (i = 0; i < 12; i++)
        {
            static const char chars[] = "AVWjgyQf|_W1,'fJ"; UINT32 cp[10]; UINT16 g[10]; DWRITE_GLYPH_METRICS gm[10]; float adv[10]; DWRITE_GLYPH_OFFSET off[10];
            int f = (int)rnd(0, nfaces - 0.01f), len = (int)rnd(1, 9.9f); DWRITE_GLYPH_RUN run = {0};
            /* as Altium: a large font size made small again by the transform, or a plain one */
            float em = rnd(0, 1) < 0.5f ? 578.0f : rnd(8, 60), px = expf(rnd(logf(6), logf(300))), s = px / em, turn = rnd(0, 1) < 0.5f ? 0 : rnd(0, 6.2832f), skew = rnd(0, 1) < 0.2f ? rnd(-0.8f, 0.8f) : 0, flip = rnd(0, 1) < 0.15f ? -1 : 1;
            D2D1_MATRIX_3X2_F m = {{{s * cosf(turn) * flip, s * sinf(turn) * flip, s * (-sinf(turn) + skew * cosf(turn)), s * (cosf(turn) + skew * sinf(turn)), rnd(-500, 900), rnd(-500, 800)}}};
            D2D1_POINT_2F at = {rnd(-1, 1) * em, rnd(-1, 1) * em};
            for (j = 0; j < len; j++) cp[j] = chars[(int)rnd(0, sizeof(chars) - 1.01f)];
            IDWriteFontFace_GetGlyphIndices(faces[f], cp, len, g); IDWriteFontFace_GetDesignGlyphMetrics(faces[f], g, len, gm, FALSE);
            for (j = 0; j < len; j++) { adv[j] = gm[j].advanceWidth * em / fm[f].designUnitsPerEm; off[j].advanceOffset = rnd(-1, 1) * em; off[j].ascenderOffset = rnd(-1, 1) * em; }
            run.fontFace = faces[f]; run.fontEmSize = em; run.glyphCount = len; run.glyphIndices = g; run.glyphAdvances = adv; run.bidiLevel = rnd(0, 1) < 0.25f;
            if (rnd(0, 1) < 0.25f) run.glyphOffsets = off;
            ID2D1RenderTarget_SetTransform(rt, &m); ID2D1RenderTarget_DrawGlyphRun(rt, at, &run, (ID2D1Brush *)brush, DWRITE_MEASURING_MODE_NATURAL); labels++;
        }
        ID2D1RenderTarget_SetTransform(rt, &id); if (clip) ID2D1RenderTarget_PopAxisAlignedClip(rt);
        if (FAILED(hr = ID2D1RenderTarget_EndDraw(rt, NULL, NULL))) { printf("EndDraw %08lx\n", hr); return 1; }
        ID2D1SolidColorBrush_Release(brush); ID2D1RenderTarget_Release(rt);
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)staging, (ID3D11Resource *)tex); ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &map);
        for (i = 0; i < H; i++) { UINT32 *row = (UINT32 *)((BYTE *)map.pData + i * map.RowPitch); for (j = 0; j < W; j++) { hash = (hash ^ row[j]) * 16777619u; if ((row[j] & 0xffffff) != 0xffffff) ink_seen = 1; } }
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)staging, 0); filled += ink_seen;
    }
    printf("TEXT EDGE: %d pictures, %d labels, %d with something on them, %d fonts, pixels %08x\n", pictures, labels, filled, nfaces, hash);
    return 0;
}
