/* wine-tdxinput.dll: a stand-in for 3Dconnexion's "TDxInput" COM component, the
 * interface Altium Designer (System\SpaceNavigator.dll) uses to read a SpaceMouse.
 * On Windows that component comes with the 3DxWare driver. Here the motion comes
 * from the Mac driver through the spacemouse-bridge helper, which publishes it in
 * a small shared file (state.h); a watcher thread in this DLL notices new data and
 * posts a message to the thread that created the device object, which raises the
 * usual COM events.
 *
 * Objects: Device (ISimpleDevice), Sensor (ISensor), Keyboard (IKeyboard), TDxInfo,
 * plus Vector3D / AngleAxis value objects. Device, Sensor and Keyboard are single
 * static objects; each is an event source (IConnectionPointContainer).
 *
 * Settings, HKCU\Software\Wine\SpaceMouse (strings):
 *   TranslationScale, RotationScale   multiply the driver's values (default 1.0)
 *   AxisMap   six entries like "+x -z +y +rx -rz +ry": which driver axis, with
 *             which sign, feeds TDxInput's X Y Z and rotation X Y Z (that default
 *             turns the device's frame - Y towards you, Z down - into TDxInput's
 *             Y up, Z towards you)
 *   Log       "1" writes calls and events to C:\ProgramData\WineSpaceMouse\tdxinput.log
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <ole2.h>
#include <olectl.h>
#include <ocidl.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include "state.h"

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif
static const GUID null_guid;

DEFINE_GUID(CLSID_Device,   0x82C5AB54,0xC92C,0x4D52,0xAA,0xC5,0x27,0xE2,0x5E,0x22,0x60,0x4C);
DEFINE_GUID(CLSID_Sensor,   0x85004B00,0x1AA7,0x4777,0xB1,0xCE,0x84,0x27,0x30,0x1B,0x94,0x2D);
DEFINE_GUID(CLSID_Keyboard, 0x25BBE090,0x583A,0x4903,0xA6,0x1B,0xD0,0xEC,0x62,0x9A,0xC4,0xEC);
DEFINE_GUID(CLSID_TDxInfo,  0x1A960ECE,0x0E57,0x4A68,0xB6,0x94,0x83,0x73,0x11,0x4F,0x1F,0xF4);
DEFINE_GUID(IID_ISimpleDevice, 0xCB3BF65E,0x0816,0x482A,0xBB,0x11,0x64,0xAF,0x1E,0x83,0x78,0x12);
DEFINE_GUID(IID_ISensor,       0xF3A6775E,0x6FA1,0x4829,0xBF,0x32,0x5B,0x04,0x5C,0x29,0x07,0x8F);
DEFINE_GUID(IID_IKeyboard,     0xD6F968E7,0x2993,0x48D7,0xAF,0x24,0x8B,0x60,0x2D,0x92,0x5B,0x2C);
DEFINE_GUID(IID_IVector3D,     0x8C2AA71D,0x2B23,0x43F5,0xA6,0xED,0x4D,0xF5,0x7E,0x9C,0xD8,0xD5);
DEFINE_GUID(IID_IAngleAxis,    0x1EF2BAFF,0x54E9,0x4706,0x9F,0x61,0x07,0x8F,0x71,0x34,0xFD,0x35);
DEFINE_GUID(IID_ITDxInfo,      0x00612962,0x8FB6,0x47B2,0xBF,0x98,0x4E,0x8C,0x0F,0xF5,0xF5,0x59);
DEFINE_GUID(DIID_SensorEvents,   0xE6929A4A,0x6F41,0x46C6,0x92,0x52,0xA8,0xCC,0x53,0x47,0x2C,0xB1);
DEFINE_GUID(DIID_KeyboardEvents, 0x6B6BB0A8,0x4491,0x40CF,0xB1,0xA9,0xC1,0x5A,0x80,0x1F,0xE1,0x51);
DEFINE_GUID(DIID_DeviceEvents,   0x8FE3A216,0xE235,0x49A6,0x91,0x36,0xF9,0xD8,0x1F,0xDA,0xDE,0xF5);

/* ---- logging and settings ---- */
static BOOL log_on;
static FILE *log_file;
static unsigned int log_lines;
static void trace(const char *fmt, ...)
{
    va_list ap;
    if (!log_on || log_lines > 4000) return;
    if (!log_file && !(log_file = fopen("C:\\ProgramData\\WineSpaceMouse\\tdxinput.log", "w"))) { log_on = FALSE; return; }
    fprintf(log_file, "%lu ", GetTickCount());
    va_start(ap, fmt); vfprintf(log_file, fmt, ap); va_end(ap);
    fputc('\n', log_file); fflush(log_file);
    log_lines++;
}

static double translation_scale = 1.0, rotation_scale = 1.0;
static int axis_src[6] = {0, 2, 1, 3, 5, 4};          /* +x -z +y +rx -rz +ry */
static int axis_sign[6] = {1, -1, 1, 1, -1, 1};

static BOOL read_setting(const WCHAR *name, char *out, DWORD size)
{
    WCHAR buf[128]; DWORD len = sizeof(buf); HKEY key; LONG r;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Wine\\SpaceMouse", 0, KEY_READ, &key)) return FALSE;
    r = RegGetValueW(key, NULL, name, RRF_RT_REG_SZ, NULL, buf, &len);
    RegCloseKey(key);
    if (r) return FALSE;
    WideCharToMultiByte(CP_ACP, 0, buf, -1, out, size, NULL, NULL);
    return TRUE;
}
static void load_settings(void)
{
    static const char *names[6] = {"x", "y", "z", "rx", "ry", "rz"};
    char buf[128], *p, *tok;
    int i = 0, j;
    if (read_setting(L"Log", buf, sizeof(buf))) log_on = buf[0] == '1';
    if (read_setting(L"TranslationScale", buf, sizeof(buf)) && atof(buf) > 0) translation_scale = atof(buf);
    if (read_setting(L"RotationScale", buf, sizeof(buf)) && atof(buf) > 0) rotation_scale = atof(buf);
    if (read_setting(L"AxisMap", buf, sizeof(buf)))
        for (tok = strtok_r(buf, " ,", &p); tok && i < 6; tok = strtok_r(NULL, " ,", &p), i++)
        {
            int sign = *tok == '-' ? -1 : 1;
            if (*tok == '-' || *tok == '+') tok++;
            for (j = 0; j < 6; j++) if (!_stricmp(tok, names[j])) { axis_src[i] = j; axis_sign[i] = sign; }
        }
    trace("settings: translation x%.3f rotation x%.3f map %d%d%d%d%d%d", translation_scale, rotation_scale,
          axis_src[0], axis_src[1], axis_src[2], axis_src[3], axis_src[4], axis_src[5]);
}

/* ---- current device state ---- */
static double cur_t[3], cur_r[3];          /* translation, rotation vector (TDxInput frame) */
static DWORD cur_buttons;
static BOOL connected;

/* ---- event sources ---- */
struct source
{
    const void *vtbl;                       /* ISimpleDevice / ISensor / IKeyboard */
    IConnectionPointContainer cpc;
    IConnectionPoint cp;
    const IID *iid, *events;
    const char *name;
    IDispatch *sinks[8];
};
static struct source device, sensor, keyboard;
static inline struct source *from_cpc(IConnectionPointContainer *i) { return CONTAINING_RECORD(i, struct source, cpc); }
static inline struct source *from_cp(IConnectionPoint *i) { return CONTAINING_RECORD(i, struct source, cp); }

static void fire(struct source *src, DISPID id, int has_arg, LONG arg)
{
    VARIANT v; DISPPARAMS dp = {0}; unsigned int i;
    if (has_arg) { V_VT(&v) = VT_I4; V_I4(&v) = arg; dp.rgvarg = &v; dp.cArgs = 1; }
    for (i = 0; i < ARRAY_SIZE(src->sinks); i++)
        if (src->sinks[i]) IDispatch_Invoke(src->sinks[i], id, &null_guid, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &dp, NULL, NULL, NULL);
}

/* IUnknown / IDispatch part shared by the three static sources */
static HRESULT WINAPI src_QueryInterface(void *iface, REFIID riid, void **out)
{
    struct source *src = iface;
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IDispatch) || IsEqualGUID(riid, src->iid)) *out = src;
    else if (IsEqualGUID(riid, &IID_IConnectionPointContainer)) *out = &src->cpc;
    else { *out = NULL; return E_NOINTERFACE; }
    return S_OK;
}
static ULONG WINAPI static_AddRef(void *iface) { return 2; }
static ULONG WINAPI static_Release(void *iface) { return 1; }
static HRESULT WINAPI disp_GetTypeInfoCount(void *iface, UINT *count) { *count = 0; return S_OK; }
static HRESULT WINAPI disp_GetTypeInfo(void *iface, UINT index, LCID lcid, ITypeInfo **info) { *info = NULL; return E_NOTIMPL; }
static HRESULT WINAPI disp_GetIDsOfNames(void *iface, REFIID riid, LPOLESTR *names, UINT count, LCID lcid, DISPID *ids) { return E_NOTIMPL; }
static HRESULT WINAPI disp_Invoke(void *iface, DISPID id, REFIID riid, LCID lcid, WORD flags, DISPPARAMS *params, VARIANT *result, EXCEPINFO *ei, UINT *arg_err)
{ trace("IDispatch::Invoke id %ld (late binding is not implemented)", id); return E_NOTIMPL; }

static HRESULT WINAPI cpc_QueryInterface(IConnectionPointContainer *iface, REFIID riid, void **out) { return src_QueryInterface(from_cpc(iface), riid, out); }
static ULONG WINAPI cpc_AddRef(IConnectionPointContainer *iface) { return 2; }
static ULONG WINAPI cpc_Release(IConnectionPointContainer *iface) { return 1; }
static HRESULT WINAPI cpc_EnumConnectionPoints(IConnectionPointContainer *iface, IEnumConnectionPoints **out) { *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI cpc_FindConnectionPoint(IConnectionPointContainer *iface, REFIID riid, IConnectionPoint **out)
{
    struct source *src = from_cpc(iface);
    BOOL ok = IsEqualGUID(riid, src->events);
    trace("%s: FindConnectionPoint -> %s", src->name, ok ? "found" : "no such event interface");
    *out = ok ? &src->cp : NULL;
    return ok ? S_OK : CONNECT_E_NOCONNECTION;
}
static const IConnectionPointContainerVtbl cpc_vtbl = { cpc_QueryInterface, cpc_AddRef, cpc_Release, cpc_EnumConnectionPoints, cpc_FindConnectionPoint };

static HRESULT WINAPI cp_QueryInterface(IConnectionPoint *iface, REFIID riid, void **out)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IConnectionPoint)) { *out = iface; return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI cp_AddRef(IConnectionPoint *iface) { return 2; }
static ULONG WINAPI cp_Release(IConnectionPoint *iface) { return 1; }
static HRESULT WINAPI cp_GetConnectionInterface(IConnectionPoint *iface, IID *iid) { *iid = *from_cp(iface)->events; return S_OK; }
static HRESULT WINAPI cp_GetConnectionPointContainer(IConnectionPoint *iface, IConnectionPointContainer **out) { *out = &from_cp(iface)->cpc; return S_OK; }
static HRESULT WINAPI cp_Advise(IConnectionPoint *iface, IUnknown *sink, DWORD *cookie)
{
    struct source *src = from_cp(iface); IDispatch *disp; unsigned int i;
    if (FAILED(IUnknown_QueryInterface(sink, src->events, (void **)&disp)) &&
        FAILED(IUnknown_QueryInterface(sink, &IID_IDispatch, (void **)&disp))) return CONNECT_E_CANNOTCONNECT;
    for (i = 0; i < ARRAY_SIZE(src->sinks); i++)
        if (!src->sinks[i]) { src->sinks[i] = disp; *cookie = i + 1; trace("%s: event sink %u connected", src->name, i + 1); return S_OK; }
    IDispatch_Release(disp);
    return CONNECT_E_ADVISELIMIT;
}
static HRESULT WINAPI cp_Unadvise(IConnectionPoint *iface, DWORD cookie)
{
    struct source *src = from_cp(iface);
    if (!cookie || cookie > ARRAY_SIZE(src->sinks) || !src->sinks[cookie - 1]) return CONNECT_E_NOCONNECTION;
    IDispatch_Release(src->sinks[cookie - 1]); src->sinks[cookie - 1] = NULL;
    trace("%s: event sink %lu disconnected", src->name, cookie);
    return S_OK;
}
static HRESULT WINAPI cp_EnumConnections(IConnectionPoint *iface, IEnumConnections **out) { *out = NULL; return E_NOTIMPL; }
static const IConnectionPointVtbl cp_vtbl = { cp_QueryInterface, cp_AddRef, cp_Release, cp_GetConnectionInterface, cp_GetConnectionPointContainer, cp_Advise, cp_Unadvise, cp_EnumConnections };

/* ---- Vector3D and AngleAxis: four doubles, the fourth is length / angle ---- */
struct vec { const void *vtbl; LONG ref; const IID *iid; double v[3]; double angle; BOOL is_angle; };
static HRESULT WINAPI vec_QueryInterface(void *iface, REFIID riid, void **out)
{
    struct vec *vec = iface;
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IDispatch) || IsEqualGUID(riid, vec->iid)) { InterlockedIncrement(&vec->ref); *out = vec; return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI vec_AddRef(void *iface) { return InterlockedIncrement(&((struct vec *)iface)->ref); }
static ULONG WINAPI vec_Release(void *iface) { LONG r = InterlockedDecrement(&((struct vec *)iface)->ref); if (!r) free(iface); return r; }
static double vec_len(const struct vec *v) { return sqrt(v->v[0]*v->v[0] + v->v[1]*v->v[1] + v->v[2]*v->v[2]); }
#define VEC_GETPUT(n) \
    static HRESULT WINAPI vec_get_##n(void *iface, double *out) { *out = ((struct vec *)iface)->v[n]; return S_OK; } \
    static HRESULT WINAPI vec_put_##n(void *iface, double val) { ((struct vec *)iface)->v[n] = val; return S_OK; }
VEC_GETPUT(0) VEC_GETPUT(1) VEC_GETPUT(2)
static HRESULT WINAPI vec_get_last(void *iface, double *out)
{
    struct vec *v = iface;
    *out = v->is_angle ? v->angle : vec_len(v);
    return S_OK;
}
static HRESULT WINAPI vec_put_last(void *iface, double val)
{
    struct vec *v = iface; double len = vec_len(v); int i;
    if (v->is_angle) { v->angle = val; return S_OK; }
    for (i = 0; i < 3; i++) v->v[i] = len > 0 ? v->v[i] * val / len : 0;
    return S_OK;
}
static const void *const vec_vtbl[] = { vec_QueryInterface, vec_AddRef, vec_Release, disp_GetTypeInfoCount, disp_GetTypeInfo, disp_GetIDsOfNames, disp_Invoke,
    vec_get_0, vec_put_0, vec_get_1, vec_put_1, vec_get_2, vec_put_2, vec_get_last, vec_put_last };

static struct vec *make_vec(const double *xyz, BOOL is_angle)
{
    struct vec *v = calloc(1, sizeof(*v)); int i;
    v->vtbl = vec_vtbl; v->ref = 1; v->is_angle = is_angle; v->iid = is_angle ? &IID_IAngleAxis : &IID_IVector3D;
    for (i = 0; i < 3; i++) v->v[i] = xyz[i];
    if (is_angle)                       /* unit axis + angle = length of the rotation vector */
    {
        v->angle = vec_len(v);
        for (i = 0; i < 3; i++) v->v[i] = v->angle > 0 ? v->v[i] / v->angle : 0;
    }
    return v;
}

/* ---- ISensor: Translation, Rotation, Device, Period ---- */
static unsigned int sensor_reads;
static HRESULT WINAPI sensor_get_Translation(void *iface, void **out) { if (sensor_reads++ < 3) trace("Sensor.Translation read"); *out = make_vec(cur_t, FALSE); return S_OK; }
static HRESULT WINAPI sensor_get_Rotation(void *iface, void **out) { *out = make_vec(cur_r, TRUE); return S_OK; }
static HRESULT WINAPI sensor_get_Device(void *iface, IDispatch **out) { *out = (IDispatch *)&device; return S_OK; }
static HRESULT WINAPI sensor_get_Period(void *iface, double *out) { *out = 16.0; return S_OK; }
static const void *const sensor_vtbl[] = { src_QueryInterface, static_AddRef, static_Release, disp_GetTypeInfoCount, disp_GetTypeInfo, disp_GetIDsOfNames, disp_Invoke,
    sensor_get_Translation, sensor_get_Rotation, sensor_get_Device, sensor_get_Period };

/* ---- IKeyboard: Keys, ProgrammableKeys, GetKeyLabel, GetKeyName, Device, IsKeyDown, IsKeyUp ---- */
static HRESULT WINAPI kbd_get_Keys(void *iface, LONG *out) { *out = 2; return S_OK; }
static HRESULT WINAPI kbd_GetKeyLabel(void *iface, LONG key, BSTR *out)
{
    WCHAR buf[32]; swprintf(buf, ARRAY_SIZE(buf), L"Button %ld", key);
    *out = SysAllocString(buf); return S_OK;
}
static HRESULT WINAPI kbd_get_Device(void *iface, IDispatch **out) { *out = (IDispatch *)&device; return S_OK; }
static HRESULT WINAPI kbd_IsKeyDown(void *iface, LONG key, VARIANT_BOOL *out) { *out = (key >= 1 && key <= 32 && (cur_buttons & (1u << (key - 1)))) ? VARIANT_TRUE : VARIANT_FALSE; return S_OK; }
static HRESULT WINAPI kbd_IsKeyUp(void *iface, LONG key, VARIANT_BOOL *out) { kbd_IsKeyDown(iface, key, out); *out = *out ? VARIANT_FALSE : VARIANT_TRUE; return S_OK; }
static const void *const keyboard_vtbl[] = { src_QueryInterface, static_AddRef, static_Release, disp_GetTypeInfoCount, disp_GetTypeInfo, disp_GetIDsOfNames, disp_Invoke,
    kbd_get_Keys, kbd_get_Keys, kbd_GetKeyLabel, kbd_GetKeyLabel, kbd_get_Device, kbd_IsKeyDown, kbd_IsKeyUp };

/* ---- polling the helper's shared file ---- */
static const struct sm_state *shared;
static HWND timer_window;
static DWORD last_seq, last_open_try;
static BOOL was_moving;

static void open_shared(void)
{
    HANDLE file, map;
    last_open_try = GetTickCount();
    file = CreateFileW(L"C:\\ProgramData\\WineSpaceMouse\\state.bin", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    if ((map = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, sizeof(*shared), NULL)))
    {
        shared = MapViewOfFile(map, FILE_MAP_READ, 0, 0, sizeof(*shared));
        CloseHandle(map);
    }
    CloseHandle(file);
    trace("shared state file %s", shared ? "mapped" : "could not be mapped");
}

static void poll_device(void)
{
    struct sm_state snap; DWORD seq, changed; int i, tries = 0; BOOL moving = FALSE;
    static unsigned int logged;

    if (!shared) { if (GetTickCount() - last_open_try > 2000) open_shared(); return; }
    do { seq = shared->seq; snap = *shared; } while ((seq & 1 || seq != shared->seq) && ++tries < 4);
    if (snap.magic != SM_MAGIC || seq == last_seq) return;
    last_seq = seq;

    for (i = 0; i < 3; i++)
    {
        cur_t[i] = axis_sign[i] * snap.axis[axis_src[i]] * translation_scale;
        cur_r[i] = axis_sign[i + 3] * snap.axis[axis_src[i + 3]] * rotation_scale;
        if (cur_t[i] || cur_r[i]) moving = TRUE;
    }
    if (moving || was_moving)           /* one last event with zeros when the cap is let go */
    {
        static LARGE_INTEGER freq, window_start;
        static double total_ms, max_ms;
        static unsigned int count;
        LARGE_INTEGER t0, t1;
        double ms;

        if (logged < 12 && moving) { logged++; trace("motion t %.0f %.0f %.0f  r %.0f %.0f %.0f", cur_t[0], cur_t[1], cur_t[2], cur_r[0], cur_r[1], cur_r[2]); }
        if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&t0);
        fire(&sensor, 1, 0, 0);
        QueryPerformanceCounter(&t1);

        /* how long the program takes to act on one motion event, every two seconds */
        ms = (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
        if (!count) window_start = t0;
        count++; total_ms += ms; if (ms > max_ms) max_ms = ms;
        if ((t1.QuadPart - window_start.QuadPart) >= 2 * freq.QuadPart || !moving)
        {
            trace("sensor events: %u in %.1f s, handling took avg %.1f ms, max %.1f ms", count,
                  (double)(t1.QuadPart - window_start.QuadPart) / freq.QuadPart, total_ms / count, max_ms);
            count = 0; total_ms = max_ms = 0;
        }
    }
    was_moving = moving;

    changed = snap.buttons ^ cur_buttons;
    cur_buttons = snap.buttons;
    for (i = 0; i < 32; i++)
        if (changed & (1u << i))
        {
            trace("button %d %s", i + 1, (cur_buttons & (1u << i)) ? "down" : "up");
            fire(&keyboard, (cur_buttons & (1u << i)) ? 1 : 2, 1, i + 1);
        }
}

/* New data is announced with a posted message, not found by a timer: WM_TIMER is
 * only delivered when the queue is otherwise empty, and a 3D view that redraws all
 * the time left it about 7 chances a second. A watcher thread looks at the shared
 * sequence number every few milliseconds and posts one WM_APP at a time; the slow
 * timer remains as a safety net and to (re)open the shared file. */
#define WM_SM_DATA (WM_APP + 1)
static LONG post_pending;

static DWORD WINAPI watch_thread(void *arg)
{
    DWORD seen = 0, last_change = 0;
    for (;;)
    {
        const struct sm_state *st = shared;
        /* look often while the device is in use, rarely once it has rested for a second */
        Sleep(GetTickCount() - last_change < 1000 ? 4 : 40);
        if (!st || !timer_window) continue;
        if (st->seq != seen && !(st->seq & 1) && !InterlockedExchange(&post_pending, 1))
        {
            seen = st->seq;
            last_change = GetTickCount();
            if (!PostMessageW(timer_window, WM_SM_DATA, 0, 0)) InterlockedExchange(&post_pending, 0);
        }
    }
    return 0;
}

static LRESULT CALLBACK timer_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_SM_DATA) { InterlockedExchange(&post_pending, 0); poll_device(); return 0; }
    if (msg == WM_TIMER) { poll_device(); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void start_polling(void)
{
    WNDCLASSW wc = {0};
    if (timer_window) return;
    wc.lpfnWndProc = timer_proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"WineTDxInputTimer";
    RegisterClassW(&wc);
    timer_window = CreateWindowW(wc.lpszClassName, NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
    SetTimer(timer_window, 1, 250, NULL);
    open_shared();
    CloseHandle(CreateThread(NULL, 0, watch_thread, NULL, 0, NULL));
    trace("polling started on thread %04lx", GetCurrentThreadId());
}

/* ---- ISimpleDevice: Connect, Disconnect, Sensor, Keyboard, Type, IsConnected, LoadPreferences ---- */
static HRESULT WINAPI dev_Connect(void *iface) { trace("Device.Connect"); connected = TRUE; start_polling(); return S_OK; }
static HRESULT WINAPI dev_Disconnect(void *iface) { trace("Device.Disconnect"); connected = FALSE; return S_OK; }
static HRESULT WINAPI dev_get_Sensor(void *iface, void **out) { trace("Device.Sensor"); *out = &sensor; return S_OK; }
static HRESULT WINAPI dev_get_Keyboard(void *iface, void **out) { trace("Device.Keyboard"); *out = &keyboard; return S_OK; }
static HRESULT WINAPI dev_get_Type(void *iface, LONG *out) { trace("Device.Type"); *out = 6; return S_OK; }
static HRESULT WINAPI dev_get_IsConnected(void *iface, VARIANT_BOOL *out) { *out = connected ? VARIANT_TRUE : VARIANT_FALSE; return S_OK; }
static HRESULT WINAPI dev_LoadPreferences(void *iface, BSTR name) { trace("Device.LoadPreferences(%ls)", name ? name : L""); return S_OK; }
static const void *const device_vtbl[] = { src_QueryInterface, static_AddRef, static_Release, disp_GetTypeInfoCount, disp_GetTypeInfo, disp_GetIDsOfNames, disp_Invoke,
    dev_Connect, dev_Disconnect, dev_get_Sensor, dev_get_Keyboard, dev_get_Type, dev_get_IsConnected, dev_LoadPreferences };

/* ---- ITDxInfo: RevisionNumber ---- */
static HRESULT WINAPI info_QueryInterface(void *iface, REFIID riid, void **out)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IDispatch) || IsEqualGUID(riid, &IID_ITDxInfo)) { *out = iface; return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
/* Altium splits this at the dots, turns the three parts into numbers and wants at
 * least 1.1.0 - anything that is not "number.number.number" fails with "OLE error
 * 8000FFFF" whenever a document opens. */
static HRESULT WINAPI info_RevisionNumber(void *iface, BSTR *out) { trace("TDxInfo.RevisionNumber"); *out = SysAllocString(L"10.0.0"); return S_OK; }
static const void *const info_vtbl[] = { info_QueryInterface, static_AddRef, static_Release, disp_GetTypeInfoCount, disp_GetTypeInfo, disp_GetIDsOfNames, disp_Invoke, info_RevisionNumber };
static const void *info = info_vtbl;

static void init_sources(void)
{
    static BOOL done;
    if (done) return;
    done = TRUE;
    device = (struct source){ device_vtbl, {(IConnectionPointContainerVtbl *)&cpc_vtbl}, {(IConnectionPointVtbl *)&cp_vtbl}, &IID_ISimpleDevice, &DIID_DeviceEvents, "Device" };
    sensor = (struct source){ sensor_vtbl, {(IConnectionPointContainerVtbl *)&cpc_vtbl}, {(IConnectionPointVtbl *)&cp_vtbl}, &IID_ISensor, &DIID_SensorEvents, "Sensor" };
    keyboard = (struct source){ keyboard_vtbl, {(IConnectionPointContainerVtbl *)&cpc_vtbl}, {(IConnectionPointVtbl *)&cp_vtbl}, &IID_IKeyboard, &DIID_KeyboardEvents, "Keyboard" };
    load_settings();
}

/* ---- class factories ---- */
struct factory { IClassFactory iface; void *object; const char *name; BOOL needs_polling; };
static HRESULT WINAPI cf_QueryInterface(IClassFactory *iface, REFIID riid, void **out)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IClassFactory)) { *out = iface; return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
static ULONG WINAPI cf_AddRef(IClassFactory *iface) { return 2; }
static ULONG WINAPI cf_Release(IClassFactory *iface) { return 1; }
static HRESULT WINAPI cf_CreateInstance(IClassFactory *iface, IUnknown *outer, REFIID riid, void **out)
{
    struct factory *f = CONTAINING_RECORD(iface, struct factory, iface);
    HRESULT hr;
    if (outer) return CLASS_E_NOAGGREGATION;
    hr = IUnknown_QueryInterface((IUnknown *)f->object, riid, out);
    trace("create %s -> %08lx", f->name, hr);
    if (SUCCEEDED(hr) && f->needs_polling) start_polling();
    return hr;
}
static HRESULT WINAPI cf_LockServer(IClassFactory *iface, BOOL lock) { return S_OK; }
static const IClassFactoryVtbl cf_vtbl = { cf_QueryInterface, cf_AddRef, cf_Release, cf_CreateInstance, cf_LockServer };
static struct factory factories[4] = {
    { {(IClassFactoryVtbl *)&cf_vtbl}, &device, "Device", FALSE }, { {(IClassFactoryVtbl *)&cf_vtbl}, &sensor, "Sensor", TRUE },
    { {(IClassFactoryVtbl *)&cf_vtbl}, &keyboard, "Keyboard", TRUE }, { {(IClassFactoryVtbl *)&cf_vtbl}, &info, "TDxInfo", FALSE } };

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void **out)
{
    static const CLSID *const ids[4] = { &CLSID_Device, &CLSID_Sensor, &CLSID_Keyboard, &CLSID_TDxInfo };
    int i;
    init_sources();
    for (i = 0; i < 4; i++)
        if (IsEqualGUID(clsid, ids[i])) return IClassFactory_QueryInterface(&factories[i].iface, riid, out);
    *out = NULL;
    return CLASS_E_CLASSNOTAVAILABLE;
}
HRESULT WINAPI DllCanUnloadNow(void) { return S_FALSE; }
