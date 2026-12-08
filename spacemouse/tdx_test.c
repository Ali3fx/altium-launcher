/* Test client for wine-tdxinput.dll: does what an application does (create the
 * Device, connect, hook the Sensor and Keyboard events) and prints what arrives
 * for a few seconds.   tdx_test.exe [seconds] */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <ole2.h>
#include <ocidl.h>
#include <stdio.h>
DEFINE_GUID(CLSID_Device, 0x82C5AB54,0xC92C,0x4D52,0xAA,0xC5,0x27,0xE2,0x5E,0x22,0x60,0x4C);
DEFINE_GUID(IID_ISimpleDevice, 0xCB3BF65E,0x0816,0x482A,0xBB,0x11,0x64,0xAF,0x1E,0x83,0x78,0x12);
DEFINE_GUID(DIID_SensorEvents, 0xE6929A4A,0x6F41,0x46C6,0x92,0x52,0xA8,0xCC,0x53,0x47,0x2C,0xB1);
DEFINE_GUID(DIID_KeyboardEvents, 0x6B6BB0A8,0x4491,0x40CF,0xB1,0xA9,0xC1,0x5A,0x80,0x1F,0xE1,0x51);
typedef HRESULT (WINAPI *method0)(void *);
typedef HRESULT (WINAPI *getter)(void *, void *);
#define CALL0(obj, slot) ((method0)(*(void ***)(obj))[slot])(obj)
#define GET(obj, slot, out) ((getter)(*(void ***)(obj))[slot])(obj, out)
static void *sensor; static int events, key_events;
static double last[8];

struct sink { IDispatch iface; int is_keyboard; };
static HRESULT WINAPI sink_QI(IDispatch *iface, REFIID riid, void **out) { *out = iface; return S_OK; }
static ULONG WINAPI sink_AddRef(IDispatch *iface) { return 2; }
static ULONG WINAPI sink_Release(IDispatch *iface) { return 1; }
static HRESULT WINAPI sink_GetTypeInfoCount(IDispatch *iface, UINT *c) { *c = 0; return S_OK; }
static HRESULT WINAPI sink_GetTypeInfo(IDispatch *iface, UINT i, LCID l, ITypeInfo **t) { return E_NOTIMPL; }
static HRESULT WINAPI sink_GetIDsOfNames(IDispatch *iface, REFIID r, LPOLESTR *n, UINT c, LCID l, DISPID *d) { return E_NOTIMPL; }
static HRESULT WINAPI sink_Invoke(IDispatch *iface, DISPID id, REFIID riid, LCID lcid, WORD flags, DISPPARAMS *dp, VARIANT *res, EXCEPINFO *ei, UINT *err)
{
    struct sink *s = (struct sink *)iface;
    if (s->is_keyboard) { key_events++; printf("key %s %ld\n", id == 1 ? "down" : "up", (long)V_I4(&dp->rgvarg[0])); return S_OK; }
    void *t, *r; int i;
    GET(sensor, 7, &t); GET(sensor, 8, &r);
    for (i = 0; i < 4; i++) { GET(t, 7 + 2 * i, &last[i]); GET(r, 7 + 2 * i, &last[4 + i]); }
    IUnknown_Release((IUnknown *)t); IUnknown_Release((IUnknown *)r);
    if (events++ < 6) printf("motion: T %.1f %.1f %.1f len %.1f | R axis %.2f %.2f %.2f angle %.1f\n", last[0], last[1], last[2], last[3], last[4], last[5], last[6], last[7]);
    return S_OK;
}
static IDispatchVtbl sink_vtbl = { sink_QI, sink_AddRef, sink_Release, sink_GetTypeInfoCount, sink_GetTypeInfo, sink_GetIDsOfNames, sink_Invoke };

static void hook(void *source, REFIID events_iid, struct sink *s)
{
    IConnectionPointContainer *cpc; IConnectionPoint *cp; DWORD cookie; HRESULT hr;
    hr = IUnknown_QueryInterface((IUnknown *)source, &IID_IConnectionPointContainer, (void **)&cpc);
    if (SUCCEEDED(hr)) hr = IConnectionPointContainer_FindConnectionPoint(cpc, events_iid, &cp);
    if (SUCCEEDED(hr)) hr = IConnectionPoint_Advise(cp, (IUnknown *)&s->iface, &cookie);
    printf("hook events: %08lx\n", hr);
}

int main(int argc, char **argv)
{
    static struct sink sensor_sink = { { &sink_vtbl }, 0 }, key_sink = { { &sink_vtbl }, 1 };
    void *dev, *kbd; HRESULT hr; MSG msg; double period = 0; DWORD end;
    CoInitialize(NULL);
    hr = CoCreateInstance(&CLSID_Device, NULL, CLSCTX_INPROC_SERVER, &IID_ISimpleDevice, &dev);
    printf("create Device: %08lx\n", hr);
    if (FAILED(hr)) return 1;
    printf("Connect: %08lx\n", CALL0(dev, 7));
    GET(dev, 9, &sensor); GET(dev, 10, &kbd);
    GET(sensor, 10, &period); printf("Period: %.1f\n", period);
    hook(sensor, &DIID_SensorEvents, &sensor_sink); hook(kbd, &DIID_KeyboardEvents, &key_sink);
    end = GetTickCount() + (argc > 1 ? atoi(argv[1]) : 5) * 1000;
    while (GetTickCount() < end)
    {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
    printf("%d motion events, %d key events; last motion T %.1f %.1f %.1f R angle %.1f\n", events, key_events, last[0], last[1], last[2], last[7]);
    fflush(stdout);
    return 0;
}
