/* Asks Windows for a Direct3D 11 device and reports what it got.
 * Altium's PCB editor needs Direct3D; this shows what our Wine can offer it.
 * Build: x86_64-w64-mingw32-gcc d3d11_probe.c -o d3d11_probe.exe -ld3d11 -ldxgi -ldxguid -luuid
 */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdio.h>

int main(void)
{
    static const D3D_FEATURE_LEVEL want[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 };
    D3D_FEATURE_LEVEL got = 0;
    ID3D11Device *device = NULL;
    ID3D11DeviceContext *context = NULL;
    IDXGIDevice *dxgi = NULL;
    IDXGIAdapter *adapter = NULL;
    DXGI_ADAPTER_DESC desc;
    HRESULT hr;

    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, want, 5,
                           D3D11_SDK_VERSION, &device, &got, &context);
    if (hr == E_INVALIDARG)  /* runtime without 11.1 */
        hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, want + 1, 4,
                               D3D11_SDK_VERSION, &device, &got, &context);
    if (FAILED(hr)) {
        printf("D3D11CreateDevice FAILED hr=0x%08lx\n", (unsigned long)hr);
        return 1;
    }
    printf("D3D11 device created, feature level %x.%x\n", (got >> 12) & 0xf, (got >> 8) & 0xf);
    if (SUCCEEDED(ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dxgi)) &&
        SUCCEEDED(IDXGIDevice_GetAdapter(dxgi, &adapter)) &&
        SUCCEEDED(IDXGIAdapter_GetDesc(adapter, &desc)))
        printf("Adapter: %ls  vendor=%04x device=%04x  vram=%lu MB\n", desc.Description,
               desc.VendorId, desc.DeviceId, (unsigned long)(desc.DedicatedVideoMemory >> 20));
    return 0;
}
