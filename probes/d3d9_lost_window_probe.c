/* What Direct3D 9 costs after a window it drew to is gone. WPF (Altium's panels) keeps one
 * device for all its windows and makes a swap chain per window; when a panel is rebuilt the
 * window and its swap chain go away while the device keeps drawing into textures.
 *   d3d9_lost_window_probe.exe [none|extra|devwin] [draws]
 *     none    nothing is destroyed (the baseline)
 *     extra   draws to an additional swap chain, then releases it and destroys its window;
 *             then makes and drops a swap chain on another window without drawing to it
 *     devwin  draws to an additional swap chain, destroys the device's own window, then
 *             draws once to the device's own back buffer
 * It then clears a texture <draws> times (default 2000), reads a pixel back and prints the
 * time per draw. Run with WINEDEBUG=warn+d3d to count wined3d's "Trying fallback to the
 * backup window" lines: there should be at most a few, not one per draw.
 * Build: x86_64-w64-mingw32-gcc d3d9_lost_window_probe.c -o d3d9_lost_window_probe.exe -ld3d9 */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void pump(void)
{
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
}

static DWORD read_pixel(IDirect3DDevice9Ex *dev, IDirect3DSurface9 *rt, IDirect3DSurface9 *sys)
{
    D3DLOCKED_RECT lr; DWORD px = 0; HRESULT hr;
    if (FAILED(hr = IDirect3DDevice9Ex_GetRenderTargetData(dev, rt, sys))) { printf("GetRenderTargetData FAILED %08lx\n", hr); return 0; }
    if (SUCCEEDED(IDirect3DSurface9_LockRect(sys, &lr, NULL, D3DLOCK_READONLY)))
    { px = *(DWORD *)((BYTE *)lr.pBits + 32 * lr.Pitch + 32 * 4); IDirect3DSurface9_UnlockRect(sys); }
    return px;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "extra";
    int draws = argc > 2 ? atoi(argv[2]) : 2000, i;
    IDirect3D9Ex *d3d; IDirect3DDevice9Ex *dev; D3DPRESENT_PARAMETERS pp = {0}; HRESULT hr;
    WNDCLASSA wc = {0}; HWND focus, devwin, extra, other; LARGE_INTEGER f, t0, t1;
    IDirect3DSwapChain9 *chain = NULL; IDirect3DSurface9 *bb = NULL, *rt, *sys, *first; IDirect3DTexture9 *tex;
    DWORD px;

    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "d3d9lost"; wc.hInstance = GetModuleHandleA(NULL);
    RegisterClassA(&wc);
    focus = CreateWindowA("d3d9lost", "d3d9 lost window probe", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 700, 500, NULL, NULL, wc.hInstance, NULL);
    devwin = CreateWindowA("d3d9lost", "device", WS_CHILD | WS_VISIBLE, 0, 0, 300, 300, focus, NULL, wc.hInstance, NULL);
    extra = CreateWindowA("d3d9lost", "extra", WS_CHILD | WS_VISIBLE, 320, 0, 300, 300, focus, NULL, wc.hInstance, NULL);
    other = CreateWindowA("d3d9lost", "other", WS_CHILD | WS_VISIBLE, 0, 320, 300, 100, focus, NULL, wc.hInstance, NULL);
    pump();

    if (FAILED(hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d))) { printf("Direct3DCreate9Ex FAILED %08lx\n", hr); return 1; }
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferWidth = 300; pp.BackBufferHeight = 300; pp.hDeviceWindow = devwin; pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    if (FAILED(hr = IDirect3D9Ex_CreateDeviceEx(d3d, 0, D3DDEVTYPE_HAL, focus,
            D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &pp, NULL, &dev)))
    { printf("CreateDeviceEx FAILED %08lx\n", hr); return 1; }
    IDirect3DDevice9Ex_GetRenderTarget(dev, 0, &first);

    /* one frame on the device's own window */
    IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff00a000, 1, 0);
    IDirect3DDevice9Ex_PresentEx(dev, NULL, NULL, NULL, NULL, 0);

    IDirect3DDevice9Ex_CreateTexture(dev, 256, 256, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tex, NULL);
    IDirect3DTexture9_GetSurfaceLevel(tex, 0, &rt);
    IDirect3DDevice9Ex_CreateOffscreenPlainSurface(dev, 256, 256, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, NULL);

    if (strcmp(mode, "none"))
    {
        /* a frame on a second window, through a swap chain of its own */
        pp.hDeviceWindow = extra;
        if (FAILED(hr = IDirect3DDevice9Ex_CreateAdditionalSwapChain(dev, &pp, &chain))) { printf("CreateAdditionalSwapChain FAILED %08lx\n", hr); return 1; }
        IDirect3DSwapChain9_GetBackBuffer(chain, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
        IDirect3DDevice9Ex_SetRenderTarget(dev, 0, bb);
        IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff0000c0, 1, 0);
        IDirect3DSwapChain9_Present(chain, NULL, NULL, NULL, NULL, 0);
        pump();
    }
    IDirect3DDevice9Ex_SetRenderTarget(dev, 0, rt);
    IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff101010, 1, 0);
    read_pixel(dev, rt, sys);

    if (!strcmp(mode, "extra"))
    {
        IDirect3DSurface9_Release(bb); IDirect3DSwapChain9_Release(chain);
        DestroyWindow(extra);
        pump();
        pp.hDeviceWindow = other;
        if (FAILED(hr = IDirect3DDevice9Ex_CreateAdditionalSwapChain(dev, &pp, &chain))) { printf("CreateAdditionalSwapChain FAILED %08lx\n", hr); return 1; }
        IDirect3DSwapChain9_Release(chain);
    }
    else if (!strcmp(mode, "devwin"))
    {
        DestroyWindow(devwin);
        pump();
        IDirect3DDevice9Ex_SetRenderTarget(dev, 0, first);
        IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff00a000, 1, 0);
        IDirect3DDevice9Ex_SetRenderTarget(dev, 0, rt);
    }
    pump();

    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    for (i = 0; i < draws; i++)
    {
        IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff000000 | (i & 0xff) << 16 | 0x8000 | 0x40, 1, 0);
        if (!(i % 16)) read_pixel(dev, rt, sys);   /* each read waits for the draws before it */
    }
    px = read_pixel(dev, rt, sys);
    QueryPerformanceCounter(&t1);

    printf("LOST %s: %d draws, %.1f us per draw, last pixel %08lx (%s)\n", mode, draws,
           (t1.QuadPart - t0.QuadPart) * 1e6 / f.QuadPart / draws, px,
           px == (0xff000000 | ((draws - 1) & 0xff) << 16 | 0x8000 | 0x40) ? "right" : "WRONG");
    fflush(stdout);

    IDirect3DSurface9_Release(sys); IDirect3DSurface9_Release(rt); IDirect3DTexture9_Release(tex);
    if (!strcmp(mode, "devwin")) { IDirect3DSurface9_Release(bb); IDirect3DSwapChain9_Release(chain); }
    IDirect3DSurface9_Release(first);
    IDirect3DDevice9Ex_Release(dev); IDirect3D9Ex_Release(d3d);
    return 0;
}
