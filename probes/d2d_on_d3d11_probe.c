/* Exercises what Altium's schematic editor does: Direct2D drawing into a Direct3D 11
 * texture through its DXGI surface. Reports each step, and reads one pixel back.
 * Build: x86_64-w64-mingw32-gcc d2d_on_d3d11_probe.c -o d2d_on_d3d11_probe.exe -ld3d11 -ld2d1 -ldxguid -luuid */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1.h>
#include <stdio.h>

#define STEP(name, hr) do { printf("%-34s %s (0x%08lx)\n", name, SUCCEEDED(hr) ? "ok" : "FAILED", (unsigned long)(hr)); if (FAILED(hr)) return 1; } while (0)

int main(void)
{
    static const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    D3D_FEATURE_LEVEL got; ID3D11Device *device; ID3D11DeviceContext *context;
    D3D11_TEXTURE2D_DESC td = {0}; ID3D11Texture2D *texture, *staging; IDXGISurface *surface;
    ID2D1Factory *factory; ID2D1RenderTarget *target; ID2D1SolidColorBrush *brush;
    D2D1_RENDER_TARGET_PROPERTIES props = {0}; D2D1_COLOR_F red = {1.0f, 0.0f, 0.0f, 1.0f}, white = {1, 1, 1, 1};
    D2D1_RECT_F rect = {8, 8, 56, 56}; D3D11_MAPPED_SUBRESOURCE map; HRESULT hr; const BYTE *px;

    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1,
                           D3D11_SDK_VERSION, &device, &got, &context);
    STEP("D3D11 device at level 11.0", hr);
    td.Width = td.Height = 64; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    STEP("create texture", ID3D11Device_CreateTexture2D(device, &td, NULL, &texture));
    STEP("texture -> IDXGISurface", ID3D11Texture2D_QueryInterface(texture, &IID_IDXGISurface, (void **)&surface));
    STEP("Direct2D factory", D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&factory));
    props.pixelFormat.format = DXGI_FORMAT_UNKNOWN; props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    STEP("Direct2D target on the surface", ID2D1Factory_CreateDxgiSurfaceRenderTarget(factory, surface, &props, &target));
    STEP("brush", ID2D1RenderTarget_CreateSolidColorBrush(target, &red, NULL, &brush));
    ID2D1RenderTarget_BeginDraw(target);
    ID2D1RenderTarget_Clear(target, &white);
    ID2D1RenderTarget_FillRectangle(target, &rect, (ID2D1Brush *)brush);
    STEP("draw (EndDraw)", ID2D1RenderTarget_EndDraw(target, NULL, NULL));

    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    STEP("staging texture", ID3D11Device_CreateTexture2D(device, &td, NULL, &staging));
    ID3D11DeviceContext_CopyResource(context, (ID3D11Resource *)staging, (ID3D11Resource *)texture);
    STEP("read back", ID3D11DeviceContext_Map(context, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &map));
    px = (const BYTE *)map.pData + 32 * map.RowPitch + 32 * 4;
    printf("centre pixel BGRA = %02x %02x %02x %02x  (%s; red expected: 00 00 ff ff)\n", px[0], px[1], px[2], px[3],
           px[0] == 0 && px[1] == 0 && px[2] == 0xff ? "CORRECT" : "WRONG");
    px = (const BYTE *)map.pData + 2 * map.RowPitch + 2 * 4;
    printf("corner pixel BGRA = %02x %02x %02x %02x  (white expected)\n", px[0], px[1], px[2], px[3]);
    return 0;
}
