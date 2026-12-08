/* Draws a fixed scene of many small Direct2D primitives (rectangles, lines, ellipses,
 * rounded rectangles, a bezier path, text, a clipped group, two frames) into a texture
 * and writes the pixels to a file, so two runs can be compared byte for byte.
 *   d2d_compare.exe <output file>
 * Build: x86_64-w64-mingw32-gcc -O2 d2d_compare.c -o d2d_compare.exe -ld3d11 -ld2d1 -ldwrite -ldxgi -ldxguid -luuid */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <stdio.h>
static const GUID iid_dwrite_factory = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
#define W 640
#define H 480
int main(int argc, char **argv)
{
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_10_0, got; ID3D11Device *device; ID3D11DeviceContext *ctx;
    D3D11_TEXTURE2D_DESC td = {W, H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE};
    ID3D11Texture2D *tex, *staging; IDXGISurface *surface; ID2D1Factory *factory; ID2D1RenderTarget *rt;
    D2D1_RENDER_TARGET_PROPERTIES props = {D2D1_RENDER_TARGET_TYPE_DEFAULT, {DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
    ID2D1SolidColorBrush *brush; IDWriteFactory *dwrite; IDWriteTextFormat *format; IDWriteTextLayout *layout;
    ID2D1PathGeometry *path; ID2D1GeometrySink *sink; D3D11_MAPPED_SUBRESOURCE map; FILE *f; int i, frame; HRESULT hr;
    D2D1_COLOR_F white = {1, 1, 1, 1};
    if (argc < 2) return 2;
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, &got, &ctx))) { printf("no device\n"); return 1; }
    ID3D11Device_CreateTexture2D(device, &td, NULL, &tex);
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Device_CreateTexture2D(device, &td, NULL, &staging);
    ID3D11Texture2D_QueryInterface(tex, &IID_IDXGISurface, (void **)&surface);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory);
    if (FAILED(hr = ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &rt))) { printf("no render target %08lx\n", hr); return 1; }
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &iid_dwrite_factory, (IUnknown **)&dwrite);
    IDWriteFactory_CreateTextFormat(dwrite, L"Tahoma", NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"en-us", &format);
    ID2D1Factory_CreatePathGeometry(factory, &path); ID2D1PathGeometry_Open(path, &sink);
    { D2D1_POINT_2F p0 = {20, 400}; D2D1_BEZIER_SEGMENT b = {{120, 300}, {220, 470}, {320, 380}}; D2D1_POINT_2F p1 = {320, 450};
      ID2D1GeometrySink_BeginFigure(sink, p0, D2D1_FIGURE_BEGIN_FILLED); ID2D1GeometrySink_AddBezier(sink, &b); ID2D1GeometrySink_AddLine(sink, p1); ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED); ID2D1GeometrySink_Close(sink); }
    for (frame = 0; frame < 2; frame++)
    {
        ID2D1RenderTarget_BeginDraw(rt); ID2D1RenderTarget_Clear(rt, &white);
        for (i = 0; i < 400; i++)
        {
            float x = (i * 37) % (W - 60), y = (i * 53) % (H - 40);
            D2D1_COLOR_F c = {(i * 7 % 10) / 10.0f, (i * 3 % 10) / 10.0f, (i * 5 % 10) / 10.0f, 0.5f + (i % 2) * 0.5f};
            D2D1_RECT_F r = {x, y, x + 20 + i % 30, y + 8 + i % 20};
            ID2D1RenderTarget_CreateSolidColorBrush(rt, &c, NULL, &brush);
            switch ((i + frame) % 7)
            {
            case 0: ID2D1RenderTarget_FillRectangle(rt, &r, (ID2D1Brush *)brush); break;
            case 1: { D2D1_POINT_2F a = {x, y}, b = {x + 50, y + (i % 9) * 3}; ID2D1RenderTarget_DrawLine(rt, a, b, (ID2D1Brush *)brush, 1.0f + i % 3, NULL); } break;
            case 2: { D2D1_ELLIPSE e = {{x + 15, y + 10}, 12 + i % 6, 7}; ID2D1RenderTarget_FillEllipse(rt, &e, (ID2D1Brush *)brush); } break;
            case 3: { D2D1_ELLIPSE e = {{x + 15, y + 10}, 10, 9}; ID2D1RenderTarget_DrawEllipse(rt, &e, (ID2D1Brush *)brush, 1.5f, NULL); } break;
            case 4: { D2D1_ROUNDED_RECT rr = {r, 4, 4}; ID2D1RenderTarget_DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)brush, 1.0f, NULL); } break;
            case 5: ID2D1RenderTarget_DrawRectangle(rt, &r, (ID2D1Brush *)brush, 1.0f, NULL); break;
            case 6: { WCHAR text[16]; D2D1_POINT_2F at = {x, y}; swprintf(text, 16, L"PIN_%d", i);
                      IDWriteFactory_CreateTextLayout(dwrite, text, wcslen(text), format, 200.0f, 30.0f, &layout);
                      ID2D1RenderTarget_DrawTextLayout(rt, at, layout, (ID2D1Brush *)brush, D2D1_DRAW_TEXT_OPTIONS_NONE); IDWriteTextLayout_Release(layout); } break;
            }
            if (i == 200) { D2D1_RECT_F clip = {100, 100, 400, 300}; ID2D1RenderTarget_PushAxisAlignedClip(rt, &clip, D2D1_ANTIALIAS_MODE_ALIASED); }
            if (i == 300) ID2D1RenderTarget_PopAxisAlignedClip(rt);
            if (i == 350) { D2D1_MATRIX_3X2_F m = {{{0.8f, 0.2f, -0.2f, 0.8f, 60, 20}}}; ID2D1RenderTarget_SetTransform(rt, &m); }
            ID2D1SolidColorBrush_Release(brush);
        }
        { D2D1_MATRIX_3X2_F id = {{{1, 0, 0, 1, 0, 0}}}; D2D1_COLOR_F c = {0.1f, 0.3f, 0.8f, 0.7f};
          ID2D1RenderTarget_SetTransform(rt, &id); ID2D1RenderTarget_CreateSolidColorBrush(rt, &c, NULL, &brush);
          ID2D1RenderTarget_FillGeometry(rt, (ID2D1Geometry *)path, (ID2D1Brush *)brush, NULL);
          ID2D1RenderTarget_DrawGeometry(rt, (ID2D1Geometry *)path, (ID2D1Brush *)brush, 2.0f, NULL); ID2D1SolidColorBrush_Release(brush); }
        hr = ID2D1RenderTarget_EndDraw(rt, NULL, NULL);
    }
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)staging, (ID3D11Resource *)tex);
    if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &map))) { printf("map failed\n"); return 1; }
    f = fopen(argv[1], "wb");
    for (i = 0; i < H; i++) fwrite((BYTE *)map.pData + i * map.RowPitch, 1, W * 4, f);
    fclose(f);
    printf("EndDraw %08lx, wrote %dx%d\n", hr, W, H);
    return 0;
}
