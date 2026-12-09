/* dcomp_obj.c - COM glue for hand-vtabled objects, logging stubs, shared D3D11 / D2D 1.1 device */
#include "dcomp_priv.h"

/* ID3D10Multithread (d3d10.h): 3 Enter, 4 Leave, 5 SetMultithreadProtected, 6 GetMultithreadProtected */
WXR_INLINE void d3d_mt_Enter(void *mt)
{
    WXR_SLOT(mt, 3, void(STDMETHODCALLTYPE *)(void *))(mt);
}
WXR_INLINE void d3d_mt_Leave(void *mt)
{
    WXR_SLOT(mt, 4, void(STDMETHODCALLTYPE *)(void *))(mt);
}
WXR_INLINE BOOL d3d_mt_SetMultithreadProtected(void *mt, BOOL on)
{
    return WXR_SLOT(mt, 5, BOOL(STDMETHODCALLTYPE *)(void *, BOOL))(mt, on);
}
WXR_INLINE BOOL d3d_mt_GetMultithreadProtected(void *mt)
{
    return WXR_SLOT(mt, 6, BOOL(STDMETHODCALLTYPE *)(void *))(mt);
}
/* ID2D1Resource (d2d1.h): 3 GetFactory, on any D2D resource or device */
WXR_INLINE void d2d_resource_GetFactory(void *res, ID2D1Factory **fac)
{
    WXR_SLOT(res, 3, void(WINAPI *)(void *, ID2D1Factory **))(res, fac);
}
#include <stdarg.h>

const char *dc_guid(const GUID *g, char *b)
{
    _snprintf(b, 40, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", (unsigned long)g->Data1, g->Data2, g->Data3,
              g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
    return b;
}
HRESULT dc_stub(const char *table, int slot, const char *name, HRESULT hr)
{
    static LONG seen[16][96];
    static const char *names[16];
    int t, k = -1;
    for (t = 0; t < 16; t++) {
        if (names[t] == table) {
            k = t;
            break;
        }
        if (!names[t]) {
            names[t] = table;
            k = t;
            break;
        }
    }
    if (k >= 0 && slot >= 0 && slot < 96) {
        if (InterlockedExchange(&seen[k][slot], 1)) {
            return hr;
        }
    }
    comp_log("UNIMPLEMENTED(dcomp slot) %s[%d] %s -> 0x%08lX\n", table, slot, name, (unsigned long)hr);
    return hr;
}

/* ---------------- HObj ---------------- */
HObj *hobj_new(size_t size, const char *name, const HIface *ifs, int n, void (*dtor)(HObj *))
{
    HObj *o = (HObj *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size < sizeof(HObj) ? sizeof(HObj) : size);
    int i;
    if (!o) {
        return NULL;
    }
    o->ref = 1;
    o->cls = -1;
    o->name = name;
    o->ifs = ifs;
    o->nifs = n > 6 ? 6 : n;
    o->dtor = dtor;
    for (i = 0; i < o->nifs; i++) {
        o->views[i].vt = ifs[i].vt;
        o->views[i].obj = o;
    }
    return o;
}
static HRESULT hobj_qi(HObj *o, REFIID r, void **p)
{
    int i;
    char g[40];
    if (!p) {
        return E_POINTER;
    }
    *p = NULL;
    if (IsEqualGUID(r, &IID_IUnknown)) {
        *p = &o->views[0];
        InterlockedIncrement(&o->ref);
        return S_OK;
    }
    for (i = 0; i < o->nifs; i++) {
        if (IsEqualGUID(o->ifs[i].iid, r)) {
            *p = &o->views[i];
            InterlockedIncrement(&o->ref);
            return S_OK;
        }
    }
    /* each (object kind, interface) once */
    {
        static DWORD seen[256];
        static LONG nseen;
        DWORD h = (DWORD)(ULONG_PTR)o->name ^ r->Data1 ^ ((DWORD)r->Data2 << 16) ^ r->Data4[7];
        LONG k, ns = nseen;
        int dup = 0;
        for (k = 0; k < ns && k < 256; k++) {
            if (seen[k] == h) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            if (ns < 256) {
                seen[ns] = h;
                nseen = ns + 1;
            }
            comp_log("QI %s iid=%s -> E_NOINTERFACE (logged once)\n", o->name, dc_guid(r, g));
        }
    }
    return E_NOINTERFACE;
}
HRESULT hobj_return(HObj *o, REFIID iid, void **out)
{
    HRESULT hr;
    if (!o) {
        return E_OUTOFMEMORY;
    }
    hr = hobj_qi(o, iid, out);
    hv_Release(&o->views[0]);
    return hr;
}
HRESULT STDMETHODCALLTYPE hv_QI(void *This, REFIID r, void **p)
{
    CObj *o = ((CView *)This)->obj;
    if (!o) {
        char g[40];
        comp_log("hv_QI on view %p with no object (iid %s)\n", This, dc_guid(r, g));
        if (p) {
            *p = NULL;
        }
        return E_NOINTERFACE;
    }
    if (o->cls < 0) {
        return hobj_qi((HObj *)o, r, p);
    }
    return cv_QI(&o->views[0], r, p);
}
ULONG STDMETHODCALLTYPE hv_AddRef(void *This)
{
    CObj *o = ((CView *)This)->obj;
    if (o->cls >= 0) {
        return cv_AddRef(&o->views[0]);
    }
    return (ULONG)InterlockedIncrement(&o->ref);
}
ULONG STDMETHODCALLTYPE hv_Release(void *This)
{
    CObj *o = ((CView *)This)->obj;
    LONG n;
    if (o->cls >= 0) {
        return cv_Release(&o->views[0]);
    }
    n = InterlockedDecrement(&o->ref);
    if (n == 0) {
        HObj *h = (HObj *)o;
        if (h->dtor) {
            h->dtor(h);
        }
        HeapFree(GetProcessHeap(), 0, h);
    }
    return (ULONG)n;
}

/* ---------------- shared devices ---------------- */
CRITICAL_SECTION g_dc_lock;
HWND g_dc_target_hwnd;
static DcDev g_dev;
static INIT_ONCE g_dev_once = INIT_ONCE_STATIC_INIT;
static void dev_from_dxgi(IDXGIDevice *dx, ID3D11Device *d3d)
{
    D2D1_FACTORY_OPTIONS o;
    HRESULT hr;
    IDXGIAdapter *ad = NULL;
    memset(&o, 0, sizeof o);
    g_dev.dxgi = dx;
    IDXGIDevice_AddRef(dx);
    g_dev.d3d = d3d;
    if (d3d) {
        ID3D11Device_AddRef(d3d);
    }
    hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &IID_ID2D1Factory1, &o, (void **)&g_dev.f1);
    if (SUCCEEDED(hr)) {
        hr = ID2D1Factory1_CreateDevice(g_dev.f1, dx, &g_dev.d2d);
    }
    if (FAILED(hr)) {
        comp_log("D2D 1.1 device creation failed 0x%08lX (Platform Update missing?)\n", (unsigned long)hr);
    }
    if (SUCCEEDED(IDXGIDevice_GetAdapter(dx, &ad))) {
        IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory2, (void **)&g_dev.dxf);
        IDXGIAdapter_Release(ad);
    }
    comp_log("dcomp devices: d3d=%p d2d=%p dxgiFactory2=%p (%s device)\n", (void *)g_dev.d3d, (void *)g_dev.d2d,
             (void *)g_dev.dxf, g_dev.given ? "client-supplied" : "default");
}
static BOOL CALLBACK dev_default(PINIT_ONCE io, PVOID p, PVOID *c)
{
    ID3D11Device *d3d = NULL;
    IDXGIDevice *dx = NULL;
    D3D_FEATURE_LEVEL fl;
    HRESULT hr;
    int i;
    static const D3D_DRIVER_TYPE dt[2] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};
    (void)io;
    (void)p;
    (void)c;
    if (g_dev.d2d) {
        return TRUE;
    }
    { /* XAML's D3D device when it already exists (wxrsys records it): XAML draws into our surfaces with its own device (IDXGISurface route),
           so they must live on that device. A separate default device made Clock's surfaces cross-device: device removed (0x887A0005). */
        typedef HRESULT(WINAPI * PGD)(REFIID, void **);
        PGD gd = (PGD)GetProcAddress(GetModuleHandleW(L"wxrsys.dll"), "WxrDx_GetDevice");
        if (gd && SUCCEEDED(gd(&IID_ID3D11Device, (void **)&d3d)) && d3d) {
            ID3D11Device_QueryInterface(d3d, &IID_IDXGIDevice, (void **)&dx);
            if (dx) {
                dev_from_dxgi(dx, d3d);
                IDXGIDevice_Release(dx);
            }
            ID3D11Device_Release(d3d);
            if (g_dev.d2d) {
                comp_log("dcomp default device: XAML's D3D device\n");
                return TRUE;
            }
            d3d = NULL;
        }
    }
    for (i = 0; i < 2; i++) {
        hr = D3D11CreateDevice(NULL, dt[i], NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &d3d,
                               &fl, NULL);
        if (SUCCEEDED(hr)) {
            break;
        }
    }
    if (!d3d) {
        comp_log("D3D11CreateDevice failed 0x%08lX\n", (unsigned long)hr);
        return TRUE;
    }
    { /* XAML's render thread draws into our surfaces (BeginDraw/EndDraw) while the UI thread composes and presents on this device:
           serialise the immediate context (Clock crashed in the driver's worker thread on its first frames) */
        /* ID3D10Multithread */
        static const GUID iid_mt = {0x9B7E4E00, 0x342C, 0x4106, {0xA1, 0x9F, 0x4F, 0x27, 0x04, 0xF6, 0x89, 0xF0}};
        void *mt = NULL;
        if (SUCCEEDED(ID3D11Device_QueryInterface(d3d, &iid_mt, &mt)) && mt) {
            d3d_mt_SetMultithreadProtected(mt, TRUE);
            wxr_Release(mt);
        }
    }
    ID3D11Device_QueryInterface(d3d, &IID_IDXGIDevice, (void **)&dx);
    if (dx) {
        dev_from_dxgi(dx, d3d);
        IDXGIDevice_Release(dx);
    }
    ID3D11Device_Release(d3d);
    return TRUE;
}
/* After a device loss (driver reset or update, adapter disabled, VirtualBox's VBoxSVGA dropping it) XAML makes a new D3D11 device and
   hands the compositor its new ID2D1Device. The primary device then moves to a new snapshot: XAML's new D3D11 device (the recent device
   that pairs with that ID2D1Device; any other healthy device may be d2d1's WARP device) with a D2D device of the SAME factory - geometries made earlier
   stay usable (a new factory: D2DERR_WRONG_FACTORY at EndDraw). Surfaces and targets rebuild themselves on it (gen). Retired snapshots
   are kept: another thread may still hold one, and device losses are rare. */
static DcDev *volatile g_cur;
static SRWLOCK g_recover_lock = SRWLOCK_INIT;
DcDev *dc_dev(void)
{
    DcDev *c;
    InitOnceExecuteOnce(&g_dev_once, dev_default, NULL, NULL);
    c = g_cur;
    return c ? c : g_dev.d2d ? &g_dev : NULL;
}
/* is d2d made on d3d: a bitmap of its texture is accepted */
static BOOL dev_pairs(ID3D11Device *d3d, ID2D1Device *d2d)
{
    D3D11_TEXTURE2D_DESC td;
    ID3D11Texture2D *tex = NULL;
    IDXGISurface *ds = NULL;
    ID2D1DeviceContext *dc = NULL;
    ID2D1Bitmap1 *bmp = NULL;
    D2D1_BITMAP_PROPERTIES1 bp;
    HRESULT hr;
    memset(&td, 0, sizeof td);
    td.Width = td.Height = 1;
    td.MipLevels = td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    memset(&bp, 0, sizeof bp);
    bp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    bp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    bp.dpiX = bp.dpiY = 96;
    hr = ID3D11Device_CreateTexture2D(d3d, &td, NULL, &tex);
    if (SUCCEEDED(hr)) {
        hr = ID3D11Texture2D_QueryInterface(tex, &IID_IDXGISurface, (void **)&ds);
    }
    if (SUCCEEDED(hr)) {
        hr = ID2D1Device_CreateDeviceContext(d2d, D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc);
    }
    if (SUCCEEDED(hr)) {
        hr = ID2D1DeviceContext_CreateBitmapFromDxgiSurface(dc, ds, &bp, &bmp);
    }
    if (bmp) {
        UREL(bmp);
    }
    if (dc) {
        UREL(dc);
    }
    if (ds) {
        IDXGISurface_Release(ds);
    }
    if (tex) {
        ID3D11Texture2D_Release(tex);
    }
    return SUCCEEDED(hr);
}
/* the current device is removed and XAML has not handed over a new one yet */
/* the real reason: wxrsys answers S_OK to everyone else until the GPU is back (WxrDx_RealRemovedReason) */
BOOL dc_dev_lost(void)
{
    typedef HRESULT(WINAPI * PRR)(void *);
    static PRR rr;
    static LONG looked;
    DcDev *c = dc_dev();
    if (!c || !c->d3d) {
        return FALSE;
    }
    if (!InterlockedExchange(&looked, 1)) {
        rr = (PRR)GetProcAddress(GetModuleHandleW(L"wxrsys.dll"), "WxrDx_RealRemovedReason");
    }
    return (rr ? rr(c->d3d) : ID3D11Device_GetDeviceRemovedReason(c->d3d)) != S_OK;
}
/* dc_dev_lost for every frame: the removed reason is a kernel call (D3DKMT through gdi32), a large part of a frame's CPU time. A healthy
   answer is kept for 250 ms; the loss itself is still noticed by the error paths, which ask dc_dev_lost directly */
BOOL dc_dev_lost_cached(void)
{
    static volatile LONG ok_until;
    LONG now = (LONG)GetTickCount();
    if (ok_until && now - ok_until < 0) {
        return FALSE;
    }
    if (dc_dev_lost()) {
        ok_until = 0;
        return TRUE;
    }
    ok_until = now + 250;
    if (!ok_until) {
        ok_until = 1;
    }
    return FALSE;
}
/* ... and a hardware device can be made again (wxrsys WxrDx_GpuReady): only then is the loss reported to XAML (BeginDraw). Before that its
   recovery fails (Win7 lists no adapter while the GPU is disabled) and XAML stops rendering for good, so drawing on the dead device
   meanwhile "succeeds" (nothing reaches the screen) */
BOOL dc_dev_loss_reportable(void)
{
    typedef BOOL(WINAPI * PGR)(void);
    static PGR gr;
    static LONG looked;
    if (!dc_dev_lost_cached()) {
        return FALSE;
    }
    if (!InterlockedExchange(&looked, 1)) {
        gr = (PGR)GetProcAddress(GetModuleHandleW(L"wxrsys.dll"), "WxrDx_GpuReady");
    }
    return !gr || gr();
}
BOOL dc_dev_recover(IUnknown *d2d_hint)
{
    typedef HRESULT(WINAPI * PGA)(int, REFIID, void **);
    static PGA at;
    ID2D1Device *hint = NULL;
    DcDev *c, *n = NULL;
    ID3D11Device *pick = NULL;
    HRESULT why;
    int i;
    BOOL moved = FALSE;
    if (!(c = dc_dev()) || !c->d3d || (why = ID3D11Device_GetDeviceRemovedReason(c->d3d)) == S_OK) {
        return FALSE;
    }
    if (!at) {
        at = (PGA)GetProcAddress(GetModuleHandleW(L"wxrsys.dll"), "WxrDx_GetDeviceAt");
    }
    if (d2d_hint) {
        IUnknown_QueryInterface(d2d_hint, &IID_ID2D1Device, (void **)&hint);
    }
    AcquireSRWLockExclusive(&g_recover_lock);
    /* another thread moved first */
    if (dc_dev() != c) {
        moved = TRUE;
        goto done;
    }
    for (i = 0; at && i < 8 && !pick; i++) {
        ID3D11Device *d = NULL;
        if (FAILED(at(i, &IID_ID3D11Device, (void **)&d)) || !d) {
            continue;
        }
        if (hint && d != c->d3d && ID3D11Device_GetDeviceRemovedReason(d) == S_OK && dev_pairs(d, hint)) {
            pick = d;
        } else {
            ID3D11Device_Release(d);
        }
    }
    if (!pick) {
        static LONG nl;
        if (InterlockedIncrement(&nl) <= 5) {
            comp_log("device %p removed (0x%08lX): no replacement yet\n", (void *)c->d3d, (unsigned long)why);
        }
        goto done;
    }
    if (!(n = (DcDev *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *n))) {
        ID3D11Device_Release(pick);
        goto done;
    }
    n->d3d = pick;
    n->given = c->given;
    n->gen = c->gen + 1;
    n->f1 = c->f1;
    if (n->f1) {
        ID2D1Factory1_AddRef(n->f1);
    }
    {
        HRESULT hr = ID3D11Device_QueryInterface(pick, &IID_IDXGIDevice, (void **)&n->dxgi);
        IDXGIAdapter *ad = NULL;
        if (SUCCEEDED(hr)) {
            hr = n->f1 ? ID2D1Factory1_CreateDevice(n->f1, n->dxgi, &n->d2d) : E_FAIL;
        }
        if (SUCCEEDED(hr) && SUCCEEDED(IDXGIDevice_GetAdapter(n->dxgi, &ad))) {
            IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory2, (void **)&n->dxf);
            IDXGIAdapter_Release(ad);
        }
        comp_log("device %p removed (0x%08lX): moved to %p (pairs with XAML's new D2D device), D2D device %p on the "
                 "same factory -> 0x%08lX, generation %ld\n",
                 (void *)c->d3d, (unsigned long)why, (void *)pick, (void *)n->d2d, (unsigned long)hr, n->gen);
        if (FAILED(hr) || !n->d2d) {
            goto done;
        }
    }
    InterlockedExchangePointer((void *volatile *)&g_cur, n);
    n = NULL;
    moved = TRUE;
done:
    ReleaseSRWLockExclusive(&g_recover_lock);
    if (n) {
        if (n->d2d) {
            UREL(n->d2d);
        }
        if (n->dxgi) {
            IDXGIDevice_Release(n->dxgi);
        }
        if (n->dxf) {
            IDXGIFactory2_Release(n->dxf);
        }
        if (n->f1) {
            ID2D1Factory1_Release(n->f1);
        }
        if (n->d3d) {
            ID3D11Device_Release(n->d3d);
        }
        HeapFree(GetProcessHeap(), 0, n);
    }
    if (hint) {
        UREL(hint);
    }
    return moved;
}
/* The rendering device's own lock (ID3D10Multithread::Enter/Leave; wxrsys switches on multithread protection for every device that is not
   single-threaded). A frame (D2D draw + Present) runs on the UI thread, often on a client's device: WinUI 3's lifted compositor (dwmcorei)
   renders on that same device from its own thread, and the two interleaved on one immediate context - NVIDIA's driver crashed tearing down
   a context state (Notepad 11, ~3 s after start). Holding the lock for the whole frame makes the other thread's D3D calls wait; D2D restores
   the context state it swapped in, so that thread finds its state as it left it. Taken after g_dc_lock, never before (lock order). */
void dc_dev_lock(int on)
{
    static void *mt;
    static LONG looked;
    if (!InterlockedCompareExchange(&looked, 1, 0)) {
        /* ID3D10Multithread */
        static const GUID iid_mt = {0x9B7E4E00, 0x342C, 0x4106, {0xA1, 0x9F, 0x4F, 0x27, 0x04, 0xF6, 0x89, 0xF0}};
        DcDev *d = dc_dev();
        void *m = NULL;
        /* only alongside the lifted compositor (WinUI 3). With UWP XAML (Calculator) XAML's render thread holds the device lock inside D2D
           while it calls into dcomp (g_dc_lock): a frame lock there deadlocked the UI thread against it. */
        if (!GetModuleHandleW(L"dwmcorei.dll")) {
            d = NULL;
        }
        if (d && d->d3d && SUCCEEDED(ID3D11Device_QueryInterface(d->d3d, &iid_mt, &m)) && m) {
            /* only when protected */
            if (d3d_mt_GetMultithreadProtected(m)) {
                mt = m;
            } else {
                wxr_Release(m);
            }
        }
        comp_log("frame lock: %s\n", mt ? "device lock held across each frame"
                                        : "none (not a WinUI 3 process, or the device is not multithread-protected)");
        InterlockedExchange(&looked, 2);
    }
    while (looked != 2) {
        Sleep(0);
    }
    if (mt) {
        if (on) {
            d3d_mt_Enter(mt);
        } else {
            d3d_mt_Leave(mt);
        }
    }
}
HRESULT dc_set_rendering_device(IUnknown *u)
{
    IDXGIDevice *dx = NULL;
    ID3D11Device *d3d = NULL;
    ID2D1Device *d2 = NULL;
    HRESULT hr;
    if (!u) {
        return E_POINTER;
    }
    /* first device wins (XAML's own), until it is removed: then its replacement */
    if (g_dev.d2d) {
        dc_dev_recover(u);
        return S_FALSE;
    }
    ID3D11Device_QueryInterface((ID3D11Device *)u, &IID_ID3D11Device, (void **)&d3d);
    if (d3d) {
        hr = ID3D11Device_QueryInterface(d3d, &IID_IDXGIDevice, (void **)&dx);
    } else {
        hr = IUnknown_QueryInterface(u, &IID_IDXGIDevice, (void **)&dx);
    }
    if ((FAILED(hr) || !dx) && SUCCEEDED(IUnknown_QueryInterface(u, &IID_ID2D1Device, (void **)&d2))) {
        /* XAML 19041 hands CreateSurfaceFactory its ID2D1Device: draw with that device (Win10 d2d1, the same one XAML's text uses). Its D3D device is
           not reachable through public API; wxrsys recorded XAML's D3D11CreateDevice (WxrDx_GetDevice). */
        typedef HRESULT(WINAPI * PGD)(REFIID, void **);
        PGD gd = (PGD)GetProcAddress(GetModuleHandleW(L"wxrsys.dll"), "WxrDx_GetDevice");
        ID2D1Factory *fac = NULL;
        IDXGIAdapter *ad = NULL;
        if (!gd || FAILED(gd(&IID_ID3D11Device, (void **)&d3d)) || !d3d ||
            FAILED(ID3D11Device_QueryInterface(d3d, &IID_IDXGIDevice, (void **)&dx))) {
            comp_log("rendering device is an ID2D1Device but XAML's D3D device is unknown: defaults\n");
            if (d3d) {
                ID3D11Device_Release(d3d);
            }
            wxr_Release(d2);
            return E_NOINTERFACE;
        }
        g_dev.given = TRUE;
        g_dev.d2d = d2;
        g_dev.d3d = d3d;
        g_dev.dxgi = dx;
        d2d_resource_GetFactory(d2, &fac);
        if (fac) {
            ID2D1Factory_QueryInterface(fac, &IID_ID2D1Factory1, (void **)&g_dev.f1);
            ID2D1Factory_Release(fac);
        }
        if (SUCCEEDED(IDXGIDevice_GetAdapter(dx, &ad))) {
            IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory2, (void **)&g_dev.dxf);
            IDXGIAdapter_Release(ad);
        }
        comp_log("dcomp devices from XAML's ID2D1Device: d3d=%p d2d=%p f1=%p dxgiFactory2=%p\n", (void *)d3d,
                 (void *)d2, (void *)g_dev.f1, (void *)g_dev.dxf);
        return S_OK;
    }
    if (FAILED(hr) || !dx) {
        return E_NOINTERFACE;
    }
    g_dev.given = TRUE;
    if (!d3d) {
        IDXGIDevice_QueryInterface(dx, &IID_ID3D11Device, (void **)&d3d);
    }
    dev_from_dxgi(dx, d3d);
    IDXGIDevice_Release(dx);
    if (d3d) {
        ID3D11Device_Release(d3d);
    }
    return g_dev.d2d ? S_OK : E_FAIL;
}
/* Client devices: a dcomp device created with a D3D device other than the primary one (WinUI 3's lifted compositor, dwmcorei, renders on
   its own hardware device). Its surfaces stay on the primary device (the renderer composes them there) but are created SHARED, and
   BeginDraw(ID3D11Texture2D) hands out the texture opened on the client's device: D2D on that device refuses a texture of another device
   (D2DERR_UNSUPPORTED_OPERATION, the content stayed black). Keyed by the compositor object; the device reference is kept. */
static struct {
    CObj *comp;
    ID3D11Device *d3d;
} g_cdev[16];
static LONG g_ncdev;
void dc_note_client_device(CObj *comp, IUnknown *u)
{
    ID3D11Device *d3d = NULL;
    IDXGIDevice *dx = NULL;
    DcDev *d = dc_dev();
    LONG k;
    if (!comp || !u || !d || !d->d3d) {
        return;
    }
    if (FAILED(IUnknown_QueryInterface(u, &IID_ID3D11Device, (void **)&d3d)) || !d3d) {
        if (SUCCEEDED(IUnknown_QueryInterface(u, &IID_IDXGIDevice, (void **)&dx)) && dx) {
            IDXGIDevice_QueryInterface(dx, &IID_ID3D11Device, (void **)&d3d);
            IDXGIDevice_Release(dx);
        }
    }
    if (!d3d) {
        return;
    }
    if (d3d == d->d3d) {
        ID3D11Device_Release(d3d);
        return;
    }
    k = InterlockedIncrement(&g_ncdev) - 1;
    if (k >= 16) {
        InterlockedDecrement(&g_ncdev);
        ID3D11Device_Release(d3d);
        return;
    }
    g_cdev[k].d3d = d3d;
    g_cdev[k].comp = comp;
    comp_log("client device: compositor %p renders on D3D device %p (primary %p): its surfaces are shared to it\n",
             (void *)comp, (void *)d3d, (void *)d->d3d);
}
ID3D11Device *dc_client_device(CObj *comp)
{
    LONG k, n = g_ncdev;
    if (n > 16) {
        n = 16;
    }
    for (k = 0; k < n; k++) {
        if (g_cdev[k].comp == comp) {
            return g_cdev[k].d3d;
        }
    }
    return NULL;
}
ID2D1Factory *comp_d2d_factory(void)
{
    DcDev *d = dc_dev();
    return d ? (ID2D1Factory *)d->f1 : NULL;
}
