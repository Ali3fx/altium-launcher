/* Direct3D 9Ex the way WPF uses it (Altium's multi-board schematic is WPF): a device on a
 * window, many textured-free triangles per frame, Present; reports ms per frame and checks a
 * pixel. Compares wined3d's renderers (HKCU\Software\Wine\Direct3D\renderer gl / vulkan).
 *   d3d9_probe.exe [frames [width height]]
 * Build: x86_64-w64-mingw32-gcc d3d9_probe.c -o d3d9_probe.exe -ld3d9 */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>

struct vtx { float x, y, z, rhw; DWORD color; };

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 120, w = argc > 3 ? atoi(argv[2]) : 1600, h = argc > 3 ? atoi(argv[3]) : 1000, i, l;
    IDirect3D9Ex *d3d; IDirect3DDevice9Ex *dev; D3DPRESENT_PARAMETERS pp = {0}; HRESULT hr;
    WNDCLASSA wc = {0}; HWND win; LARGE_INTEGER f, t0, t1; IDirect3DSurface9 *bb, *sys; D3DLOCKED_RECT lr;
    static struct vtx lines[2 * 2000];
    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "d3d9probe"; wc.hInstance = GetModuleHandleA(NULL);
    RegisterClassA(&wc);
    win = CreateWindowA("d3d9probe", "d3d9 probe", WS_POPUP | WS_VISIBLE, 0, 0, w, h, NULL, NULL, wc.hInstance, NULL);
    if (FAILED(hr = Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d))) { printf("Direct3DCreate9Ex FAILED %08lx\n", hr); return 1; }
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferWidth = w; pp.BackBufferHeight = h; pp.hDeviceWindow = win; pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    if (FAILED(hr = IDirect3D9Ex_CreateDeviceEx(d3d, 0, D3DDEVTYPE_HAL, win, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &pp, NULL, &dev)))
    { printf("CreateDeviceEx FAILED %08lx\n", hr); return 1; }
    for (l = 0; l < 2000; l++) {   /* a grid: 1000 vertical, 1000 horizontal lines */
        float p = (l % 1000) * (l < 1000 ? w : h) / 1000.0f;
        lines[2*l].x = l < 1000 ? p : 0; lines[2*l].y = l < 1000 ? 0 : p;
        lines[2*l+1].x = l < 1000 ? p : w; lines[2*l+1].y = l < 1000 ? h : p;
        lines[2*l].rhw = lines[2*l+1].rhw = 1; lines[2*l].color = lines[2*l+1].color = 0xffff8000;
    }
    IDirect3DDevice9Ex_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    for (i = 0; i < frames; i++) {
        IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff202020, 1, 0);
        IDirect3DDevice9Ex_BeginScene(dev);
        for (l = 0; l < 2000; l += 4)   /* small batches, like a UI toolkit */
            IDirect3DDevice9Ex_DrawPrimitiveUP(dev, D3DPT_LINELIST, 4, &lines[2*l], sizeof(struct vtx));
        IDirect3DDevice9Ex_EndScene(dev);
        IDirect3DDevice9Ex_PresentEx(dev, NULL, NULL, NULL, NULL, 0);
    }
    QueryPerformanceCounter(&t1);
    printf("%d frames %dx%d, %.2f ms per frame\n", frames, w, h, (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart / frames);
    /* check: clear colour at a spot between lines */
    IDirect3DDevice9Ex_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
    IDirect3DDevice9Ex_CreateOffscreenPlainSurface(dev, w, h, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, NULL);
    IDirect3DDevice9Ex_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xff102030, 1, 0);
    if (SUCCEEDED(IDirect3DDevice9Ex_GetRenderTargetData(dev, bb, sys)) && SUCCEEDED(IDirect3DSurface9_LockRect(sys, &lr, NULL, D3DLOCK_READONLY)))
    { DWORD px = ((DWORD *)lr.pBits)[5] & 0xffffff; printf("readback %06lx %s\n", px, px == 0x102030 ? "D3D9 OK" : "D3D9 WRONG"); }
    return 0;
}
