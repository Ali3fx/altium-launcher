/* Direct2D arcs (patch 37): strokes a half circle added with ID2D1GeometrySink::AddArc into a
 * Direct3D 11 texture and reads back the pixel at the top of the arc. Wine's AddArc used to add
 * a straight line, and Altium Designer drew no arcs (the coils of its inductor symbols).
 * Prints "ARC OK" when the arc is there. */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <stdio.h>

#define STEP(name, hr) do { HRESULT h_ = (hr); if (FAILED(h_)) { printf("%s FAILED (0x%08lx)\n", name, (unsigned long)h_); return 1; } } while (0)

int main(void)
{
    static const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    D3D_FEATURE_LEVEL got; ID3D11Device *device; ID3D11DeviceContext *context;
    D3D11_TEXTURE2D_DESC td = {0}; ID3D11Texture2D *texture, *staging; IDXGISurface *surface;
    ID2D1Factory *factory; ID2D1RenderTarget *target; ID2D1SolidColorBrush *brush;
    ID2D1PathGeometry *path; ID2D1GeometrySink *sink;
    D2D1_RENDER_TARGET_PROPERTIES props = {0}; D2D1_COLOR_F red = {1, 0, 0, 1}, white = {1, 1, 1, 1};
    D2D1_POINT_2F start = {16, 48};
    D2D1_ARC_SEGMENT arc = {{48, 48}, {16, 16}, 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL};
    D3D11_MAPPED_SUBRESOURCE map; const BYTE *px; int x, y, hits = 0;

    STEP("D3D11 device", D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                           &level, 1, D3D11_SDK_VERSION, &device, &got, &context));
    td.Width = td.Height = 64; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    STEP("texture", ID3D11Device_CreateTexture2D(device, &td, NULL, &texture));
    STEP("surface", ID3D11Texture2D_QueryInterface(texture, &IID_IDXGISurface, (void **)&surface));
    STEP("factory", D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory));
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    STEP("target", ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &target));
    STEP("brush", ID2D1RenderTarget_CreateSolidColorBrush(target, &red, NULL, &brush));
    STEP("path", ID2D1Factory_CreatePathGeometry(factory, &path));
    STEP("sink", ID2D1PathGeometry_Open(path, &sink));
    ID2D1GeometrySink_BeginFigure(sink, start, D2D1_FIGURE_BEGIN_HOLLOW);
    ID2D1GeometrySink_AddArc(sink, &arc);
    ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_OPEN);
    STEP("close sink", ID2D1GeometrySink_Close(sink));
    ID2D1RenderTarget_BeginDraw(target);
    ID2D1RenderTarget_Clear(target, &white);
    ID2D1RenderTarget_DrawGeometry(target, (ID2D1Geometry *)path, (ID2D1Brush *)brush, 3.0f, NULL);
    STEP("draw", ID2D1RenderTarget_EndDraw(target, NULL, NULL));

    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    STEP("staging", ID3D11Device_CreateTexture2D(device, &td, NULL, &staging));
    ID3D11DeviceContext_CopyResource(context, (ID3D11Resource *)staging, (ID3D11Resource *)texture);
    STEP("map", ID3D11DeviceContext_Map(context, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &map));
    /* the top of the half circle is at (32, 32); a straight line would stay at y = 48 */
    for (y = 30; y <= 34; y++)
        for (x = 30; x <= 34; x++)
        {
            px = (const BYTE *)map.pData + y * map.RowPitch + x * 4;
            if (px[2] > 0xc0 && px[1] < 0x60 && px[0] < 0x60) hits++;
        }
    printf("red pixels at the top of the arc: %d of 25 (%s)\n", hits, hits ? "ARC OK" : "NO ARC");
    return hits ? 0 : 2;
}
