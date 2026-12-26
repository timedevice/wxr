/* wxrdx.inc - D3D 11.2/11.3 and DXGI 1.3 on Win7 (D3D 11.1 + Platform Update). Win10 d2d1 needs ID3D11Device3 and
   GetImmediateContext3. Tear-offs forward every slot Win7 has to the real object through asm thunks and emulate only
   the newer slots. The QueryInterface of the real DXGI device, D3D11 device and context is hooked, so asking any of
   them for a newer interface returns a tear-off. Slot numbers from mingw's d3d11_3.h. */
static const GUID IID_D3D11Device1_ = {0xa04bfb29, 0x08ef, 0x43d6, {0xa4, 0x9c, 0xa9, 0xbd, 0xbd, 0xcb, 0xe6, 0x86}};
static const GUID IID_D3D11Device2_ = {0x9d06dffa, 0xd1e5, 0x4d07, {0x83, 0xa8, 0x1b, 0xb1, 0x23, 0xf2, 0xf8, 0x41}};
static const GUID IID_D3D11Device3_ = {0xa05c8c37, 0xd2c6, 0x4732, {0xb3, 0xa0, 0x9c, 0xe0, 0xb0, 0xdc, 0x9a, 0xe6}};
static const GUID IID_D3D11Device_ = {0xdb6f6ddb, 0xac77, 0x4e88, {0x82, 0x53, 0x81, 0x9d, 0xf9, 0xbb, 0xf1, 0x40}};
static const GUID IID_D3D11Ctx1_ = {0xbb2c6faa, 0xb5fb, 0x4082, {0x8e, 0x6b, 0x38, 0x8b, 0x8c, 0xfa, 0x90, 0xe1}};
static const GUID IID_D3D11Ctx2_ = {0x420d5b32, 0xb90c, 0x4da4, {0xbe, 0xf0, 0x35, 0x9f, 0x6a, 0x24, 0xa8, 0x3a}};
static const GUID IID_D3D11Ctx3_ = {0xb4e3c01d, 0xe79e, 0x4637, {0x91, 0xb2, 0x51, 0x0e, 0x9f, 0x4c, 0x9b, 0x8f}};
static const GUID IID_DXGIDevice_ = {0x54ec77fa, 0x1377, 0x44e6, {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}};
static const GUID IID_DXGIDevice1_ = {0x77db970f, 0x6276, 0x48ba, {0xba, 0x28, 0x07, 0x01, 0x43, 0xb4, 0x39, 0x2c}};
static const GUID IID_DXGIDevice2_ = {0x05008617, 0xfbfd, 0x4051, {0xa7, 0x90, 0x14, 0x48, 0x84, 0xb4, 0xf6, 0xa9}};
static const GUID IID_DXGIDevice3_ = {0x6007896c, 0x3244, 0x4afd, {0xbf, 0x18, 0xa6, 0xd3, 0xbe, 0xda, 0x50, 0x23}};

/* dxfwd_<k>: this = ((DxT *)this)->real; jmp real->vtbl[k] */
__asm__(".text\n.altmacro\n"
        ".macro DXFWD n\n.p2align 4\ndxfwd_\\n:\n  movq 8(%rcx), %rcx\n  movq (%rcx), %rax\n  jmp "
        "*(8*\\n)(%rax)\n.endm\n"
        ".macro DXENT n\n  .quad dxfwd_\\n\n.endm\n"
        ".set dxi, 0\n.rept 147\n  DXFWD %dxi\n  .set dxi, dxi+1\n.endr\n"
        ".section .rdata,\"dr\"\n.p2align 3\n.globl dxfwd_tab\ndxfwd_tab:\n.set dxi, 0\n.rept 147\n  DXENT %dxi\n  "
        ".set dxi, dxi+1\n.endr\n"
        ".noaltmacro\n.text\n");
extern const void *const dxfwd_tab[147];
static void dx_guard_warp_escape(void *obj);

/* real must stay at +8 (the thunks read it) */
typedef struct DxT {
    const void *const *vt;
    void *real;
    LONG ref;
} DxT;
typedef HRESULT(WINAPI *PQI_)(void *, REFIID, void **);
static PQI_ g_qi_dxgi, g_qi_dev, g_qi_ctx; /* the original QueryInterface of each shared vtable */
static const void *g_devt_vt[69], *g_ctxt_vt[149], *g_dxgt_vt[18];

/* D3D11 / DXGI / DWrite methods called by slot (see wxr_com.h). The layer cannot include d3d11.h: it exports
   D3D11CreateDevice and CreateDXGIFactory1/2 with its own prototypes. */

/* ID3D11Device (d3d11.h), ID3D11Device1 (d3d11_1.h) */
WXR_INLINE HRESULT d3d_dev_CreateBuffer(void *dev, const void *desc, const void *init, void **buf)
{
    return WXR_SLOT(dev, 3, HRESULT(WINAPI *)(void *, const void *, const void *, void **))(dev, desc, init, buf);
}
WXR_INLINE HRESULT d3d_dev_CreateTexture2D(void *dev, const void *desc, const void *init, void **tex)
{
    return WXR_SLOT(dev, 5, HRESULT(WINAPI *)(void *, const void *, const void *, void **))(dev, desc, init, tex);
}
WXR_INLINE HRESULT d3d_dev_CreateTexture3D(void *dev, const void *desc, const void *init, void **tex)
{
    return WXR_SLOT(dev, 6, HRESULT(WINAPI *)(void *, const void *, const void *, void **))(dev, desc, init, tex);
}
WXR_INLINE HRESULT d3d_dev_CreateShaderResourceView(void *dev, void *res, const void *desc, void **view)
{
    return WXR_SLOT(dev, 7, HRESULT(WINAPI *)(void *, void *, const void *, void **))(dev, res, desc, view);
}
WXR_INLINE HRESULT d3d_dev_CreateUnorderedAccessView(void *dev, void *res, const void *desc, void **view)
{
    return WXR_SLOT(dev, 8, HRESULT(WINAPI *)(void *, void *, const void *, void **))(dev, res, desc, view);
}
WXR_INLINE HRESULT d3d_dev_CreateRenderTargetView(void *dev, void *res, const void *desc, void **view)
{
    return WXR_SLOT(dev, 9, HRESULT(WINAPI *)(void *, void *, const void *, void **))(dev, res, desc, view);
}
WXR_INLINE HRESULT d3d_dev_CreateQuery(void *dev, const void *desc, void **query)
{
    return WXR_SLOT(dev, 24, HRESULT(WINAPI *)(void *, const void *, void **))(dev, desc, query);
}
WXR_INLINE HRESULT d3d_dev_OpenSharedResource(void *dev, HANDLE h, REFIID iid, void **res)
{
    return WXR_SLOT(dev, 28, HRESULT(WINAPI *)(void *, HANDLE, REFIID, void **))(dev, h, iid, res);
}
WXR_INLINE HRESULT d3d_dev_CheckMultisampleQualityLevels(void *dev, UINT fmt, UINT count, UINT *levels)
{
    return WXR_SLOT(dev, 30, HRESULT(WINAPI *)(void *, UINT, UINT, UINT *))(dev, fmt, count, levels);
}
WXR_INLINE HRESULT d3d_dev_CheckFeatureSupport(void *dev, UINT feature, void *data, UINT size)
{
    return WXR_SLOT(dev, 33, HRESULT(WINAPI *)(void *, UINT, void *, UINT))(dev, feature, data, size);
}
WXR_INLINE UINT d3d_dev_GetCreationFlags(void *dev)
{
    return WXR_SLOT(dev, 38, UINT(WINAPI *)(void *))(dev);
}
WXR_INLINE HRESULT d3d_dev_GetDeviceRemovedReason(void *dev)
{
    return WXR_SLOT(dev, 39, HRESULT(WINAPI *)(void *))(dev);
}
WXR_INLINE void d3d_dev_GetImmediateContext(void *dev, void **ctx)
{
    WXR_SLOT(dev, 40, void(WINAPI *)(void *, void **))(dev, ctx);
}
WXR_INLINE HRESULT d3d_dev1_CreateRasterizerState1(void *dev, const void *desc, void **state)
{
    return WXR_SLOT(dev, 46, HRESULT(WINAPI *)(void *, const void *, void **))(dev, desc, state);
}
WXR_INLINE HRESULT d3d_dev1_CreateDeviceContextState(void *dev, UINT flags, const void *levels, UINT n, UINT sdk,
                                                     const GUID *emulated, void *chosen, void **state)
{
    return WXR_SLOT(dev, 47, HRESULT(WINAPI *)(void *, UINT, const void *, UINT, UINT, const GUID *, void *, void **))(
            dev, flags, levels, n, sdk, emulated, chosen, state);
}

/* ID3D11DeviceChild (views, resources, contexts) and ID3D11View, ID3D11RenderTargetView, ID3D11Texture2D */
WXR_INLINE void d3d_child_GetDevice(void *child, void **dev)
{
    WXR_SLOT(child, 3, void(WINAPI *)(void *, void **))(child, dev);
}
WXR_INLINE void d3d_view_GetResource(void *view, void **res)
{
    WXR_SLOT(view, 7, void(WINAPI *)(void *, void **))(view, res);
}
WXR_INLINE void d3d_rtv_GetDesc(void *rtv, void *desc)
{
    WXR_SLOT(rtv, 8, void(WINAPI *)(void *, void *))(rtv, desc);
}
WXR_INLINE void d3d_tex2d_GetDesc(void *tex, void *desc)
{
    WXR_SLOT(tex, 10, void(WINAPI *)(void *, void *))(tex, desc);
}

/* ID3D11DeviceContext (d3d11.h), ID3D11DeviceContext1 (d3d11_1.h) */
WXR_INLINE HRESULT d3d_ctx_Map(void *ctx, void *res, UINT sub, UINT type, UINT flags, void *mapped)
{
    return WXR_SLOT(ctx, 14, HRESULT(WINAPI *)(void *, void *, UINT, UINT, UINT, void *))(ctx, res, sub, type, flags,
                                                                                          mapped);
}
WXR_INLINE void d3d_ctx_End(void *ctx, void *async)
{
    WXR_SLOT(ctx, 28, void(WINAPI *)(void *, void *))(ctx, async);
}
WXR_INLINE HRESULT d3d_ctx_GetData(void *ctx, void *async, void *data, UINT size, UINT flags)
{
    return WXR_SLOT(ctx, 29, HRESULT(WINAPI *)(void *, void *, void *, UINT, UINT))(ctx, async, data, size, flags);
}
WXR_INLINE void d3d_ctx_CopySubresourceRegion(void *ctx, void *dst, UINT dst_sub, UINT x, UINT y, UINT z, void *src,
                                              UINT src_sub, const void *box)
{
    WXR_SLOT(ctx, 46, void(WINAPI *)(void *, void *, UINT, UINT, UINT, UINT, void *, UINT, const void *))(
            ctx, dst, dst_sub, x, y, z, src, src_sub, box);
}
WXR_INLINE void d3d_ctx_UpdateSubresource(void *ctx, void *dst, UINT sub, const void *box, const void *src,
                                          UINT row_pitch, UINT depth_pitch)
{
    WXR_SLOT(ctx, 48, void(WINAPI *)(void *, void *, UINT, const void *, const void *, UINT, UINT))(
            ctx, dst, sub, box, src, row_pitch, depth_pitch);
}
WXR_INLINE void d3d_ctx_ClearRenderTargetView(void *ctx, void *rtv, const float *color)
{
    WXR_SLOT(ctx, 50, void(WINAPI *)(void *, void *, const float *))(ctx, rtv, color);
}
WXR_INLINE void d3d_ctx_ClearUnorderedAccessViewFloat(void *ctx, void *uav, const float *values)
{
    WXR_SLOT(ctx, 52, void(WINAPI *)(void *, void *, const float *))(ctx, uav, values);
}
WXR_INLINE void d3d_ctx_Flush(void *ctx)
{
    WXR_SLOT(ctx, 111, void(WINAPI *)(void *))(ctx);
}
WXR_INLINE void d3d_ctx1_CopySubresourceRegion1(void *ctx, void *dst, UINT dst_sub, UINT x, UINT y, UINT z, void *src,
                                                UINT src_sub, const UINT *box, UINT flags)
{
    WXR_SLOT(ctx, 115, void(WINAPI *)(void *, void *, UINT, UINT, UINT, UINT, void *, UINT, const UINT *, UINT))(
            ctx, dst, dst_sub, x, y, z, src, src_sub, box, flags);
}
WXR_INLINE void d3d_ctx1_SwapDeviceContextState(void *ctx, void *state, void **previous)
{
    WXR_SLOT(ctx, 131, void(WINAPI *)(void *, void *, void **))(ctx, state, previous);
}
WXR_INLINE void d3d_ctx1_ClearView(void *ctx, void *view, const float *color, const RECT *rects, UINT n)
{
    WXR_SLOT(ctx, 132, void(WINAPI *)(void *, void *, const float *, const RECT *, UINT))(ctx, view, color, rects, n);
}

/* ID3D10Multithread (d3d10.h) */
WXR_INLINE BOOL d3d_mt_SetMultithreadProtected(void *mt, BOOL on)
{
    return WXR_SLOT(mt, 5, BOOL(WINAPI *)(void *, BOOL))(mt, on);
}

/* DXGI (dxgi.h, dxgi1_2.h): IDXGIDevice, IDXGIResource, IDXGIAdapter1, IDXGIFactory/1/2, IDXGISwapChain */
WXR_INLINE HRESULT dxgi_dev_GetAdapter(void *dev, void **adapter)
{
    return WXR_SLOT(dev, 7, HRESULT(WINAPI *)(void *, void **))(dev, adapter);
}
WXR_INLINE HRESULT dxgi_res_GetSharedHandle(void *res, HANDLE *h)
{
    return WXR_SLOT(res, 8, HRESULT(WINAPI *)(void *, HANDLE *))(res, h);
}
WXR_INLINE HRESULT dxgi_adapter1_GetDesc1(void *adapter, void *desc)
{
    return WXR_SLOT(adapter, 10, HRESULT(WINAPI *)(void *, void *))(adapter, desc);
}
WXR_INLINE HRESULT dxgi_fac_EnumAdapters(void *fac, UINT i, void **adapter)
{
    return WXR_SLOT(fac, 7, HRESULT(WINAPI *)(void *, UINT, void **))(fac, i, adapter);
}
WXR_INLINE HRESULT dxgi_fac1_EnumAdapters1(void *fac, UINT i, void **adapter)
{
    return WXR_SLOT(fac, 12, HRESULT(WINAPI *)(void *, UINT, void **))(fac, i, adapter);
}
WXR_INLINE HRESULT dxgi_fac2_CreateSwapChainForHwnd(void *fac, void *dev, HWND hwnd, const UINT *desc,
                                                    const void *fullscreen, void *output, void **sc)
{
    return WXR_SLOT(fac, 15, HRESULT(WINAPI *)(void *, void *, HWND, const UINT *, const void *, void *, void **))(
            fac, dev, hwnd, desc, fullscreen, output, sc);
}
WXR_INLINE HRESULT dxgi_fac2_CreateSwapChainForComposition(void *fac, void *dev, const UINT *desc, void *output,
                                                           void **sc)
{
    return WXR_SLOT(fac, 24, HRESULT(WINAPI *)(void *, void *, const UINT *, void *, void **))(fac, dev, desc, output,
                                                                                               sc);
}
WXR_INLINE HRESULT dxgi_sc_ResizeBuffers(void *sc, UINT n, UINT w, UINT h, UINT fmt, UINT flags)
{
    return WXR_SLOT(sc, 13, HRESULT(WINAPI *)(void *, UINT, UINT, UINT, UINT, UINT))(sc, n, w, h, fmt, flags);
}

/* IDWriteFactory (dwrite.h) */
WXR_INLINE HRESULT dwrite_fac_GetSystemFontCollection(void *fac, void **collection, BOOL check_for_updates)
{
    return WXR_SLOT(fac, 3, HRESULT(WINAPI *)(void *, void **, BOOL))(fac, collection, check_for_updates);
}

static ULONG dx_release_real(void *o)
{
    return wxr_Release(o);
}
static void dx_log(const char *what)
{
    static volatile LONG n;
    if (InterlockedIncrement(&n) <= 40) {
        slog("[dx] %s", what);
    }
}
/* One tear-off per real object: d2d1 compares device pointers, so every upgrade of the same object must return the
   same pointer. */
static struct {
    void *real;
    DxT *t;
} g_dxcache[16];
static CRITICAL_SECTION g_dxcs;
static LONG g_dxcs_init;
static void dx_lock(int on)
{
    if (!g_dxcs_init) {
        if (!InterlockedCompareExchange(&g_dxcs_init, 1, 0)) {
            InitializeCriticalSection(&g_dxcs);
            g_dxcs_init = 2;
        }
        while (g_dxcs_init != 2) {
            Sleep(0);
        }
    }
    if (on) {
        EnterCriticalSection(&g_dxcs);
    } else {
        LeaveCriticalSection(&g_dxcs);
    }
}
static HRESULT dx_new(const void *const *vt, void *real, void **o, const char *what)
{
    DxT *t;
    int i, fr = -1;
    dx_lock(1);
    for (i = 0; i < 16; i++) {
        if (g_dxcache[i].real == real && g_dxcache[i].t->vt == vt) {
            t = g_dxcache[i].t;
            InterlockedIncrement(&t->ref);
            dx_lock(0);
            dx_release_real(real);
            *o = t;
            return S_OK;
        }
        if (!g_dxcache[i].real && fr < 0) {
            fr = i;
        }
    }
    t = (DxT *)HeapAlloc(GetProcessHeap(), 0, sizeof *t);
    if (!t) {
        dx_lock(0);
        dx_release_real(real);
        return E_OUTOFMEMORY;
    }
    t->vt = vt;
    t->real = real;
    t->ref = 1;
    if (fr >= 0) {
        g_dxcache[fr].real = real;
        g_dxcache[fr].t = t;
    }
    dx_lock(0);
    *o = t;
    dx_log(what);
    return S_OK;
}
static void dx_uncache(DxT *t)
{
    int i;
    dx_lock(1);
    for (i = 0; i < 16; i++) {
        if (g_dxcache[i].t == t) {
            g_dxcache[i].real = NULL;
            g_dxcache[i].t = NULL;
        }
    }
    dx_lock(0);
}
static HRESULT dx_upgrade_dev(void *dev, void **o);
static HRESULT dx_upgrade_ctx(void *ctx, void **o);
static HRESULT dx_upgrade_dxgi(void *dxgi, void **o);
static const GUID IID_DXGIPriv26_; /* defined with the probe below */
static HRESULT dx_probe26(void *dev, void **o);
static int dx_caller_is_system(void *ra);

/* ---- tear-off IUnknown ---- */
static ULONG WINAPI dxt_ar(DxT *t)
{
    return (ULONG)InterlockedIncrement(&t->ref);
}
static ULONG WINAPI dxt_rl(DxT *t)
{
    LONG n = InterlockedDecrement(&t->ref);
    if (!n) {
        dx_uncache(t);
        dx_release_real(t->real);
        HeapFree(GetProcessHeap(), 0, t);
    }
    return (ULONG)n;
}
static const GUID IID_D3D11Device4_ = {0x8992ab71, 0x02e6, 0x4b8d, {0xba, 0x48, 0xb0, 0x56, 0xdc, 0xda, 0x42, 0xc4}};
static const GUID IID_D3D11Device5_ = {0x8ffde202, 0xa0e7, 0x45df, {0x9e, 0x01, 0xe8, 0x37, 0x80, 0x1b, 0x5e, 0xa0}};
static const GUID IID_D3D11Ctx4_ = {0x917600da, 0xf58c, 0x4c33, {0x98, 0xd8, 0x3e, 0x15, 0xb3, 0x90, 0xfa, 0x24}};
/* Device5 / Context4 (fences): WinUI 3's dwmcorei requires both */
static int dx_is_dev123(REFIID r)
{
    return IsEqualGUID(r, &IID_D3D11Device1_) || IsEqualGUID(r, &IID_D3D11Device2_) ||
           IsEqualGUID(r, &IID_D3D11Device3_) || IsEqualGUID(r, &IID_D3D11Device4_) ||
           IsEqualGUID(r, &IID_D3D11Device5_);
}
static int dx_is_ctx123(REFIID r)
{
    return IsEqualGUID(r, &IID_D3D11Ctx1_) || IsEqualGUID(r, &IID_D3D11Ctx2_) || IsEqualGUID(r, &IID_D3D11Ctx3_) ||
           IsEqualGUID(r, &IID_D3D11Ctx4_);
}
/* logs failed QIs with their caller (first 40) */
static void dx_qimiss(const char *what, REFIID r, HRESULT hr, void *caller)
{
    static volatile LONG n;
    char g[48];
    WCHAR mp[MAX_PATH] = L"?";
    HMODULE cm = NULL;
    const WCHAR *b;
    if (InterlockedIncrement(&n) > 40) {
        return;
    }
    guid_str(r, g);
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)caller, &cm)) {
        GetModuleFileNameW(cm, mp, MAX_PATH);
    }
    b = wcsrchr(mp, L'\\');
    slog("[dx] %s QI %s -> 0x%08lX (caller %ls+0x%llx)", what, g, (unsigned long)hr, b ? b + 1 : mp,
         (unsigned long long)((BYTE *)caller - (BYTE *)cm));
}
static HRESULT WINAPI devt_qi(DxT *t, REFIID r, void **o)
{
    HRESULT hr;
    if (dx_is_dev123(r)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    if (IsEqualGUID(r, &IID_DXGIPriv26_)) {
        return dx_probe26(t->real, o);
    }
    if (IsEqualGUID(r, &IID_DXGIDevice2_) && !dx_caller_is_system(__builtin_return_address(0))) {
        void *dx = NULL;
        if (SUCCEEDED(wxr_QueryInterface(t->real, &IID_DXGIDevice_, &dx)) && dx) {
            hr = dx_upgrade_dxgi(dx, o);
            dx_release_real(dx);
            return hr;
        }
    }
    hr = wxr_QueryInterface(t->real, r, o);
    if (hr == E_NOINTERFACE && IsEqualGUID(r, &IID_DXGIDevice3_)) {
        void *dx = NULL;
        if (SUCCEEDED(wxr_QueryInterface(t->real, &IID_DXGIDevice_, &dx)) && dx) {
            hr = dx_upgrade_dxgi(dx, o);
            dx_release_real(dx);
            return hr;
        }
    }
    if (FAILED(hr)) {
        dx_qimiss("ID3D11Device3 tear-off", r, hr, __builtin_return_address(0));
    }
    return hr;
}
static HRESULT WINAPI ctxt_qi(DxT *t, REFIID r, void **o)
{
    if (dx_is_ctx123(r)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    return wxr_QueryInterface(t->real, r, o);
}
static HRESULT WINAPI dxgt_qi(DxT *t, REFIID r, void **o)
{
    if (IsEqualGUID(r, &IID_DXGIDevice3_) || IsEqualGUID(r, &IID_DXGIDevice2_)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    {
        HRESULT hr = wxr_QueryInterface(t->real, r, o);
        if (FAILED(hr)) {
            dx_qimiss("IDXGIDevice3 tear-off", r, hr, __builtin_return_address(0));
        }
        return hr;
    }
}

/* ---- ID3D11Device2/3 additions (slots 50..64) ---- */
static void WINAPI devt_get_ctx23(DxT *t, void **ctx)
{ /* GetImmediateContext2 / 3 */
    void *c = NULL;
    *ctx = NULL;
    d3d_dev_GetImmediateContext(t->real, &c);
    if (c) {
        dx_upgrade_ctx(c, ctx);
        dx_release_real(c);
    }
}
static HRESULT WINAPI devt_deferred23(DxT *t, UINT f, void **o)
{
    (void)t;
    (void)f;
    if (o) {
        *o = NULL;
    }
    dx_log("CreateDeferredContext2/3 refused");
    return E_NOTIMPL;
}
static void WINAPI devt_tiling(DxT *t, void *res, UINT *ntiles, void *mip, void *shape, UINT *nsub, UINT first,
                               void *sub)
{
    (void)t;
    (void)res;
    (void)mip;
    (void)shape;
    (void)first;
    (void)sub;
    if (ntiles) {
        *ntiles = 0;
    }
    if (nsub) {
        *nsub = 0;
    }
    dx_log("GetResourceTiling (no tiled resources)");
}
static HRESULT WINAPI devt_msaa1(DxT *t, UINT fmt, UINT count, UINT flags, UINT *levels)
{
    (void)flags;
    return d3d_dev_CheckMultisampleQualityLevels(t->real, fmt, count, levels);
}
/* The *1 descriptions extend the 11.0 ones at the end, so their prefix is the old description */
static HRESULT WINAPI devt_tex2d1(DxT *t, const void *d, const void *init, void **o)
{
    dx_log("CreateTexture2D1 -> CreateTexture2D");
    return d3d_dev_CreateTexture2D(t->real, d, init, o);
}
static HRESULT WINAPI devt_tex3d1(DxT *t, const void *d, const void *init, void **o)
{
    dx_log("CreateTexture3D1 -> CreateTexture3D");
    return d3d_dev_CreateTexture3D(t->real, d, init, o);
}
static HRESULT WINAPI devt_rs2(DxT *t, const void *d, void **o)
{
    return d3d_dev1_CreateRasterizerState1(t->real, d, o);
}
static HRESULT WINAPI devt_srv1(DxT *t, void *res, const void *d, void **o)
{
    return d3d_dev_CreateShaderResourceView(t->real, res, d, o);
}
static HRESULT WINAPI devt_uav1(DxT *t, void *res, const void *d, void **o)
{
    return d3d_dev_CreateUnorderedAccessView(t->real, res, d, o);
}
static HRESULT WINAPI devt_rtv1(DxT *t, void *res, const void *d, void **o)
{
    return d3d_dev_CreateRenderTargetView(t->real, res, d, o);
}
static HRESULT WINAPI devt_query1(DxT *t, const void *d, void **o)
{
    return d3d_dev_CreateQuery(t->real, d, o);
}
static void dx_hook_clearview_state(void *dev, void *state);
static void dx_hook_clearview_ctx(void *ctx);
/* slot 47 CreateDeviceContextState: d2d1 asks to emulate ID3D11Device3; Win7 knows up to Device1 */
static HRESULT WINAPI devt_ctxstate(DxT *t, UINT flags, const void *levels, UINT n, UINT sdk, REFIID iid, void *chosen,
                                    void **state)
{
    const GUID *use =
            (IsEqualGUID(iid, &IID_D3D11Device2_) || IsEqualGUID(iid, &IID_D3D11Device3_)) ? &IID_D3D11Device1_ : iid;
    /* SINGLETHREADED (1) is only valid on a single-threaded device; WinUI 3's dwmcorei asks for it on XAML's shared
       device */
    if ((flags & 1) && !(d3d_dev_GetCreationFlags(t->real) & 1)) {
        flags &= ~1u;
    }
    {
        HRESULT hr = d3d_dev1_CreateDeviceContextState(t->real, flags, levels, n, sdk, use, chosen, state);
        if (SUCCEEDED(hr) && state && *state) {
            dx_hook_clearview_state(t->real, *state);
        }
        return hr;
    }
}
static HRESULT WINAPI devt_feature(DxT *t, UINT feat, void *data, UINT size)
{
    HRESULT hr;
    /* Features 10+ (Win8+) are answered "nothing supported": Win7's d3d11 crashed in the driver on them instead of
       failing */
    if (feat >= 10 && data && size <= 256) {
        static LONG n;
        memset(data, 0, size);
        if (InterlockedIncrement(&n) <= 8) {
            char b[64];
            _snprintf(b, sizeof b, "CheckFeatureSupport(%u) -> zeros", feat);
            dx_log(b);
        }
        return S_OK;
    }
    hr = d3d_dev_CheckFeatureSupport(t->real, feat, data, size);
    /* D3D11_OPTIONS: clear the constant-buffer and no-overwrite items Win7 reports for WDDM 1.1; with them set,
       Win10 D2D's effects rendered transparent */
    if (feat == 5 && SUCCEEDED(hr) && data && size >= 14 * 4) {
        BOOL *o = (BOOL *)data;
        static LONG nl;
        if (InterlockedIncrement(&nl) <= 2) {
            slog("[dx] D3D11_OPTIONS from Win7: logicop %d uavforced %d discard %d updcopyflags %d clearview %d "
                 "copyoverlap %d cbpartial %d cboffset %d mapnooverwriteCB %d mapnooverwriteSRV %d msaa1 %d sad4 %d "
                 "dbl %d sharing %d",
                 o[0], o[1], o[2], o[3], o[4], o[5], o[6], o[7], o[8], o[9], o[10], o[11], o[12], o[13]);
        }
        o[6] = o[7] = o[8] = o[9] = FALSE;
    }
    if (hr == E_INVALIDARG && feat >= 10 && data && size <= 256) {
        char b[64];
        memset(data, 0, size);
        _snprintf(b, sizeof b, "CheckFeatureSupport(%u) -> zeros", feat);
        dx_log(b);
        hr = S_OK;
    }
    return hr;
}
static void WINAPI devt_wsub(DxT *t)
{
    (void)t;
    dx_log("WriteToSubresource ignored");
}
static void WINAPI devt_rsub(DxT *t)
{
    (void)t;
    dx_log("ReadFromSubresource ignored");
}
/* log failures on the creation and map paths */
static volatile LONG g_dxfail;
#define DXFAIL(fmt, ...)                           \
    do {                                           \
        if (InterlockedIncrement(&g_dxfail) <= 60) \
            slog("[dx] FAILED " fmt, __VA_ARGS__); \
    } while (0)
typedef struct {
    UINT w, h, mips, arr, fmt, sc, sq, usage, bind, cpu, misc;
} TexDesc_;
typedef struct {
    UINT size, usage, bind, cpu, misc, stride;
} BufDesc_;
static HRESULT WINAPI devt_buffer(DxT *t, const BufDesc_ *d, const void *init, void **o)
{
    HRESULT hr = d3d_dev_CreateBuffer(t->real, d, init, o);
    if (FAILED(hr)) {
        DXFAIL("CreateBuffer size %u usage %u bind 0x%x cpu 0x%x misc 0x%x -> 0x%08lX", d->size, d->usage, d->bind,
               d->cpu, d->misc, (unsigned long)hr);
    }
    return hr;
}
/* SHARED_NTHANDLE (0x800) is Win8+ and fails the whole texture on Win7. WinUI 3 shares these buffers only inside the
   process, so legacy SHARED is used instead. */
static const TexDesc_ *dx_tex_fix(const TexDesc_ *d, TexDesc_ *tmp)
{
    if (!d || !(d->misc & 0x800)) {
        return d;
    }
    *tmp = *d;
    tmp->misc &= ~0x800u;
    /* not with KEYEDMUTEX */
    if (!(tmp->misc & 0x100)) {
        tmp->misc |= 0x2;
    }
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 5) {
            slog("[dx] CreateTexture2D %ux%u: SHARED_NTHANDLE dropped (Win8+), misc 0x%x -> 0x%x", d->w, d->h, d->misc,
                 tmp->misc);
        }
    }
    return tmp;
}
static PQI_ g_qi_tex;
static HRESULT WINAPI tex_qi_hook(void *self, REFIID r, void **o);
static int dx_patch(void *obj, PQI_ *orig, PQI_ hook);
static HRESULT WINAPI devt_tex2d(DxT *t, const TexDesc_ *d, const void *init, void **o)
{
    TexDesc_ tmp;
    HRESULT hr = d3d_dev_CreateTexture2D(t->real, dx_tex_fix(d, &tmp), init, o);
    if (SUCCEEDED(hr) && o && *o && d && (d->misc & 0x800)) {
        dx_patch(*o, &g_qi_tex, tex_qi_hook);
    }
    if (FAILED(hr)) {
        DXFAIL("CreateTexture2D %ux%u fmt %u usage %u bind 0x%x cpu 0x%x misc 0x%x -> 0x%08lX", d->w, d->h, d->fmt,
               d->usage, d->bind, d->cpu, d->misc, (unsigned long)hr);
    }
    return hr;
}
static HRESULT WINAPI devt_srv(DxT *t, void *res, const UINT *d, void **o)
{
    HRESULT hr = d3d_dev_CreateShaderResourceView(t->real, res, d, o);
    if (FAILED(hr)) {
        DXFAIL("CreateShaderResourceView fmt %u dim %u -> 0x%08lX", d ? d[0] : 0, d ? d[1] : 0, (unsigned long)hr);
    }
    return hr;
}
#define DXSHADER(k, name)                                                                                    \
    static HRESULT WINAPI devt_sh##k(DxT *t, const void *bc, SIZE_T n, void *link, void **o)                 \
    {                                                                                                        \
        HRESULT hr = WXR_SLOT(t->real, k, HRESULT(WINAPI *)(void *, const void *, SIZE_T, void *, void **))( \
                t->real, bc, n, link, o);                                                                    \
        if (FAILED(hr))                                                                                      \
            DXFAIL(name " (%Iu bytes) -> 0x%08lX", n, (unsigned long)hr);                                    \
        return hr;                                                                                           \
    }
DXSHADER(12, "CreateVertexShader")
DXSHADER(15, "CreatePixelShader")
static HRESULT WINAPI ctxt_map(DxT *t, void *res, UINT sub, UINT type, UINT flags, void *m)
{
    HRESULT hr = d3d_ctx_Map(t->real, res, sub, type, flags, m);
    if (FAILED(hr)) {
        DXFAIL("Map sub %u type %u flags 0x%x -> 0x%08lX", sub, type, flags, (unsigned long)hr);
    }
    return hr;
}
/* ID3D11Device4 RegisterDeviceRemovedEvent is how XAML learns of a device loss. Win7 has no such notification: a
   timer polls GetDeviceRemovedReason twice a second and signals the event once a hardware device can be made again
   (while the adapter is disabled Win7 lists none and XAML's recovery would fail). */
static BOOL dx_gpu_ready(void)
{ /* real d3d11, re-checked at most every 500 ms */
    typedef HRESULT(WINAPI * F)(void *, int, HMODULE, UINT, const void *, UINT, UINT, void **, void *, void **);
    static F f;
    static volatile LONG ready, at;
    static SRWLOCK lk = SRWLOCK_INIT;
    DWORD now = GetTickCount();
    if (at && now - (DWORD)at < 500) {
        return ready;
    }
    AcquireSRWLockExclusive(&lk);
    if (!at || now - (DWORD)at >= 500) {
        void *d = NULL;
        if (!f) {
            f = (F)GetProcAddress(LoadLibraryA("d3d11.dll"), "D3D11CreateDevice");
        }
        ready = f && SUCCEEDED(f(NULL, 1 /* hardware */, NULL, 0, NULL, 0, 7, &d, NULL, NULL)) && d;
        if (d) {
            wxr_Release(d);
        }
        at = (LONG)(now | 1);
    }
    ReleaseSRWLockExclusive(&lk);
    return ready;
}
__declspec(dllexport) BOOL WINAPI WxrDx_GpuReady(void)
{
    return dx_gpu_ready();
}
typedef struct DxRemovedWatch {
    void *dev;
    HANDLE ev;
    DWORD cookie;
} DxRemovedWatch;
static DxRemovedWatch g_rmw[16];
static SRWLOCK g_rmw_lock = SRWLOCK_INIT;
static PTP_TIMER g_rmw_timer;
static void rmw_drop(int i)
{
    wxr_Release(g_rmw[i].dev);
    CloseHandle(g_rmw[i].ev);
    g_rmw[i].dev = NULL;
    g_rmw[i].ev = NULL;
    g_rmw[i].cookie = 0;
}
static void CALLBACK rmw_tick(PTP_CALLBACK_INSTANCE ci, PVOID ctx, PTP_TIMER tm)
{
    int i;
    (void)ci;
    (void)ctx;
    (void)tm;
    AcquireSRWLockExclusive(&g_rmw_lock);
    for (i = 0; i < 16; i++) {
        HRESULT why;
        if (!g_rmw[i].dev || (why = d3d_dev_GetDeviceRemovedReason(g_rmw[i].dev)) == S_OK) {
            continue;
        }
        if (!dx_gpu_ready()) {
            static LONG nw;
            if (InterlockedIncrement(&nw) <= 3) {
                slog("[dx] device %p removed (0x%08lX): no hardware device can be made yet, removal event held",
                     g_rmw[i].dev, (unsigned long)why);
            }
            continue;
        }
        slog("[dx] device %p removed (0x%08lX): removal event of cookie %lu signalled", g_rmw[i].dev,
             (unsigned long)why, (unsigned long)g_rmw[i].cookie);
        SetEvent(g_rmw[i].ev);
        rmw_drop(i);
    }
    ReleaseSRWLockExclusive(&g_rmw_lock);
}
static HRESULT WINAPI devt_reg_removed(DxT *t, HANDLE ev, DWORD *cookie)
{
    static LONG c;
    HANDLE dup = NULL;
    int i;
    if (!cookie || !ev) {
        return E_INVALIDARG;
    }
    *cookie = 0;
    if (!DuplicateHandle(GetCurrentProcess(), ev, GetCurrentProcess(), &dup, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    AcquireSRWLockExclusive(&g_rmw_lock);
    for (i = 0; i < 16 && g_rmw[i].dev; i++) {
    }
    if (i < 16) {
        wxr_AddRef(t->real);
        g_rmw[i].dev = t->real;
        g_rmw[i].ev = dup;
        g_rmw[i].cookie = *cookie = (DWORD)InterlockedIncrement(&c);
        dup = NULL;
        if (!g_rmw_timer && (g_rmw_timer = CreateThreadpoolTimer(rmw_tick, NULL, NULL)) != NULL) {
            FILETIME due;
            LONGLONG d = -5000000LL;
            due.dwLowDateTime = (DWORD)d;
            due.dwHighDateTime = (DWORD)(d >> 32);
            SetThreadpoolTimer(g_rmw_timer, &due, 500, 100);
        }
    }
    ReleaseSRWLockExclusive(&g_rmw_lock);
    /* table full: a cookie that is never signalled */
    if (dup) {
        CloseHandle(dup);
        *cookie = (DWORD)InterlockedIncrement(&c);
    }
    return S_OK;
}
static void WINAPI devt_unreg_removed(DxT *t, DWORD cookie)
{
    int i;
    (void)t;
    if (!cookie) {
        return;
    }
    AcquireSRWLockExclusive(&g_rmw_lock);
    for (i = 0; i < 16; i++) {
        if (g_rmw[i].dev && g_rmw[i].cookie == cookie) {
            rmw_drop(i);
        }
    }
    ReleaseSRWLockExclusive(&g_rmw_lock);
}
/* ID3D11Device5 / ID3D11DeviceContext4 fences: Win7 has none */
static HRESULT WINAPI devt_open_fence(DxT *t, HANDLE h, REFIID r, void **o)
{
    (void)t;
    (void)h;
    (void)r;
    if (o) {
        *o = NULL;
    }
    dx_log("OpenSharedFence refused (no fences on Win7)");
    return E_NOTIMPL;
}
static HRESULT WINAPI devt_create_fence(DxT *t, UINT64 v, UINT f, REFIID r, void **o)
{
    (void)t;
    (void)v;
    (void)f;
    (void)r;
    if (o) {
        *o = NULL;
    }
    dx_log("CreateFence refused (no fences on Win7)");
    return E_NOTIMPL;
}
static HRESULT WINAPI ctxt_fence_op(DxT *t, void *fence, UINT64 v)
{
    (void)t;
    (void)fence;
    (void)v;
    dx_log("context Signal/Wait refused (no fences on Win7)");
    return E_NOTIMPL;
}

/* ---- ID3D11DeviceContext2/3 additions (slots 134..146) ---- */
static HRESULT WINAPI ctxt_tiles_hr(DxT *t)
{
    (void)t;
    dx_log("tiled-resource call refused");
    return E_NOTIMPL;
}
static void WINAPI ctxt_tiles_void(DxT *t)
{
    (void)t;
    dx_log("tiled-resource call ignored");
}
static BOOL WINAPI ctxt_annot(DxT *t)
{
    (void)t;
    return FALSE;
}
static void WINAPI ctxt_marker(DxT *t)
{
    (void)t;
}
static void WINAPI ctxt_flush1(DxT *t, int type, HANDLE ev)
{
    (void)type;
    d3d_ctx_Flush(t->real);
    if (ev) {
        SetEvent(ev);
    }
}
static void WINAPI ctxt_set_hwprot(DxT *t, BOOL on)
{
    (void)t;
    (void)on;
}
/* ClearView (slot 132) with rectangles: Win7 clears the whole view, which wiped WinUI 3's atlas masks. Emulated for
   render target views: a scratch texture cleared to the colour is copied into each rectangle. */
static const GUID IID_D3D11RTV_ = {0xdfdba067, 0x0b8d, 0x4865, {0x87, 0x5b, 0xd7, 0xb4, 0x51, 0x6c, 0xc1, 0x64}};
static const GUID IID_D3D11Tex2D_ = {0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};
static void WINAPI ctxt_clearview(DxT *t, void *view, const float *col, const RECT *rc, UINT n)
{
    static LONG nl;
    void *rtv = NULL, *res = NULL, *tex = NULL, *dev = NULL;
    TexDesc_ td;
    UINT rd[4] = {0};
    UINT i;
    if (!n || !rc || !view || FAILED(wxr_QueryInterface(view, &IID_D3D11RTV_, &rtv)) || !rtv) {
        d3d_ctx1_ClearView(t->real, view, col, rc, n);
        return;
    }
    d3d_view_GetResource(rtv, &res);
    d3d_rtv_GetDesc(rtv, rd);
    if (res && SUCCEEDED(wxr_QueryInterface(res, &IID_D3D11Tex2D_, &tex)) && tex && rd[1] == 4 /* TEXTURE2D */) {
        d3d_tex2d_GetDesc(tex, &td);
        d3d_child_GetDevice(t->real, &dev);
        for (i = 0; dev && i < n; i++) {
            LONG w = rc[i].right - rc[i].left, h = rc[i].bottom - rc[i].top;
            TexDesc_ sd;
            void *scr = NULL, *srtv = NULL;
            if (w <= 0 || h <= 0) {
                continue;
            }
            memset(&sd, 0, sizeof sd);
            sd.w = (UINT)w;
            sd.h = (UINT)h;
            sd.mips = 1;
            sd.arr = 1;
            sd.fmt = rd[0] ? rd[0] : td.fmt;
            sd.sc = 1;
            sd.bind = 0x20 /* RENDER_TARGET */;
            if (SUCCEEDED(d3d_dev_CreateTexture2D(dev, &sd, NULL, &scr)) && scr) {
                if (SUCCEEDED(d3d_dev_CreateRenderTargetView(dev, scr, NULL, &srtv)) && srtv) {
                    d3d_ctx_ClearRenderTargetView(t->real, srtv, col);
                    d3d_ctx_CopySubresourceRegion(t->real, tex, rd[2], (UINT)rc[i].left, (UINT)rc[i].top, 0, scr, 0,
                                                  NULL);
                    dx_release_real(srtv);
                }
                dx_release_real(scr);
            }
        }
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[dx] ClearView with %u rect(s) on a %ux%u fmt %u target emulated (first %ld,%ld-%ld,%ld)", n, td.w,
                 td.h, rd[0], rc[0].left, rc[0].top, rc[0].right, rc[0].bottom);
        }
        if (dev) {
            dx_release_real(dev);
        }
        dx_release_real(tex);
    } else {
        d3d_ctx1_ClearView(t->real, view, col, rc, n);
    }
    if (res) {
        dx_release_real(res);
    }
    dx_release_real(rtv);
}
/* The same ClearView emulation for callers on the real context: once d2d1 or dwmcorei swap in their own context
   state, the vtable no longer reaches the tear-off. d3d11's implementation function is patched to jump to cv_hook.
   Whole-view clears go to ClearRenderTargetView / ClearUnorderedAccessViewFloat. */
static int dx_guard_of_view(void *view, RECT *r);
static const GUID IID_D3D11UAV_ = {0x28acf509, 0x7f5c, 0x48f6, {0x86, 0x11, 0xf3, 0x16, 0x01, 0x0a, 0x63, 0x80}};
static void WINAPI cv_hook(void *ctx, void *view, const float *col, const RECT *rc, UINT n)
{
    void *rtv = NULL, *uav = NULL, *res = NULL, *tex = NULL, *dev = NULL;
    TexDesc_ td;
    UINT rd[4] = {0};
    UINT i;
    if (!view) {
        return;
    }
    if (FAILED(wxr_QueryInterface(view, &IID_D3D11RTV_, &rtv)) || !rtv) {
        if (SUCCEEDED(wxr_QueryInterface(view, &IID_D3D11UAV_, &uav)) && uav) {
            if (!n) {
                d3d_ctx_ClearUnorderedAccessViewFloat(ctx, uav, col);
            }
            dx_release_real(uav);
        }
        return;
    }
    if (!n || !rc) {
        RECT g;
        if (dx_guard_of_view(rtv, &g)) {
            dx_release_real(rtv);
            if (g.right > g.left && g.bottom > g.top) {
                cv_hook(ctx, view, col, &g, 1);
            }
            return;
        }
        d3d_ctx_ClearRenderTargetView(ctx, rtv, col);
        dx_release_real(rtv);
        return;
    }
    d3d_view_GetResource(rtv, &res);
    d3d_rtv_GetDesc(rtv, rd);
    if (res && SUCCEEDED(wxr_QueryInterface(res, &IID_D3D11Tex2D_, &tex)) && tex && rd[1] == 4) {
        d3d_tex2d_GetDesc(tex, &td);
        d3d_child_GetDevice(ctx, &dev);
        for (i = 0; dev && i < n; i++) {
            RECT r = rc[i];
            TexDesc_ sd;
            void *scr = NULL, *srtv = NULL;
            if (r.left < 0) {
                r.left = 0;
            }
            if (r.top < 0) {
                r.top = 0;
            }
            if (r.right > (LONG)td.w) {
                r.right = (LONG)td.w;
            }
            if (r.bottom > (LONG)td.h) {
                r.bottom = (LONG)td.h;
            }
            if (r.right <= r.left || r.bottom <= r.top) {
                continue;
            }
            memset(&sd, 0, sizeof sd);
            sd.w = (UINT)(r.right - r.left);
            sd.h = (UINT)(r.bottom - r.top);
            sd.mips = 1;
            sd.arr = 1;
            sd.fmt = rd[0] ? rd[0] : td.fmt;
            sd.sc = 1;
            sd.bind = 0x20;
            if (SUCCEEDED(d3d_dev_CreateTexture2D(dev, &sd, NULL, &scr)) && scr) {
                if (SUCCEEDED(d3d_dev_CreateRenderTargetView(dev, scr, NULL, &srtv)) && srtv) {
                    d3d_ctx_ClearRenderTargetView(ctx, srtv, col);
                    d3d_ctx_CopySubresourceRegion(ctx, tex, rd[2], (UINT)r.left, (UINT)r.top, 0, scr, 0, NULL);
                    dx_release_real(srtv);
                }
                dx_release_real(scr);
            }
        }
        {
            static LONG nl;
            if (InterlockedIncrement(&nl) <= 4) {
                slog("[dx] real-context ClearView with %u rect(s) on a %ux%u fmt %u target emulated (first "
                     "%ld,%ld-%ld,%ld)",
                     n, td.w, td.h, rd[0], rc[0].left, rc[0].top, rc[0].right, rc[0].bottom);
            }
        }
        dx_release_real(tex);
    }
    /* not a plain 2D texture: whole view (Win7's behaviour) */
    else {
        d3d_ctx_ClearRenderTargetView(ctx, rtv, col);
    }
    if (dev) {
        dx_release_real(dev);
    }
    if (res) {
        dx_release_real(res);
    }
    dx_release_real(rtv);
}
/* UpdateSubresource1 (slot 116) copy flags are Win8+ driver work, and NVIDIA's WDDM 1.1 driver crashed on them. They
   are hints: dropped, and the update goes through UpdateSubresource (slot 48). */
static void WINAPI upd1_hook(void *ctx, void *dst, UINT sub, const void *box, const void *src, UINT rp, UINT dp,
                             UINT flags)
{
    (void)flags;
    d3d_ctx_UpdateSubresource(ctx, dst, sub, box, src, rp, dp);
}
/* A8 masks with a BGRA twin: where Direct2D refuses A8 bitmaps (VBoxSVGA, feature level 9), each upload into the A8
   texture is also written to the twin as premultiplied white. No references are held: dcomp unpairs before releasing
   either texture. */
static struct {
    void *a8, *bgra;
} g_a8p[512];
static SRWLOCK g_a8p_lock = SRWLOCK_INIT;
static volatile LONG g_a8p_n;
__declspec(dllexport) void WINAPI WxrDx_PairA8(void *a8, void *bgra)
{ /* bgra NULL: unpair */
    int i;
    if (!a8) {
        return;
    }
    AcquireSRWLockExclusive(&g_a8p_lock);
    for (i = 0; i < 512 && g_a8p[i].a8 != a8; i++)
        ;
    if (i < 512) {
        if (!bgra) {
            g_a8p[i].a8 = g_a8p[i].bgra = NULL;
            InterlockedDecrement(&g_a8p_n);
        } else {
            g_a8p[i].bgra = bgra;
        }
    } else if (bgra) {
        for (i = 0; i < 512 && g_a8p[i].a8; i++)
            ;
        if (i < 512) {
            g_a8p[i].a8 = a8;
            g_a8p[i].bgra = bgra;
            InterlockedIncrement(&g_a8p_n);
        }
    }
    ReleaseSRWLockExclusive(&g_a8p_lock);
}
static void *dx_a8_twin(void *a8)
{ /* the twin, AddRef'd, or NULL */
    void *t = NULL;
    int i;
    if (!g_a8p_n || !a8) {
        return NULL;
    }
    AcquireSRWLockShared(&g_a8p_lock);
    for (i = 0; i < 512; i++) {
        if (g_a8p[i].a8 == a8) {
            t = g_a8p[i].bgra;
            wxr_AddRef(t);
            break;
        }
    }
    ReleaseSRWLockShared(&g_a8p_lock);
    return t;
}
typedef void(WINAPI *PUPD_)(void *, void *, UINT, const UINT *, const void *, UINT, UINT);
static PUPD_ g_upd_real;
typedef void(WINAPI *PCSR_)(void *, void *, UINT, UINT, UINT, UINT, void *, UINT, const UINT *);
static PCSR_ g_csr_real;
static void WINAPI upd_hook(void *ctx, void *dst, UINT sub, const UINT *box, const void *src, UINT rp, UINT dp)
{
    void *tw;
    g_upd_real(ctx, dst, sub, box, src, rp, dp);
    if (!sub && src && (tw = dx_a8_twin(dst))) {
        TexDesc_ td;
        UINT b[6], x, y, w, h;
        BYTE *px;
        void *tex = NULL;
        if (box) {
            memcpy(b, box, sizeof b);
        } else if (SUCCEEDED(wxr_QueryInterface(dst, &IID_D3D11Tex2D_, &tex)) && tex) {
            d3d_tex2d_GetDesc(tex, &td);
            dx_release_real(tex);
            b[0] = b[1] = b[2] = 0;
            b[3] = td.w;
            b[4] = td.h;
            b[5] = 1;
        } else {
            b[3] = 0;
        }
        w = b[3] > b[0] ? b[3] - b[0] : 0;
        h = b[4] > b[1] ? b[4] - b[1] : 0;
        if (w && h && (px = (BYTE *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)w * h * 4))) {
            for (y = 0; y < h; y++) {
                const BYTE *a = (const BYTE *)src + (SIZE_T)y * rp;
                BYTE *o = px + (SIZE_T)y * w * 4;
                for (x = 0; x < w; x++) {
                    memset(o + x * 4, a[x], 4);
                }
            }
            g_upd_real(ctx, tw, 0, b, px, w * 4, 0);
            HeapFree(GetProcessHeap(), 0, px);
            {
                static LONG nl;
                if (InterlockedIncrement(&nl) <= 3) {
                    slog("[dx] A8 mask upload %ux%u written to its BGRA twin", w, h);
                }
            }
        }
        wxr_Release(tw);
    }
}
static void WINAPI csr_hook(void *ctx, void *dst, UINT ds, UINT x, UINT y, UINT z, void *src, UINT ss, const UINT *box)
{
    void *tw;
    g_csr_real(ctx, dst, ds, x, y, z, src, ss, box);
    if ((tw = dx_a8_twin(dst))) {
        static LONG nl;
        if (InterlockedIncrement(&nl) <= 3) {
            slog("[dx] A8 mask written by CopySubresourceRegion: not mirrored to its BGRA twin");
        }
        wxr_Release(tw);
    }
}
/* this vtable variant's slot k -> hook, if it holds the same function as the first one seen */
static void dx_hook_vt_slot(void **vt, int k, void *hook, void **real)
{
    DWORD old;
    if (vt[k] == hook) {
        return;
    }
    if (!*real) {
        *real = vt[k];
    }
    if (vt[k] == *real && VirtualProtect(&vt[k], sizeof(void *), PAGE_READWRITE, &old)) {
        vt[k] = hook;
        VirtualProtect(&vt[k], sizeof(void *), old, &old);
    }
}
/* replaces a d3d11 implementation function with a jump to hook (every per-object vtable variant points at the same
   function) */
static void dx_patch_impl(BYTE *fn, void *hook, const char *what)
{
    static void *done[16];
    static LONG nd;
    static CRITICAL_SECTION cs;
    static LONG init;
    int i;
    DWORD old;
    BYTE jmp[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    if (!fn || fn == (BYTE *)hook) {
        return;
    }
    if (InterlockedCompareExchange(&init, 1, 0) == 0) {
        InitializeCriticalSection(&cs);
        InterlockedExchange(&init, 2);
    }
    while (init != 2) {
        Sleep(0);
    }
    EnterCriticalSection(&cs);
    for (i = 0; i < nd; i++) {
        if (done[i] == fn) {
            LeaveCriticalSection(&cs);
            return;
        }
    }
    if (nd < 16 && !(fn[0] == 0x48 && fn[1] == 0xB8 && fn[10] == 0xFF && fn[11] == 0xE0) &&
        VirtualProtect(fn, 12, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(jmp + 2, &hook, 8);
        memcpy(fn, jmp, 12);
        VirtualProtect(fn, 12, old, &old);
        FlushInstructionCache(GetCurrentProcess(), fn, 12);
        done[nd++] = fn;
        {
            HMODULE m = NULL;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)fn, &m);
            slog("[dx] %s implementation %p (module+0x%llx) patched", what, fn, (unsigned long long)(fn - (BYTE *)m));
        }
    }
    LeaveCriticalSection(&cs);
}
static void dx_hook_clearview_ctx(void *ctx)
{
    void **vt;
    if (!ctx) {
        return;
    }
    vt = WXR_VTBL(ctx);
    dx_patch_impl((BYTE *)vt[132], (void *)cv_hook, "ClearView (rectangles emulated on every context)");
    if (vt[116] != vt[48] && vt[116] != (void *)g_upd_real) {
        dx_patch_impl((BYTE *)vt[116], (void *)upd1_hook, "UpdateSubresource1 (copy flags dropped)");
    }
    dx_hook_vt_slot(vt, 48, (void *)upd_hook, (void **)&g_upd_real);
    dx_hook_vt_slot(vt, 46, (void *)csr_hook, (void **)&g_csr_real);
    /* UpdateSubresource1 -> slot 48 too, when it shares slot 48's function */
    {
        static void *upd1_first;
        dx_hook_vt_slot(vt, 116, (void *)upd1_hook, &upd1_first);
    }
}
/* a context state's vtable variant: swap the new state in briefly, patch its ClearView, swap back */
static void dx_hook_clearview_state(void *dev, void *state)
{
    void *ctx = NULL, *prev = NULL;
    if (!dev || !state) {
        return;
    }
    d3d_dev_GetImmediateContext(dev, &ctx);
    /* ID3D11Device::GetImmediateContext (real) */
    if (!ctx) {
        return;
    }
    dx_hook_clearview_ctx(ctx);
    d3d_ctx1_SwapDeviceContextState(ctx, state, &prev);
    dx_hook_clearview_ctx(ctx);
    d3d_ctx1_SwapDeviceContextState(ctx, prev, NULL);
    if (prev) {
        dx_release_real(prev);
    }
    dx_release_real(ctx);
}
/* CopySubresourceRegion1: flag bits above NO_OVERWRITE | DISCARD are Win8+ and made Win7 drop the copy; stripped. */
static void WINAPI ctxt_copyreg1(DxT *t, void *dst, UINT ds, UINT x, UINT y, UINT z, void *src, UINT ss,
                                 const UINT *box, UINT fl)
{
    if (fl & ~3u) {
        static LONG nf;
        if (InterlockedIncrement(&nf) <= 2) {
            slog("[dx] CopySubresourceRegion1 flags 0x%x: bits above NO_OVERWRITE|DISCARD unknown to Win7 D3D11.1 (the "
                 "copy was dropped) - stripped",
                 fl);
        }
        fl &= 3u;
    }
    d3d_ctx1_CopySubresourceRegion1(t->real, dst, ds, x, y, z, src, ss, box, fl);
}
/* DiscardResource / DiscardView / DiscardView1 are hints and are not passed on: Win7 discarded shared atlases that
   were still in use. */
static void WINAPI ctxt_discres(DxT *t, void *r)
{
    (void)t;
    (void)r;
}
static void WINAPI ctxt_discview(DxT *t, void *v)
{
    (void)t;
    (void)v;
}
static void WINAPI ctxt_discview1(DxT *t, void *v, const RECT *rc, UINT n)
{
    (void)t;
    (void)v;
    (void)rc;
    (void)n;
}
static void WINAPI ctxt_clearrtv_guard(DxT *t, void *v, const float *c);
static void WINAPI ctxt_get_hwprot(DxT *t, BOOL *on)
{
    (void)t;
    if (on) {
        *on = FALSE;
    }
}

/* {26C5DC23}: a private Win10 D3D device interface that d2d1 requires. Slots 6..8 are guard rects (below); the
   others log once and return S_OK. */
static const GUID IID_DXGIPriv26_ = {0x26c5dc23, 0xe49c, 0x4b0a, {0x8f, 0x79, 0xe7, 0xb1, 0xac, 0x80, 0x4d, 0x32}};
#define DXPROBE(k)                                                           \
    static HRESULT WINAPI dxp_##k(DxT *t)                                    \
    {                                                                        \
        char b[64];                                                          \
        (void)t;                                                             \
        _snprintf(b, sizeof b, "DXGI private {26C5DC23} slot %d called", k); \
        dx_log(b);                                                           \
        return S_OK;                                                         \
    }
DXPROBE(3)
DXPROBE(4)
DXPROBE(5)
DXPROBE(6)
DXPROBE(7)
DXPROBE(8)
DXPROBE(9)
DXPROBE(10)
DXPROBE(11)
DXPROBE(12)
DXPROBE(13)
DXPROBE(14)
DXPROBE(15)
DXPROBE(16)
/* Slots 6/7/8 are ID3D11PartnerDevice guard rects (Set, SetEmpty, Remove). WinUI 3's dcompi brackets each atlas-slot
   draw with one, and Win10 confines clears to it; without that a full clear wiped every other glyph run and mask in
   the atlas. Enforced in ctxt_clearrtv_guard and cv_hook. */
typedef struct {
    void *res;
    RECT r;
    int empty;
} DxGuard_;
static DxGuard_ g_dxguard[64];
static SRWLOCK g_dxguard_lk = SRWLOCK_INIT;
static const GUID IID_DxUnk_ = {0x00000000, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static void *dx_unk(void *o)
{
    void *u = NULL;
    if (o && SUCCEEDED(wxr_QueryInterface(o, &IID_DxUnk_, &u)) && u) {
        dx_release_real(u);
    }
    return u;
}
static void dx_guard_set(void *tex, const RECT *r, int empty)
{
    void *u = dx_unk(tex);
    int i, fr = -1;
    if (!u) {
        return;
    }
    AcquireSRWLockExclusive(&g_dxguard_lk);
    for (i = 0; i < 64; i++) {
        if (g_dxguard[i].res == u) {
            fr = i;
            break;
        }
        if (fr < 0 && !g_dxguard[i].res) {
            fr = i;
        }
    }
    if (fr >= 0) {
        if (r || empty) {
            g_dxguard[fr].res = u;
            g_dxguard[fr].empty = empty;
            if (r) {
                g_dxguard[fr].r = *r;
            } else {
                SetRectEmpty(&g_dxguard[fr].r);
            }
        } else if (g_dxguard[fr].res == u) {
            g_dxguard[fr].res = NULL;
        }
    }
    ReleaseSRWLockExclusive(&g_dxguard_lk);
}
/* 1 = a guard is set for the view's resource (*r = the rect, empty -> r empty) */
static int dx_guard_of_view(void *view, RECT *r)
{
    void *res = NULL, *u;
    int i, hit = 0;
    if (!view) {
        return 0;
    }
    d3d_view_GetResource(view, &res);
    if (!res) {
        return 0;
    }
    u = dx_unk(res);
    dx_release_real(res);
    AcquireSRWLockShared(&g_dxguard_lk);
    for (i = 0; i < 64; i++) {
        if (g_dxguard[i].res && g_dxguard[i].res == u) {
            *r = g_dxguard[i].empty ? (RECT){0, 0, 0, 0} : g_dxguard[i].r;
            hit = 1;
            break;
        }
    }
    ReleaseSRWLockShared(&g_dxguard_lk);
    return hit;
}
static HRESULT WINAPI dxp_setguard(DxT *t, void *tex, const RECT *r)
{
    static LONG n;
    (void)t;
    if (r && InterlockedIncrement(&n) <= 3) {
        slog("[dx] partner SetGuardRect %ld,%ld-%ld,%ld (enforced on clears)", r->left, r->top, r->right, r->bottom);
    }
    dx_guard_set(tex, r, 0);
    return S_OK;
}
static HRESULT WINAPI dxp_emptyguard(DxT *t, void *tex)
{
    (void)t;
    dx_guard_set(tex, NULL, 1);
    return S_OK;
}
static HRESULT WINAPI dxp_rmguard(DxT *t, void *tex)
{
    (void)t;
    dx_guard_set(tex, NULL, 0);
    return S_OK;
}
static void WINAPI cv_hook(void *ctx, void *view, const float *col, const RECT *rc, UINT n);
/* ClearRenderTargetView (slot 50) under a guard rect: only the guard's area (none for an empty guard) */
static void WINAPI ctxt_clearrtv_guard(DxT *t, void *v, const float *c)
{
    RECT g;
    if (dx_guard_of_view(v, &g)) {
        if (g.right > g.left && g.bottom > g.top) {
            cv_hook(t->real, v, c, &g, 1);
        }
        return;
    }
    d3d_ctx_ClearRenderTargetView(t->real, v, c);
}
static HRESULT WINAPI dxpt_qi(DxT *t, REFIID r, void **o)
{
    if (IsEqualGUID(r, &IID_DXGIPriv26_)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    return wxr_QueryInterface(t->real, r, o);
}
static const void *const g_dxpt_vt[17] = {
        (void *)dxpt_qi, (void *)dxt_ar,       (void *)dxt_rl,         (void *)dxp_3,       (void *)dxp_4,
        (void *)dxp_5,   (void *)dxp_setguard, (void *)dxp_emptyguard, (void *)dxp_rmguard, (void *)dxp_9,
        (void *)dxp_10,  (void *)dxp_11,       (void *)dxp_12,         (void *)dxp_13,      (void *)dxp_14,
        (void *)dxp_15,  (void *)dxp_16};
/* asked of the D3D11 device (d2d1 CD3DDeviceCommon::Initialize QIs its ID3D11Device3) */
static HRESULT dx_probe26(void *dev, void **o)
{
    void *real = NULL;
    if (FAILED(g_qi_dev(dev, &IID_D3D11Device_, &real))) {
        return E_NOINTERFACE;
    }
    return dx_new(g_dxpt_vt, real, o, "D3D11 private {26C5DC23} probe");
}

/* ---- IDXGIDevice3 (Trim, slot 17) over IDXGIDevice2 ---- */
static void WINAPI dxgt_trim(DxT *t)
{
    (void)t;
}
/* IDXGIDevice2::EnqueueSetEvent (slot 16) is unsupported on Win7, and WinUI 3 needs it for every composition-buffer
   present. Emulated: event query, Flush, wait, SetEvent. */
static HRESULT WINAPI dxgt_enqueue_set_event(DxT *t, HANDLE ev)
{
    void *dev = NULL, *ctx = NULL, *q = NULL;
    UINT qd[2] = {0 /* D3D11_QUERY_EVENT */, 0};
    HRESULT hr = S_OK;
    static LONG nl;
    if (!ev) {
        return E_INVALIDARG;
    }
    if (SUCCEEDED(wxr_QueryInterface(t->real, &IID_D3D11Device_, &dev)) && dev) {
        d3d_dev_GetImmediateContext(dev, &ctx);
        if (ctx) {
            if (SUCCEEDED(d3d_dev_CreateQuery(dev, qd, &q)) && q) {
                BOOL done = FALSE;
                DWORD t0 = GetTickCount();
                HRESULT g;
                d3d_ctx_End(ctx, q);
                d3d_ctx_Flush(ctx);
                while ((g = d3d_ctx_GetData(ctx, q, &done, sizeof done, 0)) == S_FALSE && GetTickCount() - t0 < 2000) {
                    Sleep(0);
                }
                if (g != S_OK && InterlockedIncrement(&nl) <= 4) {
                    slog("[dx] EnqueueSetEvent: GPU wait ended 0x%08lX after %lu ms", (unsigned long)g,
                         GetTickCount() - t0);
                }
                dx_release_real(q);
            } else {
                d3d_ctx_Flush(ctx);
            }
            dx_release_real(ctx);
        }
        dx_release_real(dev);
    }
    if (InterlockedIncrement(&nl) <= 2) {
        slog("[dx] EnqueueSetEvent emulated (query + flush + SetEvent)");
    }
    if (!SetEvent(ev)) {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }
    return hr;
}

static HRESULT WINAPI devt_open_shared1(DxT *t, HANDLE h, REFIID r, void **o);
static void dx_tables(void)
{
    static LONG done;
    int k;
    if (InterlockedCompareExchange(&done, 1, 0)) {
        return;
    }
    for (k = 3; k < 50; k++) {
        g_devt_vt[k] = dxfwd_tab[k];
    }
    /* ID3D11Device1::OpenSharedResource1 (NT handles of ours, see dx_open_shared1) */
    g_devt_vt[48] = (void *)devt_open_shared1;
    g_devt_vt[0] = (void *)devt_qi;
    g_devt_vt[1] = (void *)dxt_ar;
    g_devt_vt[2] = (void *)dxt_rl;
    g_devt_vt[50] = (void *)devt_get_ctx23;
    g_devt_vt[51] = (void *)devt_deferred23;
    g_devt_vt[52] = (void *)devt_tiling;
    g_devt_vt[53] = (void *)devt_msaa1;
    g_devt_vt[54] = (void *)devt_tex2d1;
    g_devt_vt[55] = (void *)devt_tex3d1;
    g_devt_vt[56] = (void *)devt_rs2;
    g_devt_vt[57] = (void *)devt_srv1;
    g_devt_vt[58] = (void *)devt_uav1;
    g_devt_vt[59] = (void *)devt_rtv1;
    g_devt_vt[60] = (void *)devt_query1;
    g_devt_vt[61] = (void *)devt_get_ctx23;
    g_devt_vt[62] = (void *)devt_deferred23;
    g_devt_vt[63] = (void *)devt_wsub;
    g_devt_vt[64] = (void *)devt_rsub;
    g_devt_vt[65] = (void *)devt_reg_removed;
    g_devt_vt[66] = (void *)devt_unreg_removed;
    g_devt_vt[67] = (void *)devt_open_fence;
    g_devt_vt[68] = (void *)devt_create_fence;
    g_ctxt_vt[147] = (void *)ctxt_fence_op;
    g_ctxt_vt[148] = (void *)ctxt_fence_op;
    g_devt_vt[47] = (void *)devt_ctxstate;
    g_devt_vt[33] = (void *)devt_feature;
    g_devt_vt[40] = (void *)devt_get_ctx23;
    /* GetImmediateContext / 1: the same context tear-off everywhere */
    g_devt_vt[43] = (void *)devt_get_ctx23;
    g_devt_vt[3] = (void *)devt_buffer;
    g_devt_vt[5] = (void *)devt_tex2d;
    g_devt_vt[7] = (void *)devt_srv;
    g_devt_vt[12] = (void *)devt_sh12;
    g_devt_vt[15] = (void *)devt_sh15;
    for (k = 3; k < 134; k++) {
        g_ctxt_vt[k] = dxfwd_tab[k];
    }
    g_ctxt_vt[14] = (void *)ctxt_map;
    g_ctxt_vt[132] = (void *)ctxt_clearview;
    g_ctxt_vt[115] = (void *)ctxt_copyreg1;
    g_ctxt_vt[117] = (void *)ctxt_discres;
    g_ctxt_vt[118] = (void *)ctxt_discview;
    g_ctxt_vt[133] = (void *)ctxt_discview1;
    g_ctxt_vt[50] = (void *)ctxt_clearrtv_guard;
    g_ctxt_vt[0] = (void *)ctxt_qi;
    g_ctxt_vt[1] = (void *)dxt_ar;
    g_ctxt_vt[2] = (void *)dxt_rl;
    g_ctxt_vt[134] = (void *)ctxt_tiles_hr;
    g_ctxt_vt[135] = (void *)ctxt_tiles_hr;
    g_ctxt_vt[136] = (void *)ctxt_tiles_void;
    g_ctxt_vt[137] = (void *)ctxt_tiles_void;
    g_ctxt_vt[138] = (void *)ctxt_tiles_hr;
    g_ctxt_vt[139] = (void *)ctxt_tiles_void;
    g_ctxt_vt[140] = (void *)ctxt_annot;
    g_ctxt_vt[141] = (void *)ctxt_marker;
    g_ctxt_vt[142] = (void *)ctxt_marker;
    g_ctxt_vt[143] = (void *)ctxt_marker;
    g_ctxt_vt[144] = (void *)ctxt_flush1;
    g_ctxt_vt[145] = (void *)ctxt_set_hwprot;
    g_ctxt_vt[146] = (void *)ctxt_get_hwprot;
    for (k = 3; k < 17; k++) {
        g_dxgt_vt[k] = dxfwd_tab[k];
    }
    g_dxgt_vt[0] = (void *)dxgt_qi;
    g_dxgt_vt[1] = (void *)dxt_ar;
    g_dxgt_vt[2] = (void *)dxt_rl;
    g_dxgt_vt[17] = (void *)dxgt_trim;
    g_dxgt_vt[16] = (void *)dxgt_enqueue_set_event;
}
static HRESULT dx_upgrade_dev(void *dev, void **o)
{
    void *r = NULL;
    if (FAILED(g_qi_dev(dev, &IID_D3D11Device1_, &r))) {
        return E_NOINTERFACE;
    }
    return dx_new(g_devt_vt, r, o, "ID3D11Device3 tear-off");
}
static HRESULT dx_upgrade_ctx(void *ctx, void **o)
{
    void *r = NULL;
    if (FAILED(g_qi_ctx(ctx, &IID_D3D11Ctx1_, &r))) {
        return E_NOINTERFACE;
    }
    return dx_new(g_ctxt_vt, r, o, "ID3D11DeviceContext3 tear-off");
}
static HRESULT dx_upgrade_dxgi(void *dxgi, void **o)
{
    void *r = NULL;
    if (FAILED(g_qi_dxgi(dxgi, &IID_DXGIDevice2_, &r))) {
        return E_NOINTERFACE;
    }
    return dx_new(g_dxgt_vt, r, o, "IDXGIDevice3 tear-off");
}

/* Hooked QueryInterface of the real objects. Callers from the system directory (Win7's own dxgi/d3d11/d2d1) keep
   Win7's objects for interfaces Win7 has. */
static int dx_caller_is_system(void *ra)
{
    HMODULE m = NULL;
    WCHAR p[MAX_PATH], s[MAX_PATH];
    UINT n;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)ra, &m) ||
        !m || !GetModuleFileNameW(m, p, MAX_PATH)) {
        return 0;
    }
    n = GetSystemDirectoryW(s, MAX_PATH);
    return n && !_wcsnicmp(p, s, n) && p[n] == L'\\';
}
static HRESULT WINAPI dxgi_qi_hook(void *self, REFIID r, void **o)
{
    HRESULT hr;
    void *dev = NULL;
    /* IDXGIDevice2 for callers outside system32: the tear-off (EnqueueSetEvent works there) */
    if (IsEqualGUID(r, &IID_DXGIDevice2_) && !dx_caller_is_system(__builtin_return_address(0))) {
        return dx_upgrade_dxgi(self, o);
    }
    if (dx_is_dev123(r)) {
        if (FAILED(g_qi_dxgi(self, &IID_D3D11Device_, &dev))) {
            return E_NOINTERFACE;
        }
        hr = dx_upgrade_dev(dev, o);
        dx_release_real(dev);
        return hr;
    }
    hr = g_qi_dxgi(self, r, o);
    if (hr != E_NOINTERFACE) {
        return hr;
    }
    if (IsEqualGUID(r, &IID_DXGIDevice3_)) {
        return dx_upgrade_dxgi(self, o);
    }
    dx_qimiss("DXGI device", r, hr, __builtin_return_address(0));
    return hr;
}
/* the real device/context answer Device1/Context1 themselves, but must give out the tear-off so pointers compare
   equal devices created as WARP (D3D_DRIVER_TYPE_WARP): only there does Win10 D2D's WARP escape reach Win7's WARP */
static void *volatile g_warp_dev[8];
static void dx_note_warp(void *dev)
{
    int i;
    for (i = 0; i < 8; i++) {
        if (!g_warp_dev[i] && InterlockedCompareExchangePointer(&g_warp_dev[i], dev, NULL) == NULL) {
            return;
        }
    }
}
static int dx_is_warp(void *dev)
{
    int i;
    for (i = 0; i < 8; i++) {
        if (g_warp_dev[i] == dev) {
            return 1;
        }
    }
    return 0;
}
/* the caller is the image's (Win10) d2d1.dll - Win7's d2d1 (loaded too) keeps its own d3d11's private interfaces */
static int dx_caller_is_w10_d2d(void *ra)
{
    HMODULE m = NULL;
    WCHAR p[MAX_PATH], s[MAX_PATH];
    const WCHAR *b;
    UINT n;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)ra, &m) ||
        !m || !GetModuleFileNameW(m, p, MAX_PATH)) {
        return 0;
    }
    b = wcsrchr(p, L'\\');
    if (!b || lstrcmpiW(b + 1, L"d2d1.dll")) {
        return 0;
    }
    n = GetSystemDirectoryW(s, MAX_PATH);
    return !(n && (UINT)(b - p) == n && !_wcsnicmp(p, s, n));
}
/* Win7 d3d11's CDevice::WarpEscape is slot 3 of a private device interface. Win10 D2D sends escape codes Win7's WARP
   does not have, and Win7 indexed its escape table out of bounds. The slot is patched: those codes are answered
   S_OK, the rest go to Win7. Found by exact address (d3d11+0x6EE54 or +0x6F0D8) and prologue. */
typedef HRESULT(WINAPI *PWESC_)(void *, void *);
static PWESC_ g_warp_esc_real;
static HRESULT WINAPI warp_esc_hook(void *self, void *data)
{
    /* E_NOTIMPL made D2D fail and XAML fail-fast */
    if (data && *(const DWORD *)data == 0x23) {
        static LONG n;
        if (InterlockedIncrement(&n) <= 4) {
            slog("[dx] WARP escape 0x23 (Win10) answered S_OK, nothing done");
        }
        return S_OK;
    }
    /* 0x1A and above: Win7's WARP (6.2.9200.22592) jumps to garbage on them (XAML's SVG decoding sends 0x1A and
       0x1D). 6-8 are Win7's; nothing between 9 and 0x19 has been seen. */
    if (data && *(const DWORD *)data >= 0x1A) {
        static volatile LONG seen2[16];
        static LONG n2;
        DWORD code = *(const DWORD *)data;
        int i, dup = 0;
        for (i = 0; i < 16 && i < n2; i++) {
            if ((DWORD)seen2[i] == code) {
                dup = 1;
            }
        }
        if (!dup && n2 < 16) {
            seen2[InterlockedIncrement(&n2) - 1] = (LONG)code;
            slog("[dx] WARP escape 0x%lX (Win10) answered S_OK, nothing done", code);
        }
        return S_OK;
    }
    /* each escape code that goes on to Win7's WARP, once */
    {
        static volatile LONG seen[16];
        static LONG ns;
        DWORD code = data ? *(const DWORD *)data : 0xFFFFFFFF;
        int i, dup = 0;
        for (i = 0; i < 16 && i < ns; i++) {
            if ((DWORD)seen[i] == code) {
                dup = 1;
            }
        }
        if (!dup && ns < 16) {
            seen[InterlockedIncrement(&ns) - 1] = (LONG)code;
            slog("[dx] WARP escape 0x%lX passed to Win7 (data %p: %08lX %08lX %08lX %08lX)", code, data,
                 data ? ((const DWORD *)data)[0] : 0, data ? ((const DWORD *)data)[1] : 0,
                 data ? ((const DWORD *)data)[2] : 0, data ? ((const DWORD *)data)[3] : 0);
        }
    }
    return g_warp_esc_real(self, data);
}
static void dx_guard_warp_escape(void *obj)
{
    static const BYTE sig[16] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c,
                                 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57};
    void **vt = WXR_VTBL(obj);
    HMODULE m = NULL;
    DWORD old;
    WCHAR p[MAX_PATH], s[MAX_PATH];
    UINT n;
    /* the module is taken from the slot itself (inside the layer, GetModuleHandle names can resolve to an image
       copy) */
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)vt[3], &m) ||
        !m || !GetModuleFileNameW(m, p, MAX_PATH) || !wcsrchr(p, L'\\') ||
        lstrcmpiW(wcsrchr(p, L'\\') + 1, L"d3d11.dll")) {
        return;
    }
    BYTE *fn;
    if (!m || vt[3] == (void *)warp_esc_hook) {
        return;
    }
    /* an adjustor thunk (sub/add rcx, imm8|imm32; jmp rel32) in front of CDevice::WarpEscape */
    fn = (BYTE *)vt[3];
    if (fn[0] == 0x48 && (fn[1] == 0x83 || fn[1] == 0x81) && (fn[2] == 0xE9 || fn[2] == 0xC1)) {
        int il = fn[1] == 0x83 ? 1 : 4;
        BYTE *j = fn + 3 + il;
        if (j[0] == 0xE9) {
            fn = j + 5 + *(INT32 *)(j + 1);
        }
    }
    if (fn != (BYTE *)m + 0x6EE54 && fn != (BYTE *)m + 0x6F0D8) {
        return;
    }
    if (memcmp(fn, sig, sizeof sig)) {
        slog("[dx] WARP escape guard: prologue differs, not installed");
        return;
    }
    n = GetSystemDirectoryW(s, MAX_PATH);
    /* Win7's own d3d11 only */
    if (!n || _wcsnicmp(p, s, n)) {
        slog("[dx] WARP escape guard: d3d11 is %ls, not installed", p);
        return;
    }
    if (g_warp_esc_real && g_warp_esc_real != (PWESC_)vt[3]) {
        return;
    }
    if (VirtualProtect(&vt[3], sizeof(void *), PAGE_READWRITE, &old)) {
        g_warp_esc_real = (PWESC_)vt[3];
        vt[3] = (void *)warp_esc_hook;
        VirtualProtect(&vt[3], sizeof(void *), old, &old);
        slog("[dx] WARP escape guard installed (d3d11 CDevice::WarpEscape, vtable %p)", (void *)vt);
    } else {
        slog("[dx] WARP escape guard: VirtualProtect failed %lu", GetLastError());
    }
}
static HRESULT WINAPI dev_qi_hook(void *self, REFIID r, void **o)
{
    HRESULT hr;
    if (dx_is_dev123(r)) {
        return dx_upgrade_dev(self, o);
    }
    /* Never let Win7 answer {26C5DC23}: on a WARP device D2D's call into its object jumped to garbage. */
    if (IsEqualGUID(r, &IID_DXGIPriv26_)) {
        return dx_probe26(self, o);
    }
    /* IDXGIDevice2 asked of the D3D11 device (WinUI 3's EnqueueSetEvent): the DXGI tear-off */
    if (IsEqualGUID(r, &IID_DXGIDevice2_) && !dx_caller_is_system(__builtin_return_address(0))) {
        void *dx = NULL;
        if (SUCCEEDED(g_qi_dev(self, &IID_DXGIDevice_, &dx)) && dx) {
            hr = dx_upgrade_dxgi(dx, o);
            dx_release_real(dx);
            return hr;
        }
    }
    hr = g_qi_dev(self, r, o);
    if (SUCCEEDED(hr) && o && *o) {
        dx_guard_warp_escape(*o);
    }
    /* IDXGIDevice3 asked of the D3D11 device (WinUI 3 dcompi CDxDevice::Initialize): the DXGI device's tear-off */
    if (hr == E_NOINTERFACE && IsEqualGUID(r, &IID_DXGIDevice3_)) {
        void *dx = NULL;
        if (SUCCEEDED(g_qi_dev(self, &IID_DXGIDevice_, &dx)) && dx) {
            hr = dx_upgrade_dxgi(dx, o);
            dx_release_real(dx);
            return hr;
        }
    }
    if (FAILED(hr)) {
        dx_qimiss("D3D11 device", r, hr, __builtin_return_address(0));
    }
    return hr;
}
static HRESULT WINAPI ctx_qi_hook(void *self, REFIID r, void **o)
{
    if (dx_is_ctx123(r)) {
        return dx_upgrade_ctx(self, o);
    }
    return g_qi_ctx(self, r, o);
}
static int dx_patch(void *obj, PQI_ *orig, PQI_ hook)
{
    void **vt = WXR_VTBL(obj);
    DWORD old;
    /* One original per hook, but several vtables can share it: D2D's single-threaded device has its own context
       vtable, which needs ID3D11DeviceContext3 too. */
    if (vt[0] == (void *)hook) {
        return 1;
    }
    if (*orig && vt[0] != (void *)*orig) {
        static LONG n;
        if (InterlockedIncrement(&n) <= 4) {
            slog("[dx] vtable %p: a different QueryInterface %p, not hooked", (void *)vt, vt[0]);
        }
        return 0;
    }
    if (!VirtualProtect(&vt[0], sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    *orig = (PQI_)vt[0];
    vt[0] = (void *)hook;
    VirtualProtect(&vt[0], sizeof(void *), old, &old);
    return 1;
}
static void dx_patch_slot(void *obj, int k, void **orig, void *hook)
{
    void **vt = WXR_VTBL(obj);
    DWORD old;
    if (*orig || vt[k] == hook) {
        return;
    }
    if (VirtualProtect(&vt[k], sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) {
        *orig = vt[k];
        vt[k] = hook;
        VirtualProtect(&vt[k], sizeof(void *), old, &old);
    }
}
/* Win7's d3d11 objects have per-object vtables (heap copies): patch this object's slot too when it still holds the
   same original */
static void dx_patch_slot_each(void *obj, int k, void **orig, void *hook)
{
    void **vt = WXR_VTBL(obj);
    DWORD old;
    if (vt[k] == hook) {
        return;
    }
    if (*orig && vt[k] != *orig) {
        return;
    }
    if (VirtualProtect(&vt[k], sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) {
        if (!*orig) {
            *orig = vt[k];
        }
        vt[k] = hook;
        VirtualProtect(&vt[k], sizeof(void *), old, &old);
    }
}
/* NT-handle sharing (Win8+) over legacy shared handles, within this process only (WinUI 3 marshal.dll <-> dwmcorei).
   CreateSharedHandle returns a small page-file section holding a magic and the legacy handle, so duplicates and
   CloseHandle work; OpenSharedResource1 maps it and opens the legacy handle. */
#define DX_NTSH_MAGIC 0x48535455u /* "UTSH" */
typedef struct {
    UINT magic;
    UINT pad;
    ULONGLONG legacy;
} DxNtShare_;
static const GUID IID_DXGIResource_ = {0x035f3ab4, 0x482e, 0x4e50, {0xb4, 0x1f, 0x8a, 0x7f, 0x8b, 0xd8, 0x96, 0x0b}};
static const GUID IID_DXGIResource1_ = {0x30961379, 0x4609, 0x4a41, {0x99, 0x8e, 0x54, 0xfe, 0x56, 0x7e, 0xe0, 0xc1}};
static const GUID IID_DXGISurface2_ = {0xaba496dd, 0xb617, 0x4cb8, {0xa8, 0x66, 0xbc, 0x44, 0xd7, 0xeb, 0x1f, 0xa2}};
static const GUID IID_DXGISurface1_ = {0x4ae63092, 0x6327, 0x4c1b, {0x80, 0xae, 0xbf, 0xe1, 0x2e, 0xa3, 0x2b, 0x86}};
static const void *g_dxrt_vt[14];
static HRESULT WINAPI dxrt_qi(DxT *t, REFIID r, void **o)
{
    if (IsEqualGUID(r, &IID_DXGIResource1_)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    return wxr_QueryInterface(t->real, r, o);
}
/* CreateSubresourceSurface (Win8): subresource 0 is the texture's own surface */
static HRESULT WINAPI dxrt_subsurf(DxT *t, UINT i, void **o)
{
    HRESULT hr;
    static LONG nl;
    if (!o) {
        return E_INVALIDARG;
    }
    *o = NULL;
    if (i != 0) {
        if (InterlockedIncrement(&nl) <= 8) {
            slog("[dx] IDXGIResource1::CreateSubresourceSurface(%u) refused (only subresource 0)", i);
        }
        return E_NOTIMPL;
    }
    hr = wxr_QueryInterface(t->real, &IID_DXGISurface2_, o);
    if (FAILED(hr)) {
        hr = wxr_QueryInterface(t->real, &IID_DXGISurface1_, o);
    }
    if (InterlockedIncrement(&nl) <= 4) {
        slog("[dx] IDXGIResource1::CreateSubresourceSurface(0) -> the texture's surface 0x%08lX", (unsigned long)hr);
    }
    return hr;
}
static HRESULT WINAPI dxrt_create_shared(DxT *t, const SECURITY_ATTRIBUTES *sa, DWORD access, const WCHAR *name,
                                         HANDLE *out)
{
    HANDLE legacy = NULL, sec;
    DxNtShare_ *v;
    HRESULT hr;
    (void)access;
    if (!out) {
        return E_INVALIDARG;
    }
    *out = NULL;
    hr = dxgi_res_GetSharedHandle(t->real, &legacy);
    if (FAILED(hr) || !legacy) {
        slog("[dx] CreateSharedHandle: texture has no legacy shared handle (0x%08lX)", (unsigned long)hr);
        return FAILED(hr) ? hr : E_INVALIDARG;
    }
    sec = CreateFileMappingW(INVALID_HANDLE_VALUE, (SECURITY_ATTRIBUTES *)sa, PAGE_READWRITE, 0, sizeof *v, name);
    if (!sec) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    v = (DxNtShare_ *)MapViewOfFile(sec, FILE_MAP_WRITE, 0, 0, sizeof *v);
    if (!v) {
        CloseHandle(sec);
        return E_OUTOFMEMORY;
    }
    v->magic = DX_NTSH_MAGIC;
    v->legacy = (ULONGLONG)(ULONG_PTR)legacy;
    UnmapViewOfFile(v);
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 5) {
            slog("[dx] CreateSharedHandle -> %p (legacy %p)", (void *)sec, (void *)legacy);
        }
    }
    *out = sec;
    return S_OK;
}
static int dx_ntshare_legacy(HANDLE h, HANDLE *legacy)
{
    DxNtShare_ *v = h ? (DxNtShare_ *)MapViewOfFile(h, FILE_MAP_READ, 0, 0, sizeof *v) : NULL;
    int ok = 0;
    if (v) {
        if (v->magic == DX_NTSH_MAGIC) {
            *legacy = (HANDLE)(ULONG_PTR)v->legacy;
            ok = 1;
        }
        UnmapViewOfFile(v);
    }
    return ok;
}
static void dxr_tables(void)
{
    static LONG done;
    int k;
    if (InterlockedCompareExchange(&done, 1, 0)) {
        return;
    }
    for (k = 3; k < 12; k++) {
        g_dxrt_vt[k] = dxfwd_tab[k];
    }
    g_dxrt_vt[0] = (void *)dxrt_qi;
    g_dxrt_vt[1] = (void *)dxt_ar;
    g_dxrt_vt[2] = (void *)dxt_rl;
    g_dxrt_vt[12] = (void *)dxrt_subsurf;
    g_dxrt_vt[13] = (void *)dxrt_create_shared;
}
/* textures' QueryInterface (shared vtable of Win7 d3d11's texture class): IDXGIResource1 */
static HRESULT WINAPI tex_qi_hook(void *self, REFIID r, void **o)
{
    HRESULT hr = g_qi_tex(self, r, o);
    void *res = NULL;
    /* Win7's own IDXGIResource1 (Platform Update) answers CreateSharedHandle with E_NOTIMPL: always hand out ours */
    if (!IsEqualGUID(r, &IID_DXGIResource1_)) {
        return hr;
    }
    if (SUCCEEDED(hr) && o && *o) {
        dx_release_real(*o);
        *o = NULL;
    }
    if (SUCCEEDED(g_qi_tex(self, &IID_DXGIResource_, &res)) && res) {
        dxr_tables();
        return dx_new(g_dxrt_vt, res, o, "IDXGIResource1 tear-off");
    }
    return E_NOINTERFACE;
}
/* ID3D11Device1::OpenSharedResource1 (slot 48) / the device's OpenSharedResource (slot 28) with one of our handles */
static HRESULT dx_open_shared1(void *dev, HANDLE h, REFIID r, void **o)
{
    HANDLE legacy;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!dx_ntshare_legacy(h, &legacy)) {
        slog("[dx] OpenSharedResource1(%p): not a handle of ours", (void *)h);
        return E_INVALIDARG;
    }
    return d3d_dev_OpenSharedResource(dev, legacy, r, o);
}
static HRESULT WINAPI devt_open_shared1(DxT *t, HANDLE h, REFIID r, void **o)
{
    return dx_open_shared1(t->real, h, r, o);
}
/* the real device's CreateTexture2D (slot 5): callers holding the plain ID3D11Device bypass the tear-off */
typedef HRESULT(WINAPI *PTEX2D_)(void *, const void *, const void *, void **);
static PTEX2D_ g_real_tex2d;
static HRESULT WINAPI real_tex2d_hook(void *self, const TexDesc_ *d, const void *init, void **o)
{
    TexDesc_ tmp;
    HRESULT hr = g_real_tex2d(self, dx_tex_fix(d, &tmp), init, o);
    if (FAILED(hr) && d) {
        DXFAIL("real CreateTexture2D %ux%u fmt %u usage %u bind 0x%x cpu 0x%x misc 0x%x -> 0x%08lX", d->w, d->h, d->fmt,
               d->usage, d->bind, d->cpu, d->misc, (unsigned long)hr);
        if (hr == (HRESULT)0x887A0005) {
            DXFAIL("device %p removed, reason 0x%08lX", self, (unsigned long)d3d_dev_GetDeviceRemovedReason(self));
        }
    }
    /* textures shared by NT handle get IDXGIResource1 */
    if (SUCCEEDED(hr) && o && *o && d && (d->misc & 0x800)) {
        int ok = dx_patch(*o, &g_qi_tex, tex_qi_hook);
        slog("[dx] NT-shared texture %p (vtbl %p): QI hook %s", *o, (void *)WXR_VTBL(*o), ok ? "on" : "FAILED");
    }
    return hr;
}
/* IDXGIAdapter2/3/4 over Win7's IDXGIAdapter1 (WinUI 3's dwmcorei calls GetDesc3). Slots 3..10 go to the real
   adapter; GetDesc2/3 = DESC1 plus zero preemption granularities; event registrations are inert;
   QueryVideoMemoryInfo reports the adapter's memory as budget with nothing in use. */
static const GUID IID_DXGIAdapter1_ = {0x29038f61, 0x3839, 0x4626, {0x91, 0xfd, 0x08, 0x68, 0x79, 0x01, 0x1a, 0x05}};
static const GUID IID_DXGIAdapter3_ = {0x645967a4, 0x1392, 0x4310, {0xa7, 0x98, 0x80, 0x53, 0xce, 0x3e, 0x93, 0xfd}};
static const GUID IID_DXGIAdapter4_ = {0x3c8d99d1, 0x4fbf, 0x4181, {0xa8, 0x2c, 0xaf, 0x66, 0xbf, 0x7b, 0xd2, 0x4e}};
static const GUID IID_DXGIAdapter2_ = {0x0aa1ae0a, 0xfa0e, 0x4b84, {0x86, 0x44, 0xe0, 0x5f, 0xf8, 0xe5, 0xac, 0xb5}};
static const void *g_adpt_vt[19];
static PQI_ g_qi_adp;
static HRESULT WINAPI adpt_qi(DxT *t, REFIID r, void **o)
{
    if (IsEqualGUID(r, &IID_DXGIAdapter2_) || IsEqualGUID(r, &IID_DXGIAdapter3_) ||
        IsEqualGUID(r, &IID_DXGIAdapter4_)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    return wxr_QueryInterface(t->real, r, o);
}
/* GetDesc2 / GetDesc3: DXGI_ADAPTER_DESC1 (312 bytes, Flags at 304) + 2 UINTs at 308/312 */
static HRESULT WINAPI adpt_desc23(DxT *t, BYTE *d)
{
    BYTE d1[320];
    HRESULT hr;
    if (!d) {
        return E_INVALIDARG;
    }
    memset(d1, 0, sizeof d1);
    hr = dxgi_adapter1_GetDesc1(t->real, d1);
    if (FAILED(hr)) {
        return hr;
    }
    memcpy(d, d1, 308);
    *(UINT *)(d + 308) = 0;
    *(UINT *)(d + 312) = 0;
    return S_OK;
}
static HRESULT WINAPI adpt_reg(DxT *t, HANDLE ev, DWORD *cookie)
{
    static LONG c;
    (void)t;
    (void)ev;
    if (!cookie) {
        return E_INVALIDARG;
    }
    *cookie = (DWORD)InterlockedIncrement(&c);
    return S_OK;
}
static void WINAPI adpt_unreg(DxT *t, DWORD cookie)
{
    (void)t;
    (void)cookie;
}
static HRESULT WINAPI adpt_memInfo(DxT *t, UINT node, UINT group, UINT64 *info)
{
    BYTE d1[320];
    (void)node;
    if (!info) {
        return E_INVALIDARG;
    }
    memset(info, 0, 4 * sizeof(UINT64));
    memset(d1, 0, sizeof d1);
    if (SUCCEEDED(dxgi_adapter1_GetDesc1(t->real, d1))) {
        SIZE_T ded = *(SIZE_T *)(d1 + 272), shr = *(SIZE_T *)(d1 + 288);
        info[0] = group == 0 ? (UINT64)ded : (UINT64)shr;
        /* Budget, CurrentUsage 0, AvailableForReservation, CurrentReservation 0 */
        info[2] = info[0] / 2;
    }
    return S_OK;
}
static HRESULT WINAPI adpt_reserve(DxT *t, UINT node, UINT group, UINT64 bytes)
{
    (void)t;
    (void)node;
    (void)group;
    (void)bytes;
    return S_OK;
}
static void adpt_tables(void)
{
    static LONG done;
    int k;
    if (InterlockedCompareExchange(&done, 1, 0)) {
        return;
    }
    for (k = 3; k < 11; k++) {
        g_adpt_vt[k] = dxfwd_tab[k];
    }
    g_adpt_vt[0] = (void *)adpt_qi;
    g_adpt_vt[1] = (void *)dxt_ar;
    g_adpt_vt[2] = (void *)dxt_rl;
    g_adpt_vt[11] = (void *)adpt_desc23;
    g_adpt_vt[12] = (void *)adpt_reg;
    g_adpt_vt[13] = (void *)adpt_unreg;
    g_adpt_vt[14] = (void *)adpt_memInfo;
    g_adpt_vt[15] = (void *)adpt_reserve;
    g_adpt_vt[16] = (void *)adpt_reg;
    g_adpt_vt[17] = (void *)adpt_unreg;
    g_adpt_vt[18] = (void *)adpt_desc23;
}
static HRESULT WINAPI adp_qi_hook(void *self, REFIID r, void **o)
{
    HRESULT hr = g_qi_adp(self, r, o);
    void *a1 = NULL;
    if (hr != E_NOINTERFACE || !(IsEqualGUID(r, &IID_DXGIAdapter3_) || IsEqualGUID(r, &IID_DXGIAdapter4_))) {
        return hr;
    }
    if (FAILED(g_qi_adp(self, &IID_DXGIAdapter1_, &a1)) || !a1) {
        return hr;
    }
    adpt_tables();
    return dx_new(g_adpt_vt, a1, o, "IDXGIAdapter4 tear-off over IDXGIAdapter1");
}
/* the QueryInterface of Win7's adapter vtable (shared by all adapters) is hooked the first time an adapter passes
   through the layer */
static void dx_hook_adapter(void *a)
{
    if (a) {
        dx_patch(a, &g_qi_adp, adp_qi_hook);
    }
}
/* IDXGIResource1::CreateSubresourceSurface (slot 12) is E_NOTIMPL on Win7, and dwmcorei needs it every frame.
   Subresource 0 is answered with the texture's own IDXGISurface2 (or 1), patched in Win7's shared resource vtable. */
typedef HRESULT(WINAPI *PSUBSURF_)(void *, UINT, void **);
static PSUBSURF_ g_real_subsurf;
static HRESULT WINAPI subsurf_hook(void *self, UINT index, void **out)
{
    HRESULT hr = g_real_subsurf(self, index, out), h2;
    static LONG nl;
    if (SUCCEEDED(hr) || !out || index != 0) {
        if (FAILED(hr) && InterlockedIncrement(&nl) <= 8) {
            slog("[dx] CreateSubresourceSurface(%u) -> 0x%08lX (not emulated)", index, (unsigned long)hr);
        }
        return hr;
    }
    h2 = wxr_QueryInterface(self, &IID_DXGISurface2_, out);
    if (FAILED(h2)) {
        h2 = wxr_QueryInterface(self, &IID_DXGISurface1_, out);
    }
    if (InterlockedIncrement(&nl) <= 4) {
        slog("[dx] CreateSubresourceSurface(0): Win7 0x%08lX -> the texture's own surface 0x%08lX", (unsigned long)hr,
             (unsigned long)h2);
    }
    return h2;
}
static void dx_hook_subsurf(void *dev)
{ /* dev: Win7's real ID3D11Device */
    TexDesc_ d = {1, 1, 1, 1, 87 /* B8G8R8A8 */, 1, 0, 0 /* DEFAULT */, 0x8 /* SHADER_RESOURCE */, 0, 0};
    void *tex = NULL, *res = NULL;
    if (g_real_subsurf) {
        return;
    }
    if (FAILED(d3d_dev_CreateTexture2D(dev, &d, NULL, &tex)) || !tex) {
        return;
    }
    if (SUCCEEDED(wxr_QueryInterface(tex, &IID_DXGIResource1_, &res)) && res) {
        dx_patch_slot(res, 12, (void **)&g_real_subsurf, (void *)subsurf_hook);
        slog("[dx] IDXGIResource1::CreateSubresourceSurface hook %s (vtable %p)",
             g_real_subsurf ? "installed" : "NOT installed", *(void **)res);
        dx_release_real(res);
    } else {
        slog("[dx] CreateSubresourceSurface hook: no IDXGIResource1 on a test texture");
    }
    dx_release_real(tex);
}
/* GetDeviceRemovedReason (slot 39): S_OK while the device is removed and no hardware device can be made yet. XAML
   rebuilds its adapters when it sees the loss, which fails while Win7 lists none, so the app keeps its last picture
   until the GPU is back. dcomp reads the real reason (WxrDx_RealRemovedReason). */
typedef HRESULT(WINAPI *PGDRR_)(void *);
static PGDRR_ g_real_gdrr;
static HRESULT WINAPI gdrr_hook(void *dev)
{
    HRESULT hr = g_real_gdrr(dev);
    return hr != S_OK && !dx_gpu_ready() ? S_OK : hr;
}
__declspec(dllexport) HRESULT WINAPI WxrDx_RealRemovedReason(void *dev)
{ /* dev: an ID3D11Device */
    return !dev ? E_POINTER : g_real_gdrr ? g_real_gdrr(dev) : d3d_dev_GetDeviceRemovedReason(dev);
}
static void dx_hook_device(void *dev)
{
    void *dxgi = NULL, *ctx = NULL;
    PQI_ qi;
    if (!dev) {
        return;
    }
    dx_tables();
    qi = WXR_SLOT(dev, 0, PQI_);
    if (SUCCEEDED(qi(dev, &IID_DXGIDevice_, &dxgi)) && dxgi) {
        void *ad = NULL;
        dx_patch(dxgi, &g_qi_dxgi, dxgi_qi_hook);
        if (SUCCEEDED(dxgi_dev_GetAdapter(dxgi, &ad)) && ad) {
            dx_hook_adapter(ad);
            dx_release_real(ad);
        }
        dx_release_real(dxgi);
    }
    d3d_dev_GetImmediateContext(dev, &ctx);
    if (ctx) {
        slog("[dx] device %p immediate context %p (vtbl %p)", dev, ctx, *(void **)ctx);
        dx_patch(ctx, &g_qi_ctx, ctx_qi_hook);
        dx_release_real(ctx);
    }
    dx_patch_slot(dev, 5, (void **)&g_real_tex2d, (void *)real_tex2d_hook);
    dx_patch_slot_each(dev, 39, (void **)&g_real_gdrr, (void *)gdrr_hook);
    dx_hook_subsurf(dev);
    if (dx_patch(dev, &g_qi_dev, dev_qi_hook)) {
        static LONG once;
        if (!InterlockedExchange(&once, 1)) {
            slog("[dx] hooked QueryInterface of the DXGI device, D3D11 device and immediate context (11.2/11.3 "
                 "tear-offs)");
        }
    }
}

/* IDXGIFactory3..7 over Win7's IDXGIFactory2 (DXGI 1.2): WinUI 3's dwmcorei asks for IDXGIFactory7. Slots 3..24 go
   to the real factory; 25 GetCreationFlags, 26 EnumAdapterByLuid, 27 EnumWarpAdapter, 28 CheckFeatureSupport, 29
   EnumAdapterByGpuPreference, 30/31 adapters-changed events. */
static const GUID IID_DXGIFactory2_ = {0x50c83a1c, 0xe072, 0x4c48, {0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0xa6, 0xd0}};
static const GUID g_dxf_iids[5] = {/* IDXGIFactory3 */
                                   {0x25483823, 0xcd46, 0x4c7d, {0x86, 0xca, 0x47, 0xaa, 0x95, 0xb8, 0x37, 0xbd}},
                                   /* IDXGIFactory4 */
                                   {0x1bc6ea02, 0xef36, 0x464f, {0xbf, 0x0c, 0x21, 0xca, 0x39, 0xe5, 0x16, 0x8a}},
                                   /* IDXGIFactory5 */
                                   {0x7632e1f5, 0xee65, 0x4dca, {0x87, 0xfd, 0x84, 0xcd, 0x75, 0xf8, 0x83, 0x8d}},
                                   /* IDXGIFactory6 */
                                   {0xc1b6694f, 0xff09, 0x44a9, {0xb0, 0x3c, 0x77, 0x90, 0x0a, 0x0a, 0x1d, 0x17}},
                                   /* IDXGIFactory7 */
                                   {0xa4966eed, 0x76db, 0x44da, {0x84, 0xc1, 0xee, 0x9a, 0x7a, 0xfb, 0x20, 0xa8}}};
static int dxf_is_new(REFIID r)
{
    int i;
    for (i = 0; i < 5; i++) {
        if (IsEqualGUID(r, &g_dxf_iids[i])) {
            return 1;
        }
    }
    return 0;
}
static const void *g_dxft_vt[32];
static HRESULT WINAPI dxft_qi(DxT *t, REFIID r, void **o)
{
    if (dxf_is_new(r) || IsEqualGUID(r, &IID_DXGIFactory2_)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    return wxr_QueryInterface(t->real, r, o);
}
static UINT WINAPI dxft_flags(DxT *t)
{
    (void)t;
    return 0;
}
/* adapter i (EnumAdapters1, slot 12) as riid */
static HRESULT dxft_adapter(DxT *t, UINT i, REFIID riid, void **o)
{
    void *a = NULL;
    HRESULT hr = dxgi_fac1_EnumAdapters1(t->real, i, &a);
    if (FAILED(hr)) {
        return hr;
    }
    hr = wxr_QueryInterface(a, riid, o);
    dx_release_real(a);
    if (FAILED(hr)) {
        char g[48];
        guid_str(riid, g);
        slog("[dx] adapter %u QI %s -> 0x%08lX", i, g, (unsigned long)hr);
    }
    return hr;
}
static HRESULT WINAPI dxft_by_luid(DxT *t, LUID luid, REFIID riid, void **o)
{
    UINT i;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    for (i = 0; i < 16; i++) {
        void *a = NULL;
        BYTE d[320];
        if (FAILED(dxgi_fac1_EnumAdapters1(t->real, i, &a))) {
            break;
        }
        /* DXGI_ADAPTER_DESC1: AdapterLuid at 296 */
        if (SUCCEEDED(dxgi_adapter1_GetDesc1(a, d)) && !memcmp(d + 296, &luid, sizeof luid)) {
            dx_release_real(a);
            return dxft_adapter(t, i, riid, o);
        }
        dx_release_real(a);
    }
    slog("[dx] EnumAdapterByLuid(%08lx:%08lx): no such adapter", (unsigned long)luid.HighPart,
         (unsigned long)luid.LowPart);
    return 0x887A0002; /* DXGI_ERROR_NOT_FOUND */
}
static HRESULT WINAPI dxft_warp(DxT *t, REFIID riid, void **o)
{
    (void)t;
    (void)riid;
    if (o) {
        *o = NULL;
    }
    dx_log("EnumWarpAdapter: none");
    return 0x887A0002;
}
/* ALLOW_TEARING: FALSE */
static HRESULT WINAPI dxft_feature(DxT *t, UINT f, void *data, UINT size)
{
    (void)t;
    (void)f;
    if (data && size) {
        memset(data, 0, size);
    }
    return S_OK;
}
static HRESULT WINAPI dxft_by_pref(DxT *t, UINT i, UINT pref, REFIID riid, void **o)
{
    (void)pref;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    return dxft_adapter(t, i, riid, o);
}
static HRESULT WINAPI dxft_reg_changed(DxT *t, HANDLE ev, DWORD *cookie)
{
    static LONG c;
    (void)t;
    (void)ev;
    if (!cookie) {
        return E_INVALIDARG;
    }
    *cookie = (DWORD)InterlockedIncrement(&c);
    return S_OK;
}
static HRESULT WINAPI dxft_unreg_changed(DxT *t, DWORD cookie)
{
    (void)t;
    (void)cookie;
    return S_OK;
}
/* swap chains: log failures (CreateSwapChainForHwnd 15, ForComposition 24) */
static HRESULT WINAPI dxft_sc_hwnd(DxT *t, void *dev, HWND h, const UINT *desc, const void *fs, void *out, void **sc)
{
    HRESULT hr = dxgi_fac2_CreateSwapChainForHwnd(t->real, dev, h, desc, fs, out, sc);
    slog("[dx] CreateSwapChainForHwnd(%p, %ux%u fmt %u buffers %u effect %u flags 0x%x) -> 0x%08lX", (void *)h,
         desc ? desc[0] : 0, desc ? desc[1] : 0, desc ? desc[2] : 0, desc ? desc[7] : 0, desc ? desc[9] : 0,
         desc ? desc[11] : 0, (unsigned long)hr);
    return hr;
}
static HRESULT WINAPI dxft_sc_comp(DxT *t, void *dev, const UINT *desc, void *out, void **sc)
{
    HRESULT hr = dxgi_fac2_CreateSwapChainForComposition(t->real, dev, desc, out, sc);
    slog("[dx] CreateSwapChainForComposition(%ux%u fmt %u buffers %u effect %u alpha %u flags 0x%x) -> 0x%08lX (caller "
         "%p)",
         desc ? desc[0] : 0, desc ? desc[1] : 0, desc ? desc[2] : 0, desc ? desc[7] : 0, desc ? desc[9] : 0,
         desc ? desc[10] : 0, desc ? desc[11] : 0, (unsigned long)hr, __builtin_return_address(0));
    return hr;
}
/* EnumAdapters (7) / EnumAdapters1 (12): the adapter's QueryInterface is hooked (IDXGIAdapter3/4 tear-off) */
static HRESULT WINAPI dxft_enum0(DxT *t, UINT i, void **o)
{
    HRESULT hr = dxgi_fac_EnumAdapters(t->real, i, o);
    if (SUCCEEDED(hr) && o) {
        dx_hook_adapter(*o);
    }
    return hr;
}
static HRESULT WINAPI dxft_enum1(DxT *t, UINT i, void **o)
{
    HRESULT hr = dxgi_fac1_EnumAdapters1(t->real, i, o);
    if (SUCCEEDED(hr) && o) {
        dx_hook_adapter(*o);
    }
    return hr;
}
static void dxf_tables(void)
{
    static LONG done;
    int k;
    if (InterlockedCompareExchange(&done, 1, 0)) {
        return;
    }
    for (k = 3; k < 25; k++) {
        g_dxft_vt[k] = dxfwd_tab[k];
    }
    g_dxft_vt[7] = (void *)dxft_enum0;
    g_dxft_vt[12] = (void *)dxft_enum1;
    g_dxft_vt[15] = (void *)dxft_sc_hwnd;
    g_dxft_vt[24] = (void *)dxft_sc_comp;
    g_dxft_vt[0] = (void *)dxft_qi;
    g_dxft_vt[1] = (void *)dxt_ar;
    g_dxft_vt[2] = (void *)dxt_rl;
    g_dxft_vt[25] = (void *)dxft_flags;
    g_dxft_vt[26] = (void *)dxft_by_luid;
    g_dxft_vt[27] = (void *)dxft_warp;
    g_dxft_vt[28] = (void *)dxft_feature;
    g_dxft_vt[29] = (void *)dxft_by_pref;
    g_dxft_vt[30] = (void *)dxft_reg_changed;
    g_dxft_vt[31] = (void *)dxft_unreg_changed;
}
/* Win7's own factory is handed out for IDXGIFactory/IDXGIFactory1, with its swap-chain creators patched in its
   shared vtable. Flip-model swap chains Win7 refuses become blt model: FLIP_SEQUENTIAL -> SEQUENTIAL, FLIP_DISCARD
   -> DISCARD, scaling NONE/ASPECT -> STRETCH, ALLOW_TEARING and FRAME_LATENCY_WAITABLE_OBJECT dropped (refused, bgfx
   in Minecraft falls back to OpenGL). */
typedef HRESULT(WINAPI *PSC0_)(void *, void *, UINT *, void **);
typedef HRESULT(WINAPI *PSC1_)(void *, void *, HWND, const UINT *, const void *, void *, void **);
static PSC0_ g_sc0_real;
static PSC1_ g_sc1_real;

static UINT dx_blt_effect(UINT e)
{
    return e == 3 ? 1 : e == 4 ? 0 : e;
}
static HRESULT WINAPI sc0_hook(void *f, void *dev, UINT *d, void **sc)
{
    /* DXGI_SWAP_CHAIN_DESC: BufferCount @40, SwapEffect @60, Flags @64 (bytes) */
    BYTE tmp[72];
    const BYTE *in = (const BYTE *)d;
    HRESULT hr;
    UINT e0 = 0, f0 = 0;
    if (d) {
        memcpy(tmp, d, sizeof tmp);
        e0 = *(UINT *)(tmp + 60);
        f0 = *(UINT *)(tmp + 64);
        *(UINT *)(tmp + 60) = dx_blt_effect(e0);
        *(UINT *)(tmp + 64) &= ~0x840u;
        in = tmp;
    }
    hr = g_sc0_real(f, dev, (UINT *)in, sc);
    slog("[dx] CreateSwapChain(%ux%u fmt %u buffers %u effect %u->%u flags 0x%x->0x%x) -> 0x%08lX", d ? d[0] : 0,
         d ? d[1] : 0, d ? d[4] : 0, d ? *(UINT *)((BYTE *)d + 40) : 0, e0, in ? *(UINT *)(in + 60) : 0, f0,
         in ? *(UINT *)(in + 64) : 0, (unsigned long)hr);
    return hr;
}
static HRESULT WINAPI sc1_hook(void *f, void *dev, HWND h, const UINT *d, const void *fs, void *out, void **sc)
{
    /* DXGI_SWAP_CHAIN_DESC1 as UINT[12]: [7] BufferCount, [8] Scaling, [9] SwapEffect, [10] AlphaMode, [11] Flags */
    UINT tmp[12];
    const UINT *in = d;
    HRESULT hr;
    if (d) {
        memcpy(tmp, d, sizeof tmp);
        tmp[9] = dx_blt_effect(d[9]);
        if (tmp[8] != 0 && d[9] >= 3) {
            tmp[8] = 0;
        }
        tmp[11] &= ~0x840u;
        in = tmp;
    }
    hr = g_sc1_real(f, dev, h, in, fs, out, sc);
    slog("[dx] CreateSwapChainForHwnd(%p, %ux%u fmt %u buffers %u scaling %u effect %u->%u flags 0x%x->0x%x) -> "
         "0x%08lX",
         (void *)h, d ? d[0] : 0, d ? d[1] : 0, d ? d[2] : 0, d ? d[7] : 0, d ? d[8] : 0, d ? d[9] : 0, in ? in[9] : 0,
         d ? d[11] : 0, in ? in[11] : 0, (unsigned long)hr);
    return hr;
}
/* CreateSwapChainForComposition (slot 24) is always DXGI_ERROR_UNSUPPORTED on Win7 (Paint 11 recursed on it until
   its stack overflowed). The swap chain is made for a hidden window instead: a real IDXGISwapChain1 the app can
   render into and present. */
typedef HRESULT(WINAPI *PSC2_)(void *, void *, const UINT *, void *, void **);
static PSC2_ g_sc2_real;
/* The stand-in as IDXGISwapChain2/3/4 (composition swap chains are used through them). Slots 0-28 go to Win7's swap
   chain. real must stay at +8 (the thunks read it). */
typedef struct ScT {
    const void *const *vt;
    void *real;
    LONG ref;
    HWND wnd;
    UINT srcw, srch, latency;
    float mtx[6];
    /* the share dcomp draws from (WxrSwapChainShare): each Present copies the back buffer into a keyed-mutex shared
       texture (key 0 = ours to write, 1 = dcomp's to read), then calls dcomp back */
    UINT alpha, fmt0;
    CRITICAL_SECTION cs;
    int share; /* dcomp has asked for it (log) */
    void *shtex, *shkm;
    HANDLE shh;
    UINT shw, shhgt, shfmt;
    volatile LONG frame;
    void(WINAPI *cb)(void *);
    void *cbctx;
} ScT;
static const GUID IID_DXGISwapChain_ = {0x310d36a0, 0xd2e7, 0x4c0a, {0xaa, 0x04, 0x6a, 0x9d, 0x23, 0xb8, 0x88, 0x6a}};
static const GUID IID_DXGISwapChain1_ = {0x790a45f7, 0x0d42, 0x4876, {0x98, 0x3a, 0x0a, 0x55, 0xcf, 0xe6, 0xf4, 0xaa}};
static const GUID IID_DXGISwapChain2_ = {0xa8be2ac4, 0x199f, 0x4946, {0xb3, 0x31, 0x79, 0x59, 0x9f, 0xb9, 0x8d, 0xe7}};
static const GUID IID_DXGISwapChain3_ = {0x94d99bdb, 0xf1f8, 0x4ab0, {0xb2, 0x36, 0x7d, 0xa0, 0x17, 0x0e, 0xda, 0xb1}};
static const GUID IID_DXGISwapChain4_ = {0x3d585d5a, 0xbd4a, 0x489e, {0xb1, 0xf4, 0x3d, 0xbc, 0xb6, 0x45, 0x2f, 0xfb}};
static const GUID IID_DXGIObject_ = {0xaec22fb8, 0x76f3, 0x4639, {0x9b, 0xe0, 0x28, 0xeb, 0x43, 0xa6, 0x7a, 0x2e}};
static const GUID IID_DXGIDevSubObj_ = {0x3d3e0379, 0xf9de, 0x4d58, {0xbb, 0x6c, 0x18, 0xd6, 0x29, 0x92, 0xf1, 0xa6}};
static HRESULT WINAPI sct_qi(ScT *t, REFIID r, void **o)
{
    if (!o) {
        return E_POINTER;
    }
    static const GUID unk = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
    /* {B02D7A1A}: system XAML's SwapChainPanel/SwapChainBackgroundPanel::SetSwapChain only test that a composition
       swap chain answers it (nothing is called through it), and refuse the swap chain otherwise */
    static const GUID xaml_check = {0xb02d7a1a, 0x05e0, 0x4a71, {0x8e, 0xf4, 0x5c, 0x5b, 0xbf, 0x47, 0x50, 0x86}};
    if (IsEqualGUID(r, &unk) || IsEqualGUID(r, &xaml_check) || IsEqualGUID(r, &IID_DXGIObject_) ||
        IsEqualGUID(r, &IID_DXGIDevSubObj_) ||
        IsEqualGUID(r, &IID_DXGISwapChain_) || IsEqualGUID(r, &IID_DXGISwapChain1_) ||
        IsEqualGUID(r, &IID_DXGISwapChain2_) || IsEqualGUID(r, &IID_DXGISwapChain3_) ||
        IsEqualGUID(r, &IID_DXGISwapChain4_)) {
        InterlockedIncrement(&t->ref);
        *o = t;
        return S_OK;
    }
    /* {7652C85A}: a private DXGI swap-chain interface whose layout differs on Win7; dcompi crashed calling into it */
    {
        static const GUID priv = {0x7652c85a, 0x0df5, 0x4567, {0xbc, 0xdd, 0x81, 0x76, 0xa3, 0x32, 0xb9, 0x9b}};
        if (IsEqualGUID(r, &priv)) {
            *o = NULL;
            slog("[dx] composition stand-in QI {7652C85A} (private) -> E_NOINTERFACE (caller %p)",
                 __builtin_return_address(0));
            return E_NOINTERFACE;
        }
    }
    {
        HRESULT hr = wxr_QueryInterface(t->real, r, o);
        char g[48];
        guid_str(r, g);
        slog("[dx] composition stand-in QI %s -> 0x%08lX (caller %p)", g, (unsigned long)hr,
             __builtin_return_address(0));
        return hr;
    }
}
static ULONG WINAPI sct_ar(ScT *t)
{
    return (ULONG)InterlockedIncrement(&t->ref);
}
static void sct_share_free(ScT *t)
{
    if (t->shkm) {
        wxr_Release(t->shkm);
        t->shkm = NULL;
    }
    if (t->shtex) {
        wxr_Release(t->shtex);
        t->shtex = NULL;
    }
    t->shh = NULL;
}
static ULONG WINAPI sct_rl(ScT *t)
{
    LONG n = InterlockedDecrement(&t->ref);
    if (!n) {
        EnterCriticalSection(&t->cs);
        sct_share_free(t);
        LeaveCriticalSection(&t->cs);
        DeleteCriticalSection(&t->cs);
        dx_release_real(t->real);
        if (t->wnd) {
            PostMessageW(t->wnd, WM_CLOSE, 0, 0);
        }
        HeapFree(GetProcessHeap(), 0, t);
    }
    return (ULONG)n;
}
static HRESULT WINAPI sct_set_src(ScT *t, UINT w, UINT h)
{
    if (!w || !h) {
        return E_INVALIDARG;
    }
    t->srcw = w;
    t->srch = h;
    return S_OK;
}
static HRESULT WINAPI sct_get_src(ScT *t, UINT *w, UINT *h)
{
    if (!w || !h) {
        return E_INVALIDARG;
    }
    *w = t->srcw;
    *h = t->srch;
    return S_OK;
}
static HRESULT WINAPI sct_set_lat(ScT *t, UINT n)
{
    if (!n || n > 16) {
        return E_INVALIDARG;
    }
    t->latency = n;
    return S_OK;
}
static HRESULT WINAPI sct_get_lat(ScT *t, UINT *n)
{
    if (!n) {
        return E_INVALIDARG;
    }
    *n = t->latency;
    return S_OK;
}
/* blt presents never block: always signaled; the caller closes it */
static HANDLE WINAPI sct_waitable(ScT *t)
{
    (void)t;
    return CreateEventW(NULL, TRUE, TRUE, NULL);
}
static HRESULT WINAPI sct_set_mtx(ScT *t, const float *m)
{
    if (!m) {
        return E_INVALIDARG;
    }
    memcpy(t->mtx, m, sizeof t->mtx);
    return S_OK;
}
static HRESULT WINAPI sct_get_mtx(ScT *t, float *m)
{
    if (!m) {
        return E_INVALIDARG;
    }
    memcpy(m, t->mtx, sizeof t->mtx);
    return S_OK;
}
/* blt model: buffer 0 is always the one drawn into */
static UINT WINAPI sct_bb_index(ScT *t)
{
    (void)t;
    return 0;
}
/* RGB_FULL_G22_NONE_P709 only */
static HRESULT WINAPI sct_check_cs(ScT *t, UINT cs, UINT *flags)
{
    (void)t;
    if (!flags) {
        return E_INVALIDARG;
    }
    *flags = cs == 0 ? 1 : 0;
    return S_OK;
}
static HRESULT WINAPI sct_set_cs(ScT *t, UINT cs)
{
    (void)t;
    return cs == 0 ? S_OK : 0x887A0004;
}
static HRESULT WINAPI sct_resize1(ScT *t, UINT n, UINT w, UINT h, UINT fmt, UINT flags, const UINT *mask,
                                  IUnknown *const *queues)
{
    HRESULT hr;
    (void)mask;
    (void)queues;
    hr = dxgi_sc_ResizeBuffers(t->real, n, w, h, fmt, flags & ~0x840u);
    if (SUCCEEDED(hr) && w && h) {
        t->srcw = w;
        t->srch = h;
    }
    return hr;
}
/* ResizeBuffers: the source size follows the buffers (SetSourceSize may shrink it again afterwards) */
static HRESULT WINAPI sct_resize(ScT *t, UINT n, UINT w, UINT h, UINT fmt, UINT flags)
{
    HRESULT hr = dxgi_sc_ResizeBuffers(t->real, n, w, h, fmt, flags & ~0x840u);
    slog("[dx] composition swap chain %p: ResizeBuffers(%u, %ux%u, fmt %u) -> 0x%08lX", (void *)t, n, w, h, fmt,
         (unsigned long)hr);
    if (SUCCEEDED(hr) && w && h) {
        t->srcw = w;
        t->srch = h;
    }
    return hr;
}
static HRESULT WINAPI sct_hdr(ScT *t, UINT type, UINT size, void *data)
{
    (void)t;
    (void)size;
    (void)data;
    return type == 0 ? S_OK : 0x887A0004;
}
/* D3D11 by vtable slot (the layer has no D3D headers): ID3D11Texture2D 3 GetDevice, 10 GetDesc; ID3D11Device 5
   CreateTexture2D, 40 GetImmediateContext; ID3D11DeviceContext 47 CopyResource, 57 ResolveSubresource;
   IDXGIKeyedMutex 8 AcquireSync, 9 ReleaseSync; IDXGISwapChain 9 GetBuffer. A D3D11_TEXTURE2D_DESC is 11 UINTs:
   Width Height MipLevels ArraySize Format SampleCount SampleQuality Usage BindFlags CPUAccessFlags MiscFlags. */
static const GUID IID_DXGIKeyedMutex_ = {0x9d8e1289, 0xd7b3, 0x465f, {0x81, 0x26, 0x25, 0x0e, 0x34, 0x9a, 0xf8, 0x5d}};
/* AcquireSync for the next frame: key 0 = dcomp has read the last one, key 1 = nobody has, the new one replaces it.
   Neither: dcomp is copying it now and gives key 0 back at once. */
static int sct_lock_frame(ScT *t)
{
    typedef HRESULT(WINAPI * PAcquire)(void *, UINT64, DWORD);
    PAcquire acquire = WXR_SLOT(t->shkm, 8, PAcquire);
    return acquire(t->shkm, 0, 0) == S_OK || acquire(t->shkm, 1, 0) == S_OK || acquire(t->shkm, 0, 50) == S_OK;
}
/* before the real Present (a DISCARD back buffer is undefined after it): back buffer -> shared texture. Also before
   dcomp shows the swap chain: Photos presents a picture once, and only then puts the panel in the tree. */
static void sct_publish(ScT *t)
{
    void *bb = NULL, *dev = NULL, *cx = NULL;
    UINT d[11];
    EnterCriticalSection(&t->cs);
    if (FAILED(WXR_SLOT(t->real, 9, HRESULT(WINAPI *)(void *, UINT, const GUID *, void **))(t->real, 0,
                                                                                            &IID_D3D11Tex2D_, &bb)) ||
        !bb) {
        goto out;
    }
    WXR_SLOT(bb, 10, void(WINAPI *)(void *, UINT *))(bb, d);
    WXR_SLOT(bb, 3, void(WINAPI *)(void *, void **))(bb, &dev);
    if (!dev) {
        goto out;
    }
    if (!t->shtex || t->shw != d[0] || t->shhgt != d[1] || t->shfmt != d[4]) {
        /* single-sampled, DEFAULT usage, SHADER_RESOURCE | RENDER_TARGET, SHARED_KEYEDMUTEX */
        UINT nd[11] = {d[0], d[1], 1, 1, d[4], 1, 0, 0, 0x28, 0, 0x100};
        HRESULT hr;
        sct_share_free(t);
        hr = WXR_SLOT(dev, 5, HRESULT(WINAPI *)(void *, const UINT *, const void *, void **))(dev, nd, NULL,
                                                                                          &t->shtex);
        if (SUCCEEDED(hr) && t->shtex) {
            void *res = NULL;
            if (SUCCEEDED(wxr_QueryInterface(t->shtex, &IID_DXGIResource_, &res)) && res) {
                dxgi_res_GetSharedHandle(res, &t->shh);
                wxr_Release(res);
            }
            wxr_QueryInterface(t->shtex, &IID_DXGIKeyedMutex_, &t->shkm);
        }
        slog("[dx] composition swap chain %p: shared texture %ux%u fmt %u -> 0x%08lX handle %p", (void *)t, d[0], d[1],
             d[4], (unsigned long)hr, (void *)t->shh);
        if (!t->shh || !t->shkm) {
            sct_share_free(t);
            goto out;
        }
        t->shw = d[0];
        t->shhgt = d[1];
        t->shfmt = d[4];
    }
    if (sct_lock_frame(t)) {
        WXR_SLOT(dev, 40, void(WINAPI *)(void *, void **))(dev, &cx);
        if (cx) {
            if (d[5] > 1) {
                WXR_SLOT(cx, 57, void(WINAPI *)(void *, void *, UINT, void *, UINT, UINT))(cx, t->shtex, 0, bb, 0,
                                                                                         d[4]);
            } else {
                WXR_SLOT(cx, 47, void(WINAPI *)(void *, void *, void *))(cx, t->shtex, bb);
            }
            wxr_Release(cx);
        }
        WXR_SLOT(t->shkm, 9, HRESULT(WINAPI *)(void *, UINT64))(t->shkm, 1);
        InterlockedIncrement(&t->frame);
        if (t->cb) {
            t->cb(t->cbctx);
        }
    }
out:
    if (dev) {
        wxr_Release(dev);
    }
    if (bb) {
        wxr_Release(bb);
    }
    LeaveCriticalSection(&t->cs);
}
static HRESULT WINAPI sct_present(ScT *t, UINT sync, UINT flags)
{
    if (!(flags & 1)) { /* DXGI_PRESENT_TEST */
        sct_publish(t);
    }
    return WXR_SLOT(t->real, 8, HRESULT(WINAPI *)(void *, UINT, UINT))(t->real, sync, flags);
}
static HRESULT WINAPI sct_present1(ScT *t, UINT sync, UINT flags, const void *params)
{
    if (!(flags & 1)) {
        sct_publish(t);
    }
    return WXR_SLOT(t->real, 22, HRESULT(WINAPI *)(void *, UINT, UINT, const void *))(t->real, sync, flags, params);
}
static const void *g_sct_vt[41];
/* dcomp (Visual::SetContent with a composition swap chain): what to draw. cb (with ctx) is called after each
   published frame, cb NULL with the same ctx stops that. h is NULL until the first Present. */
__declspec(dllexport) HRESULT WINAPI WxrSwapChainShare(void *sc, void(WINAPI *cb)(void *), void *ctx, HANDLE *h,
                                                       UINT *w, UINT *hgt, UINT *fmt, UINT *alpha, LONG *frame)
{
    ScT *t = (ScT *)sc;
    if (!t || t->vt != (const void *const *)g_sct_vt) {
        return E_NOINTERFACE;
    }
    EnterCriticalSection(&t->cs);
    if (!t->share) {
        t->share = 1;
        slog("[dx] composition swap chain %p is drawn by dcomp (%ux%u)", (void *)t, t->srcw, t->srch);
    }
    if (cb) {
        t->cb = cb;
        t->cbctx = ctx;
    } else if (ctx && t->cbctx == ctx) {
        t->cb = NULL;
        t->cbctx = NULL;
    }
    if (h) {
        *h = t->shh;
    }
    if (w) {
        *w = t->shh && t->srcw > t->shw ? t->shw : t->srcw;
    }
    if (hgt) {
        *hgt = t->shh && t->srch > t->shhgt ? t->shhgt : t->srch;
    }
    if (fmt) {
        *fmt = t->shh ? t->shfmt : t->fmt0;
    }
    if (alpha) {
        *alpha = t->alpha;
    }
    if (frame) {
        *frame = t->frame;
    }
    LeaveCriticalSection(&t->cs);
    return S_OK;
}
static HRESULT sct_wrap(void *real, HWND wnd, UINT w, UINT h, void **o)
{
    static LONG init;
    ScT *t;
    int k;
    if (!InterlockedCompareExchange(&init, 1, 0)) {
        for (k = 3; k < 29; k++) {
            g_sct_vt[k] = dxfwd_tab[k];
        }
        g_sct_vt[0] = (void *)sct_qi;
        g_sct_vt[1] = (void *)sct_ar;
        g_sct_vt[2] = (void *)sct_rl;
        g_sct_vt[8] = (void *)sct_present;
        g_sct_vt[13] = (void *)sct_resize;
        g_sct_vt[22] = (void *)sct_present1;
        g_sct_vt[29] = (void *)sct_set_src;
        g_sct_vt[30] = (void *)sct_get_src;
        g_sct_vt[31] = (void *)sct_set_lat;
        g_sct_vt[32] = (void *)sct_get_lat;
        g_sct_vt[33] = (void *)sct_waitable;
        g_sct_vt[34] = (void *)sct_set_mtx;
        g_sct_vt[35] = (void *)sct_get_mtx;
        g_sct_vt[36] = (void *)sct_bb_index;
        g_sct_vt[37] = (void *)sct_check_cs;
        g_sct_vt[38] = (void *)sct_set_cs;
        g_sct_vt[39] = (void *)sct_resize1;
        g_sct_vt[40] = (void *)sct_hdr;
        InterlockedExchange(&init, 2);
    }
    while (init != 2) {
        Sleep(0);
    }
    t = (ScT *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *t);
    if (!t) {
        dx_release_real(real);
        return E_OUTOFMEMORY;
    }
    t->vt = g_sct_vt;
    t->real = real;
    t->ref = 1;
    t->wnd = wnd;
    t->srcw = w;
    t->srch = h;
    t->latency = 1;
    t->mtx[0] = 1.0f;
    t->mtx[3] = 1.0f;
    InitializeCriticalSection(&t->cs);
    *o = t;
    return S_OK;
}
static HWND dx_comp_window(UINT w, UINT h)
{
    static ATOM cls;
    HINSTANCE hi = GetModuleHandleW(NULL);
    if (!cls) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = hi;
        wc.lpszClassName = L"WxrCompositionSwapChain";
        cls = RegisterClassW(&wc);
    }
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"WxrCompositionSwapChain", L"", WS_POPUP, 0, 0,
                           w ? (int)w : 1, h ? (int)h : 1, NULL, NULL, hi, NULL);
}
static HRESULT WINAPI sc2_hook(void *f, void *dev, const UINT *d, void *out, void **sc)
{
    HRESULT hr = g_sc2_real(f, dev, d, out, sc);
    UINT tmp[12];
    HWND w;
    if (hr != (HRESULT)0x887A0004 || !d || !sc) {
        return hr;
    }
    memcpy(tmp, d, sizeof tmp);
    /* AlphaMode: window swap chains take UNSPECIFIED only */
    tmp[10] = 0;
    if (!(w = dx_comp_window(d[0], d[1]))) {
        slog("[dx] CreateSwapChainForComposition: no window for the stand-in (%lu)", GetLastError());
        return hr;
    }
    hr = sc1_hook(f, dev, w, tmp, NULL, out, sc);
    if (SUCCEEDED(hr)) {
        void *real = *sc;
        *sc = NULL;
        hr = sct_wrap(real, w, d[0], d[1], sc);
        if (SUCCEEDED(hr)) {
            ((ScT *)*sc)->alpha = d[10];
            ((ScT *)*sc)->fmt0 = d[2];
        }
    }
    slog("[dx] CreateSwapChainForComposition(%ux%u fmt %u alpha %u): Win7 refuses; stand-in on hidden window %p -> "
         "0x%08lX",
         d[0], d[1], d[2], d[10], (void *)w, (unsigned long)hr);
    if (FAILED(hr)) {
        DestroyWindow(w);
    }
    return hr;
}
/* IDXGIFactory1::IsCurrent (slot 13): XAML re-enumerates adapters when its factory is stale and stops rendering for
   good if none is listed (GPU disabled). So "current" until a hardware device can be made again. */
typedef BOOL(WINAPI *PFCUR_)(void *);
static PFCUR_ g_fcur_real;
static BOOL WINAPI fcur_hook(void *f)
{
    BOOL cur = g_fcur_real(f);
    if (!cur && !dx_gpu_ready()) {
        static LONG nl;
        if (InterlockedIncrement(&nl) <= 3) {
            slog("[dx] IDXGIFactory::IsCurrent: stale, but no hardware device can be made yet -> TRUE");
        }
        return TRUE;
    }
    return cur;
}
static void dx_patch_sc(void *anyfactory)
{
    void *f2 = NULL, **vt;
    DWORD old;
    static LONG done;
    if (!anyfactory || done) {
        return;
    }
    if (FAILED(wxr_QueryInterface(anyfactory, &IID_DXGIFactory2_, &f2)) || !f2) {
        return;
    }
    vt = WXR_VTBL(f2);
    if (vt[10] != (void *)sc0_hook && VirtualProtect(&vt[10], 15 * sizeof(void *), PAGE_READWRITE, &old)) {
        g_sc0_real = (PSC0_)vt[10];
        g_sc1_real = (PSC1_)vt[15];
        g_sc2_real = (PSC2_)vt[24];
        g_fcur_real = (PFCUR_)vt[13];
        vt[13] = (void *)fcur_hook;
        vt[10] = (void *)sc0_hook;
        vt[15] = (void *)sc1_hook;
        vt[24] = (void *)sc2_hook;
        VirtualProtect(&vt[10], 15 * sizeof(void *), old, &old);
        InterlockedExchange(&done, 1);
        slog("[dx] Win7 factory swap-chain creators and IsCurrent patched (vtable %p)", (void *)vt);
    }
    dx_release_real(f2);
}
static HRESULT dx_factory(UINT flags, REFIID riid, void **o, int ver)
{
    typedef HRESULT(WINAPI * F1)(REFIID, void **);
    static F1 f1;
    HRESULT hr;
    void *real = NULL;
    (void)flags;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!f1) {
        f1 = (F1)GetProcAddress(LoadLibraryA("dxgi.dll"), "CreateDXGIFactory1");
    }
    if (!f1) {
        return E_NOTIMPL;
    }
    /* IDXGIFactory2 itself is wrapped too (swap-chain logging); older interfaces go straight to Win7 */
    if (!dxf_is_new(riid) && !IsEqualGUID(riid, &IID_DXGIFactory2_)) {
        hr = f1(riid, o);
        if (SUCCEEDED(hr) && *o) {
            dx_patch_sc(*o);
        }
        return hr;
    }
    hr = f1(&IID_DXGIFactory2_, &real);
    if (FAILED(hr)) {
        slog("[dx] CreateDXGIFactory%d: no IDXGIFactory2 underneath (0x%08lX)", ver, (unsigned long)hr);
        return hr;
    }
    dx_patch_sc(real);
    dxf_tables();
    return dx_new(g_dxft_vt, real, o, "IDXGIFactory3..7 tear-off over IDXGIFactory2");
}
__declspec(dllexport) HRESULT WINAPI CreateDXGIFactory1(REFIID riid, void **o)
{
    return dx_factory(0, riid, o, 1);
}
__declspec(dllexport) HRESULT WINAPI CreateDXGIFactory2(UINT flags, REFIID riid, void **o)
{
    return dx_factory(flags, riid, o, 2);
}

/* D3DKMT (Win8 additions over Win7's gdi32). WinUI 3's dwmcorei opens its adapter with D3DKMTOpenAdapterFromLuid and
   draws nothing without a real handle. Win7 opens adapters by GDI display name: each attached display is opened
   until the LUID matches. */
typedef struct {
    WCHAR name[32];
    UINT h;
    LUID luid;
    UINT src;
} KmtOpenGdi_;
typedef struct {
    LUID luid;
    UINT h;
} KmtOpenLuid_;
typedef struct {
    UINT h;
    UINT type;
    void *data;
    UINT size;
} KmtQai_;
static FARPROC dx_gdi(const char *n)
{
    HMODULE g = GetModuleHandleA("gdi32.dll");
    if (!g) {
        g = LoadLibraryA("gdi32.dll");
    }
    return g ? GetProcAddress(g, n) : NULL;
}
__declspec(dllexport) LONG WINAPI D3DKMTOpenAdapterFromLuid(KmtOpenLuid_ *a)
{
    typedef LONG(WINAPI * POG)(KmtOpenGdi_ *);
    typedef LONG(WINAPI * PCL)(const UINT *);
    static POG og;
    static PCL cl;
    DISPLAY_DEVICEW dd;
    DWORD i;
    static LONG nl;
    if (!a) {
        return (LONG)0xC000000D;
    }
    if (!og) {
        og = (POG)dx_gdi("D3DKMTOpenAdapterFromGdiDisplayName");
    }
    if (!cl) {
        cl = (PCL)dx_gdi("D3DKMTCloseAdapter");
    }
    if (!og || !cl) {
        return (LONG)0xC0000002;
    }
    for (i = 0;; i++) {
        KmtOpenGdi_ o;
        memset(&dd, 0, sizeof dd);
        dd.cb = sizeof dd;
        if (!EnumDisplayDevicesW(NULL, i, &dd, 0)) {
            break;
        }
        if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) {
            continue;
        }
        memset(&o, 0, sizeof o);
        lstrcpynW(o.name, dd.DeviceName, 32);
        if (og(&o) < 0) {
            continue;
        }
        if (o.luid.LowPart == a->luid.LowPart && o.luid.HighPart == a->luid.HighPart) {
            a->h = o.h;
            if (InterlockedIncrement(&nl) <= 4) {
                slog("[dx] D3DKMTOpenAdapterFromLuid(%08lx:%08lx) -> %ls handle 0x%x", (unsigned long)a->luid.HighPart,
                     (unsigned long)a->luid.LowPart, dd.DeviceName, o.h);
            }
            return 0;
        }
        cl(&o.h);
    }
    slog("[dx] D3DKMTOpenAdapterFromLuid(%08lx:%08lx): no display adapter has that LUID",
         (unsigned long)a->luid.HighPart, (unsigned long)a->luid.LowPart);
    return (LONG)0xC000000D;
}
/* Win8 query types Win7 rejects: 13 DRIVERVERSION (answered WDDM 1.1 = 1105, so callers skip the WDDM 2.0 queries),
   15 ADAPTERTYPE (render + display supported) */
__declspec(dllexport) LONG WINAPI D3DKMTQueryAdapterInfo(KmtQai_ *q)
{
    typedef LONG(WINAPI * PQ)(KmtQai_ *);
    static PQ f;
    LONG st;
    if (!f) {
        f = (PQ)dx_gdi("D3DKMTQueryAdapterInfo");
    }
    if (!f) {
        return (LONG)0xC0000002;
    }
    st = f(q);
    if (st < 0 && q && q->data && q->size >= 4 && (q->type == 13 || q->type == 15)) {
        static LONG nl;
        *(UINT *)q->data = q->type == 13 ? 1105u : 0x3u;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[dx] D3DKMTQueryAdapterInfo type %u: Win7 said 0x%08lX, answered %u", q->type, (unsigned long)st,
                 *(UINT *)q->data);
        }
        st = 0;
    }
    return st;
}

/* DisplayConfigGetDeviceInfo's Win10 colour queries, which Win7 rejects: DisplayInformation (Windows.Graphics.dll) asks
   for them when an app adds an AdvancedColorInfoChanged handler, and its failure stopped the app's renderer (Photos'
   ImageLib). Answered for an ordinary sRGB monitor, with the values Windows.Graphics.dll itself uses when it has no
   path to the monitor (CoreMonitorInfo::QueryAdvancedColorInfoDefault).
   Packet: type, size, adapter LUID, id, then the data. */
__declspec(dllexport) LONG WINAPI WxrDisplayConfigGetDeviceInfo(DWORD *p)
{
    typedef LONG(WINAPI * F)(DWORD *);
    static const DWORD srgb[8] = {655, 338, 307, 610, 153, 61, 320, 337}; /* R, G, B, white: x, y in 1/1024 */
    static F f;
    LONG r;
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleW(L"user32.dll"), "DisplayConfigGetDeviceInfo");
    }
    r = f ? f(p) : ERROR_NOT_SUPPORTED;
    if (!r || !p) {
        return r;
    }
    if (p[0] == 9 && p[1] >= 0x20) { /* GET_ADVANCED_COLOR_INFO: not supported, RGB, 8 bits a channel */
        p[5] = p[6] = 0;
        p[7] = 8;
    } else if (p[0] == 11 && p[1] >= 0x18) { /* GET_SDR_WHITE_LEVEL: 1000 = 80 nits */
        p[5] = 1000;
    } else if (p[0] == 0xFFFFFFFE && p[1] == 0x808) { /* internal: the monitor's colorimetry */
        memset(p + 5, 0, 0x808 - 20);
        memcpy((BYTE *)p + 0x7C0, srgb, sizeof srgb);
        *(DWORD *)((BYTE *)p + 0x804) = 0x1000; /* its luminance is not known */
    } else {
        return r;
    }
    slog("[dx] DisplayConfigGetDeviceInfo type %ld: Win7 said %ld, answered for an sRGB monitor", (long)p[0], (long)r);
    return ERROR_SUCCESS;
}

/* DWrite: WinUI 3 asks for "Segoe UI Variable" and "Segoe Fluent Icons", which do not exist here.
   IDWriteFontCollection::FindFamilyName (slot 5) is patched to retry a missing family with its substitute. */
typedef HRESULT(WINAPI *PFFN_)(void *, const WCHAR *, UINT32 *, BOOL *);
static PFFN_ g_real_ffn;
static HRESULT WINAPI ffn_hook(void *self, const WCHAR *name, UINT32 *index, BOOL *exists)
{
    HRESULT hr = g_real_ffn(self, name, index, exists);
    const WCHAR *sub = NULL;
    if (FAILED(hr) || !exists || *exists || !name) {
        return hr;
    }
    if (!_wcsnicmp(name, L"Segoe UI Variable", 17)) {
        sub = L"Segoe UI";
    } else if (!_wcsicmp(name, L"Segoe Fluent Icons")) {
        sub = L"Segoe MDL2 Assets";
    }
    if (sub) {
        hr = g_real_ffn(self, sub, index, exists);
        {
            static LONG nl;
            if (InterlockedIncrement(&nl) <= 6) {
                slog("[dw] font family '%ls' -> '%ls' (%s)", name, sub,
                     SUCCEEDED(hr) && *exists ? "found" : "missing too");
            }
        }
    }
    return hr;
}
/* patched in the dwrite.dll already loaded (the image's Win10 copy XAML uses); called at D3D11CreateDevice */
static void dw_install_fontsubst(void)
{
    typedef HRESULT(WINAPI * F)(int, REFIID, IUnknown **);
    static LONG done;
    HMODULE m;
    F f;
    IUnknown *fac = NULL;
    void *coll = NULL;
    /* IDWriteFactory */
    static const GUID iid_fac = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
    if (g_real_ffn) {
        return;
    }
    /* Win7's and the image's dwrite are both loaded: take the one outside the system directory */
    {
        typedef BOOL(WINAPI * PEPM)(HANDLE, HMODULE *, DWORD, DWORD *);
        PEPM epm = (PEPM)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32EnumProcessModules");
        HMODULE mods[512];
        DWORD need = 0, i;
        WCHAR sd[MAX_PATH], p[MAX_PATH];
        UINT n = GetSystemDirectoryW(sd, MAX_PATH);
        m = NULL;
        if (epm && epm(GetCurrentProcess(), mods, sizeof mods, &need)) {
            for (i = 0; i < need / sizeof(HMODULE) && i < 512; i++) {
                const WCHAR *b;
                if (!GetModuleFileNameW(mods[i], p, MAX_PATH)) {
                    continue;
                }
                b = wcsrchr(p, L'\\');
                if (b && !lstrcmpiW(b + 1, L"dwrite.dll") && !(n && !_wcsnicmp(p, sd, n) && p[n] == L'\\')) {
                    m = mods[i];
                    break;
                }
            }
        }
    }
    if (!m || !(f = (F)GetProcAddress(m, "DWriteCreateFactory"))) {
        return;
    }
    if (InterlockedExchange(&done, 1)) {
        return;
    }
    if (SUCCEEDED(f(0 /* shared */, &iid_fac, &fac)) && fac) {
        if (SUCCEEDED(dwrite_fac_GetSystemFontCollection(fac, &coll, FALSE)) && coll) {
            dx_patch_slot(coll, 5, (void **)&g_real_ffn, (void *)ffn_hook);
            dx_release_real(coll);
        }
        dx_release_real(fac);
    }
    {
        WCHAR p[MAX_PATH] = L"?";
        GetModuleFileNameW(m, p, MAX_PATH);
        slog("[dw] FindFamilyName substitution %s (%ls)", g_real_ffn ? "installed" : "NOT installed", p);
    }
}
/* GameInput's RedistDir (HKLM\SOFTWARE\Microsoft\GameInput): WXR's copy of the redistributable under <root>\Program
   Files\Microsoft GameInput\x64\, when present */
static WCHAR g_wxr_root[MAX_PATH]; /* wxrldr.inc */
static LONG gi_redist_dir(DWORD flags, DWORD *type, void *data, DWORD *cb)
{
    WCHAR d[MAX_PATH], f[MAX_PATH];
    DWORD need;
    if (!g_wxr_root[0]) {
        return ERROR_FILE_NOT_FOUND;
    }
    _snwprintf(d, MAX_PATH, L"%ls\\Program Files\\Microsoft GameInput\\x64\\", g_wxr_root);
    d[MAX_PATH - 1] = 0;
    _snwprintf(f, MAX_PATH, L"%lsGameInputRedist.dll", d);
    f[MAX_PATH - 1] = 0;
    if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) {
        return ERROR_FILE_NOT_FOUND;
    }
    if (!(flags & RRF_RT_REG_SZ)) {
        return ERROR_UNSUPPORTED_TYPE;
    }
    need = (DWORD)(lstrlenW(d) + 1) * sizeof(WCHAR);
    if (type) {
        *type = REG_SZ;
    }
    if (!data) {
        if (cb) {
            *cb = need;
        }
        return ERROR_SUCCESS;
    }
    if (!cb || *cb < need) {
        if (cb) {
            *cb = need;
        }
        return ERROR_MORE_DATA;
    }
    memcpy(data, d, need);
    *cb = need;
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[reg] GameInput RedistDir -> %ls (WXR)", d);
        }
    }
    return ERROR_SUCCESS;
}
/* RegGetValueW with the WXR machine overlay: a missing HKLM\<sub> is read from HKCU\Software\WXR\Machine\<sub> */
__declspec(dllexport) LONG WINAPI RegGetValueW(HKEY key, LPCWSTR sub, LPCWSTR val, DWORD flags, DWORD *type, void *data,
                                               DWORD *cb)
{
    typedef LONG(WINAPI * F)(HKEY, LPCWSTR, LPCWSTR, DWORD, DWORD *, void *, DWORD *);
    static F f;
    LONG r;
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("advapi32.dll"), "RegGetValueW");
    }
    if (!f) {
        return ERROR_PROC_NOT_FOUND;
    }
    r = f(key, sub, val, flags, type, data, cb);
    if (r == ERROR_FILE_NOT_FOUND && key == HKEY_LOCAL_MACHINE && sub && *sub && lstrlenW(sub) < 470) {
        WCHAR p[512];
        LONG r2;
        lstrcpyW(p, L"Software\\WXR\\Machine\\");
        lstrcatW(p, sub);
        /* RRF_SUBKEY_WOW6464KEY/6432KEY: not for HKCU */
        r2 = f(HKEY_CURRENT_USER, p, val, flags & ~0x00030000u, type, data, cb);
        if (r2 != ERROR_FILE_NOT_FOUND) {
            static volatile LONG nl;
            if (InterlockedIncrement(&nl) <= 20) {
                slog("[reg] RegGetValueW HKLM\\%ls %ls -> HKCU\\%ls (WXR machine overlay) %ld", sub, val ? val : L"", p,
                     r2);
            }
            r = r2;
        } else if (val && !lstrcmpiW(sub, L"SOFTWARE\\Microsoft\\GameInput") && !lstrcmpiW(val, L"RedistDir")) {
            r = gi_redist_dir(flags, type, data, cb);
        }
    }
    return r;
}
static void *volatile g_dx_lifted_dev; /* the last device dwmcorei.dll created (held) */
__declspec(dllexport) HRESULT WINAPI WxrDx_GetLiftedDevice(REFIID riid, void **out);
/* the first device created (XAML's): dcomp renders on it when XAML hands it only an ID2D1Device */
static void *g_dx_first_dev;
/* The last devices created, newest first (held): after a device loss dcomp finds the one that pairs with XAML's
   ID2D1Device (WxrDx_GetDeviceAt). */
static void *g_dx_recent[8];
static SRWLOCK g_dx_recent_lock = SRWLOCK_INIT;
static void dx_note_recent(void *dev)
{
    void *out;
    int i;
    wxr_AddRef(dev);
    AcquireSRWLockExclusive(&g_dx_recent_lock);
    out = g_dx_recent[7];
    for (i = 7; i > 0; i--) {
        g_dx_recent[i] = g_dx_recent[i - 1];
    }
    g_dx_recent[0] = dev;
    ReleaseSRWLockExclusive(&g_dx_recent_lock);
    if (out) {
        wxr_Release(out);
    }
}
__declspec(dllexport) HRESULT WINAPI D3D11CreateDevice(void *adapter, int type, HMODULE sw, UINT flags,
                                                       const void *levels, UINT nlev, UINT sdk, void **dev, void *lvl,
                                                       void **ctx)
{
    typedef HRESULT(WINAPI * F)(void *, int, HMODULE, UINT, const void *, UINT, UINT, void **, void *, void **);
    static F f;
    HRESULT hr;
    UINT keep[16], nk = 0, k;
    if (!f) {
        f = (F)GetProcAddress(LoadLibraryA("d3d11.dll"), "D3D11CreateDevice");
    }
    if (!f) {
        return E_NOTIMPL;
    }
    /* Feature levels 12_0/12_1 make Win7's runtime fail the whole call: dropped, the rest keep their order. */
    if (levels && nlev && nlev <= 16) {
        for (k = 0; k < nlev; k++) {
            if (((const UINT *)levels)[k] <= 0xB100) {
                keep[nk++] = ((const UINT *)levels)[k];
            }
        }
        if (nk && nk < nlev) {
            static LONG nl;
            if (InterlockedIncrement(&nl) <= 4) {
                slog("[dx] D3D11CreateDevice: %u of %u feature levels above 11_1 dropped (Win7)", nlev - nk, nlev);
            }
            levels = keep;
            nlev = nk;
        }
    }
    /* WinUI 3 asks for a WARP device whose buffers are then opened on the hardware device, and Win7 cannot share
       WARP textures with a GPU: given the hardware device instead. */
    if (type == 5 && !adapter) {
        HMODULE cm = NULL;
        WCHAR mp[MAX_PATH];
        const WCHAR *b;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)__builtin_return_address(0), &cm) &&
            GetModuleFileNameW(cm, mp, MAX_PATH) && (b = wcsrchr(mp, L'\\')) &&
            !lstrcmpiW(b + 1, L"Microsoft.UI.Windowing.Core.dll")) {
            type = 1;
            slog("[dx] D3D11CreateDevice: WARP asked by Windowing.Core -> hardware (Win7 cannot share WARP textures "
                 "with the GPU)");
        }
    }
    /* dwmcorei's own device is made multithreaded so dcomp can flush it from the composing thread; otherwise its D2D
       fills never reached the GPU before the frame was composed. */
    if (flags & 1) {
        HMODULE cm = NULL;
        WCHAR mp[MAX_PATH];
        const WCHAR *b;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)__builtin_return_address(0), &cm) &&
            GetModuleFileNameW(cm, mp, MAX_PATH) && (b = wcsrchr(mp, L'\\')) && !lstrcmpiW(b + 1, L"dwmcorei.dll")) {
            flags &= ~1u;
        }
    }
    hr = f(adapter, type, sw, flags, levels, nlev, sdk, dev, lvl, ctx);
    /* Multithread protection on every device that may be used from more than one thread: dcomp and dwmcorei both use
       the lifted compositor's device, and the NVIDIA driver crashed without it. */
    if (SUCCEEDED(hr) && dev && *dev && !(flags & 1)) {
        static const GUID iid_mt = {0x9b7e4e00, 0x342c, 0x4106, {0xa1, 0x9f, 0x4f, 0x27, 0x04, 0xf6, 0x89, 0xf0}};
        void *mt = NULL;
        if (SUCCEEDED(wxr_QueryInterface(*dev, &iid_mt, &mt)) && mt) {
            d3d_mt_SetMultithreadProtected(mt, TRUE);
            dx_release_real(mt);
        } else {
            static LONG nm;
            if (InterlockedIncrement(&nm) <= 2) {
                slog("[dx] D3D11CreateDevice: no ID3D10Multithread on the device");
            }
        }
    }
    if (FAILED(hr)) {
        static LONG nf;
        if (InterlockedIncrement(&nf) <= 6) {
            slog("[dx] D3D11CreateDevice(adapter %p, type %d, flags 0x%x, %u levels) FAILED 0x%08lX (caller %p)",
                 adapter, type, flags, nlev, (unsigned long)hr, __builtin_return_address(0));
        }
    }
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 8) {
            void *ra = __builtin_return_address(0);
            HMODULE cm = NULL;
            WCHAR mp[MAX_PATH] = L"?";
            const WCHAR *b;
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCWSTR)ra, &cm)) {
                GetModuleFileNameW(cm, mp, MAX_PATH);
            }
            b = wcsrchr(mp, L'\\');
            slog("[dx] D3D11CreateDevice(adapter %p, type %d, flags 0x%x) -> 0x%08lX dev=%p (caller %ls+0x%llx)",
                 adapter, type, flags, (unsigned long)hr, dev ? *dev : NULL, b ? b + 1 : mp,
                 (unsigned long long)((BYTE *)ra - (BYTE *)cm));
        }
    }
    /* dcomp composes on XAML's device from the UI thread while XAML's render thread draws on it (Win10 composes in
       DWM): serialise the immediate context. */
    if (SUCCEEDED(hr) && dev && *dev) {
        static const GUID iid_mt = {0x9B7E4E00, 0x342C, 0x4106, {0xA1, 0x9F, 0x4F, 0x27, 0x04, 0xF6, 0x89, 0xF0}};
        void *mt = NULL;
        if (SUCCEEDED(wxr_QueryInterface(*dev, &iid_mt, &mt)) && mt) {
            d3d_mt_SetMultithreadProtected(mt, TRUE);
            wxr_Release(mt);
        }
    }
    if (SUCCEEDED(hr) && dev && *dev && type == 5) {
        dx_note_warp(*dev);
    }
    /* the device WinUI 3's lifted compositor (dwmcorei) renders with: dcomp opens its surfaces on it
       (WxrDx_GetLiftedDevice) */
    if (SUCCEEDED(hr) && dev && *dev) {
        HMODULE cm = NULL;
        WCHAR mp[MAX_PATH];
        const WCHAR *b;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)__builtin_return_address(0), &cm) &&
            GetModuleFileNameW(cm, mp, MAX_PATH) && (b = wcsrchr(mp, L'\\')) && !lstrcmpiW(b + 1, L"dwmcorei.dll")) {
            void *old;
            wxr_AddRef(*dev);
            old = InterlockedExchangePointer(&g_dx_lifted_dev, *dev);
            if (old) {
                wxr_Release(old);
            }
            slog("[dx] lifted compositor (dwmcorei) device %p recorded", *dev);
        }
    }
    if (SUCCEEDED(hr)) {
        dw_install_fontsubst();
    }
    if (SUCCEEDED(hr) && dev && *dev) {
        dx_note_recent(*dev);
    }
    if (SUCCEEDED(hr) && dev && *dev) {
        dx_hook_device(*dev);
        if (!g_dx_first_dev && InterlockedCompareExchangePointer(&g_dx_first_dev, *dev, NULL) == NULL) {
            wxr_AddRef(*dev);
        }
    }
    if (SUCCEEDED(hr) && dev && *dev) {
        void *ic = NULL;
        d3d_dev_GetImmediateContext(*dev, &ic);
        if (ic) {
            dx_hook_clearview_ctx(ic);
            dx_release_real(ic);
        }
    }

    /* Win10's device is one object with ID3D11Device1..5 in its vtable, and apps call Device3 methods on the
       original pointer (bgfx in Minecraft called slot 56, past Win7's 50). Devices the app's exe creates are
       therefore handed back as the Device3 / DeviceContext3 tear-offs. */
    if (SUCCEEDED(hr) && dev && *dev) {
        void *ra = __builtin_return_address(0);
        HMODULE cm = NULL;
        int on;
        on = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                (LPCWSTR)ra, &cm) &&
             cm == GetModuleHandleW(NULL);
        if (on) {
            void *t = NULL, *c = NULL;
            if (SUCCEEDED(dx_upgrade_dev(*dev, &t)) && t) {
                dx_release_real(*dev);
                *dev = t;
            }
            if (ctx && *ctx && SUCCEEDED(dx_upgrade_ctx(*ctx, &c)) && c) {
                dx_release_real(*ctx);
                *ctx = c;
            }
            slog("[dx] D3D11CreateDevice: app gets the Device3/Context3 tear-offs as primary pointers (dev %p, ctx %p)",
                 *dev, ctx ? *ctx : NULL);
        }
    }
    return hr;
}
/* WxrDx_GetDevice(riid, out): XAML's D3D11 device (an ID2D1Device does not expose its D3D device publicly; dcomp
   needs it for surfaces) */
__declspec(dllexport) HRESULT WINAPI WxrDx_GetLiftedDevice(REFIID riid, void **out)
{
    void *d = g_dx_lifted_dev;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!d) {
        return E_FAIL;
    }
    return wxr_QueryInterface(d, riid, out);
}
/* index 0 = the newest device */
__declspec(dllexport) HRESULT WINAPI WxrDx_GetDeviceAt(int index, REFIID riid, void **out)
{
    void *d;
    HRESULT hr = E_FAIL;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (index < 0 || index > 7) {
        return E_INVALIDARG;
    }
    AcquireSRWLockShared(&g_dx_recent_lock);
    d = g_dx_recent[index];
    if (d) {
        hr = wxr_QueryInterface(d, riid, out);
    }
    ReleaseSRWLockShared(&g_dx_recent_lock);
    return hr;
}
__declspec(dllexport) HRESULT WINAPI WxrDx_GetDevice(REFIID riid, void **out)
{
    void *d = g_dx_first_dev;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!d) {
        return E_FAIL;
    }
    return wxr_QueryInterface(d, riid, out);
}
