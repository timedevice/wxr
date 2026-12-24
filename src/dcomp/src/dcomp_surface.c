/* dcomp_surface.c - drawing surfaces on a Direct3D 11 texture + Direct2D 1.1: IDCompositionSurface(+internal), WinRT CompositionDrawingSurface (+interop),
 * CompositionGraphicsDevice, CompositionSurfaceBrush, ICompositorInterop.  Replaces comp_surface.c in the dcomp.dll build. */
#include "dcomp_priv.h"
#include <stdio.h>
#define CI_(i, m) CI_##i##_##m
#define IID_(n)   IID_Windows_UI_Composition_##n

static const GUID IID_ICompositionDrawingSurfaceInterop_ = {
        0xFD04E6E3, 0xFE0C, 0x4C3E, {0xAB, 0x19, 0xA0, 0x76, 0x01, 0xA5, 0x76, 0xEE}};
static const GUID IID_ICompositorInterop_ = {
        0x25297D5C, 0x3AD4, 0x4C9C, {0xB5, 0xCF, 0xE3, 0x6A, 0x38, 0x51, 0x23, 0x30}};

typedef struct DSurf {
    CObj o;
    int w, h;
    DXGI_FORMAT fmt;
    DXGI_ALPHA_MODE am;
    int pixfmt;
    BYTE drawing, virt, valid;
    RECT upd;
    LONG version;
    ID3D11Texture2D *tex;
    ID2D1DeviceContext *dc;
    ID2D1Bitmap1 *bmp;
    CView surf, vsurf, sint, interop;
    /* A8 surface backed by BGRA: the real A8 texture XAML writes through IDXGISurface (converted at EndDraw) */
    ID3D11Texture2D *a8;
    /* surface wrapper (ICompositionSurfaceWrapperPartner): the surface shown in place of this one, see wp_Set */
    CObj *fwd;
    CView wpart;
    CView reader; /* {43390DE3-...}, see rd_read */
    BYTE gdi;           /* texture made GDI-compatible on first BeginDraw(IDXGISurface1) - see surf_begin */
    BYTE own_cdev;      /* cdev came from a surface factory and is referenced */
    ID3D11Device *cdev; /* the creating compositor's client device (dc_client_device), no reference */
    /* tex opened on cdev (shared handle): what BeginDraw(ID3D11Texture2D) hands a client device */
    ID3D11Texture2D *ctex;
    LONG gen; /* the primary device generation tex/dc/bmp were made on (dc_dev_recover) */
    /* swap-chain content (Visual::SetContent with a composition swap chain, i.e. SwapChainPanel): the swap chain
       (wxrsys stand-in, referenced), its shared texture opened on the primary device, the frame last copied */
    IUnknown *sc;
    ID3D11Texture2D *sctex;
    IDXGIKeyedMutex *sckm;
    HANDLE schd;
    LONG scframe;
} DSurf;
/* the surface whose pixels a composition surface shows: itself, or the one XAML attached to it as a wrapper; NULL if
   o is no drawing surface */
static DSurf *ds_of(CObj *o)
{
    int k;
    if (!o || !comp_is_a(o->cls, CLS_CompositionDrawingSurface)) {
        return NULL;
    }
    for (k = 0; k < 4 && ((DSurf *)o)->fwd; k++) {
        o = ((DSurf *)o)->fwd;
    }
    return (DSurf *)o;
}

/* a client-device (WinUI 3 lifted compositor) surface has been drawn: dcomp_render.c's tree dump trigger */
volatile LONG g_dc_lifted_drawn;
static void a8_pair(DSurf *s, int on);
static volatile LONG g_a8_d2d; /* 0 unknown, 1 Direct2D converts A8, -1 it cannot */
static void ds_free_gpu(DSurf *s)
{
    if (s->dc) {
        ID2D1DeviceContext_SetTarget(s->dc, NULL);
        UREL(s->dc);
        s->dc = NULL;
    }
    if (s->bmp) {
        UREL(s->bmp);
        s->bmp = NULL;
    }
    if (s->tex) {
        ID3D11Texture2D_Release(s->tex);
        s->tex = NULL;
    }
    if (s->a8) {
        a8_pair(s, 0);
        ID3D11Texture2D_Release(s->a8);
        s->a8 = NULL;
    }
    if (s->ctex) {
        ID3D11Texture2D_Release(s->ctex);
        s->ctex = NULL;
    }
    if (s->sckm) {
        IDXGIKeyedMutex_Release(s->sckm);
        s->sckm = NULL;
    }
    if (s->sctex) {
        ID3D11Texture2D_Release(s->sctex);
        s->sctex = NULL;
    }
    s->schd = NULL;
}
/* A8 (alpha-only) surfaces are backed by BGRA textures: XAML renders text into A8 masks, and D2D drawing into an A8
   target crashed the NVIDIA driver's worker thread (Clock). The alpha channel carries the coverage, which is all a
   mask reads. */
static DXGI_FORMAT ds_texfmt(DSurf *s)
{
    return s->fmt == DXGI_FORMAT_A8_UNORM ? DXGI_FORMAT_B8G8R8A8_UNORM : s->fmt;
}
static HRESULT ds_ensure_tex(DSurf *s);
static void ds_sc_sync(DSurf *s);
/* the surface's texture, bitmap and context on the primary device; for swap-chain content also the latest frame */
static HRESULT ds_ensure(DSurf *s)
{
    if (s->sc) {
        ds_sc_sync(s);
    }
    return ds_ensure_tex(s);
}
static HRESULT ds_ensure_tex(DSurf *s)
{
    DcDev *d = dc_dev();
    D3D11_TEXTURE2D_DESC td;
    IDXGISurface *ds = NULL;
    D2D1_BITMAP_PROPERTIES1 bp;
    HRESULT hr;
    if (d && s->bmp && s->dc && s->gen == d->gen) {
        return S_OK;
    }
    if (!d) {
        return E_FAIL;
    }
    if (s->w <= 0 || s->h <= 0) {
        return E_FAIL;
    }
    /* also: made on a removed device, so the content is gone; XAML redraws after its own recovery */
    ds_free_gpu(s);
    s->gen = d->gen;
    memset(&td, 0, sizeof td);
    td.Width = (UINT)s->w;
    td.Height = (UINT)s->h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = ds_texfmt(s);
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    /* GDI-compatible only on request (s->gdi, set by BeginDraw(IDXGISurface1) for WinUI 3's GDI caption text):
       making every BGRA surface GDI-compatible turned Calculator black. */
    if (s->gdi && td.Format == DXGI_FORMAT_B8G8R8A8_UNORM) {
        td.MiscFlags |= D3D11_RESOURCE_MISC_GDI_COMPATIBLE;
    }
    if (!s->cdev) {
        s->cdev = dc_client_device(s->o.comp);
    }
    /* opened on the client device in BeginDraw */
    if (s->cdev && !(td.MiscFlags & D3D11_RESOURCE_MISC_GDI_COMPATIBLE)) {
        td.MiscFlags |= D3D11_RESOURCE_MISC_SHARED;
    }
    hr = ID3D11Device_CreateTexture2D(d->d3d, &td, NULL, &s->tex);
    if (FAILED(hr) && td.MiscFlags) {
        td.MiscFlags = 0;
        hr = ID3D11Device_CreateTexture2D(d->d3d, &td, NULL, &s->tex);
    }
    if (FAILED(hr)) {
        comp_log("surface texture %dx%d fmt %d failed 0x%08lX\n", s->w, s->h, (int)s->fmt, (unsigned long)hr);
        return hr;
    }
    hr = ID3D11Texture2D_QueryInterface(s->tex, &IID_IDXGISurface, (void **)&ds);
    if (FAILED(hr)) {
        return hr;
    }
    memset(&bp, 0, sizeof bp);
    bp.pixelFormat.format = ds_texfmt(s);
    bp.pixelFormat.alphaMode = s->am == DXGI_ALPHA_MODE_IGNORE ? D2D1_ALPHA_MODE_IGNORE : D2D1_ALPHA_MODE_PREMULTIPLIED;
    bp.dpiX = 96;
    bp.dpiY = 96;
    bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;
    hr = ID2D1Device_CreateDeviceContext(d->d2d, D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &s->dc);
    /* the CPU glyph path patches d2d1 itself: armed with the first context, as WinUI 3's XAML draws text with its
       own d2d1 contexts and never through ours */
    if (SUCCEEDED(hr) && s->dc) {
        dc_text_hooks_install(s->dc);
    }
    if (SUCCEEDED(hr)) {
        hr = ID2D1DeviceContext_CreateBitmapFromDxgiSurface(s->dc, ds, &bp, &s->bmp);
    }
    IDXGISurface_Release(ds);
    /* the bitmap is bound as s->dc's target only between BeginDraw and EndDraw: d2d1 refuses to draw a bitmap bound
       as a target anywhere (DrawingContext::CheckTargetBoundAndFlushHazards, 0x88982F80), and the renderer draws
       these bitmaps */
    if (FAILED(hr)) {
        comp_log("surface D2D target failed 0x%08lX\n", (unsigned long)hr);
        ds_free_gpu(s);
    }
    return hr;
}
static void ds_sc_forget(DSurf *s);
static void ds_destroy(CObj *o)
{
    DSurf *s = (DSurf *)o;
    if (s->sc) {
        ds_sc_forget(s);
    }
    ds_free_gpu(s);
    if (s->own_cdev) {
        ID3D11Device_Release(s->cdev);
    }
    if (s->fwd) {
        comp_release(s->fwd);
        s->fwd = NULL;
    }
}
static void ds_init(CObj *o)
{
    DSurf *s = (DSurf *)o;
    s->fmt = DXGI_FORMAT_B8G8R8A8_UNORM;
    s->am = DXGI_ALPHA_MODE_PREMULTIPLIED;
    s->pixfmt = 87;
}

CObj *dc_create_surface(CObj *comp, int w, int h, DXGI_FORMAT fmt, DXGI_ALPHA_MODE am, int virt)
{
    DSurf *s;
    CObj *o;
    if (w < 0 || h < 0 || w > 16384 || h > 16384) {
        return NULL;
    }
    o = comp_new(virt ? CLS_CompositionVirtualDrawingSurface : CLS_CompositionDrawingSurface, comp);
    if (!o) {
        return NULL;
    }
    s = (DSurf *)o;
    s->w = w;
    s->h = h;
    s->virt = (BYTE)virt;
    s->fmt = fmt ? fmt : DXGI_FORMAT_B8G8R8A8_UNORM;
    s->am = am ? am : DXGI_ALPHA_MODE_PREMULTIPLIED;
    s->pixfmt = (int)s->fmt;
    if (w && h) {
        HRESULT hr = ds_ensure(s);
        if (FAILED(hr)) {
            comp_release(o);
            return NULL;
        }
    }
    return o;
}
void dc_surface_set_client(CObj *o, ID3D11Device *dev)
{
    DSurf *s = (DSurf *)o;
    if (!dev || s->cdev == dev) {
        return;
    }
    ds_free_gpu(s); /* made again, shareable, on the next use */
    ID3D11Device_AddRef(dev);
    s->cdev = dev;
    s->own_cdev = 1;
}
CObj *dc_surface_from_unknown(IUnknown *u)
{
    void *p = NULL;
    CObj *o;
    if (!u) {
        return NULL;
    }
    if (FAILED(IUnknown_QueryInterface(u, &IID_IUnknown, &p)) || !p) {
        return NULL;
    }
    o = ((CView *)p)->obj;
    wxr_Release(p);
    return (o && o->cls >= 0 && comp_is_a(o->cls, CLS_CompositionDrawingSurface)) ? o : NULL;
}

/* ---- swap-chain content ----
   Win7 has no composition swap chains: wxrsys stands in with a window swap chain, and on each Present copies its
   back buffer into a keyed-mutex shared texture (key 1 = ours to read, 0 = its to write) and calls ds_sc_presented.
   The surface copies the latest frame into its own texture when drawn, so the renderer sees an ordinary surface. */
typedef HRESULT(WINAPI *PScShare_)(void *sc, void(WINAPI *cb)(void *), void *ctx, HANDLE *h, UINT *w, UINT *hgt,
                                   UINT *fmt, UINT *alpha, LONG *frame);
static PScShare_ sc_share_fn(void)
{
    static PScShare_ f;
    static LONG looked;
    if (!InterlockedExchange(&looked, 1)) {
        HMODULE m = GetModuleHandleW(L"wxrsys.dll");
        f = m ? (PScShare_)(void *)GetProcAddress(m, "WxrSwapChainShare") : NULL;
    }
    return f;
}
void dc_repaint_comp(CObj *comp); /* dcomp_render.c */
/* on the app's render thread, inside the swap chain's lock: only a repaint request */
static void WINAPI ds_sc_presented(void *ctx)
{
    dc_repaint_comp(((DSurf *)ctx)->o.comp);
}
static void ds_sc_sync(DSurf *s)
{
    PScShare_ share = sc_share_fn();
    DcDev *d = dc_dev();
    HANDLE h = NULL;
    UINT w = 0, hg = 0, fmt = 0, am = 0;
    LONG fr = 0;
    if (!share || !d || FAILED(share(s->sc, NULL, NULL, &h, &w, &hg, &fmt, &am, &fr))) {
        return;
    }
    if (w && hg && fmt && ((int)w != s->w || (int)hg != s->h || (DXGI_FORMAT)fmt != s->fmt)) {
        ds_free_gpu(s);
        s->w = (int)w;
        s->h = (int)hg;
        s->fmt = (DXGI_FORMAT)fmt;
        s->pixfmt = (int)fmt;
        s->valid = 0;
    }
    if (!h || FAILED(ds_ensure_tex(s))) {
        return;
    }
    if (!s->sctex || s->schd != h) {
        HRESULT hr;
        if (s->sckm) {
            IDXGIKeyedMutex_Release(s->sckm);
            s->sckm = NULL;
        }
        if (s->sctex) {
            ID3D11Texture2D_Release(s->sctex);
            s->sctex = NULL;
        }
        s->schd = h;
        hr = ID3D11Device_OpenSharedResource(d->d3d, h, &IID_ID3D11Texture2D, (void **)&s->sctex);
        if (SUCCEEDED(hr)) {
            hr = ID3D11Texture2D_QueryInterface(s->sctex, &IID_IDXGIKeyedMutex, (void **)&s->sckm);
        }
        comp_log("swap-chain surface %p: shared texture %p opened -> 0x%08lX (%dx%d fmt %d)\n", (void *)s, (void *)h,
                 (unsigned long)hr, s->w, s->h, (int)s->fmt);
        if (FAILED(hr)) {
            return;
        }
    }
    /* a surface that has no picture yet (the panel left the tree and came back) takes the last one even if an earlier
       surface has read it: the app presents again only when something changes */
    if (fr != s->scframe && s->sckm &&
        (IDXGIKeyedMutex_AcquireSync(s->sckm, 1, 0) == S_OK ||
         (!s->valid && IDXGIKeyedMutex_AcquireSync(s->sckm, 0, 0) == S_OK))) {
        ID3D11DeviceContext *cx = NULL;
        D3D11_TEXTURE2D_DESC td;
        D3D11_BOX box;
        ID3D11Texture2D_GetDesc(s->sctex, &td);
        box.left = 0;
        box.top = 0;
        box.front = 0;
        box.right = (UINT)s->w < td.Width ? (UINT)s->w : td.Width;
        box.bottom = (UINT)s->h < td.Height ? (UINT)s->h : td.Height;
        box.back = 1;
        ID3D11Device_GetImmediateContext(d->d3d, &cx);
        if (cx) {
            ID3D11DeviceContext_CopySubresourceRegion(cx, (ID3D11Resource *)s->tex, 0, 0, 0, 0,
                                                      (ID3D11Resource *)s->sctex, 0, &box);
            ID3D11DeviceContext_Release(cx);
        }
        IDXGIKeyedMutex_ReleaseSync(s->sckm, 0);
        s->scframe = fr;
        s->valid = 1;
        s->version++;
    }
}
/* one surface per swap chain (XAML sets the same one again on many visuals and after resizes); weak entries */
static SRWLOCK g_scs_lock = SRWLOCK_INIT;
static DSurf *g_scs[16];
/* last reference gone: no more callbacks (the swap chain's lock orders this after any running one), then let go */
static void ds_sc_forget(DSurf *s)
{
    PScShare_ share = sc_share_fn();
    int i;
    AcquireSRWLockExclusive(&g_scs_lock);
    for (i = 0; i < 16; i++) {
        if (g_scs[i] == s) {
            g_scs[i] = NULL;
        }
    }
    ReleaseSRWLockExclusive(&g_scs_lock);
    if (share) {
        share(s->sc, NULL, s, NULL, NULL, NULL, NULL, NULL, NULL);
    }
    IUnknown_Release(s->sc);
    s->sc = NULL;
}
CObj *dc_surface_from_swapchain(CObj *comp, IUnknown *sc)
{
    PScShare_ share = sc_share_fn();
    UINT w = 0, hg = 0, fmt = 0, am = 0;
    LONG fr = 0;
    DSurf *s = NULL;
    CObj *o;
    int i;
    if (!share || FAILED(share(sc, NULL, NULL, NULL, &w, &hg, &fmt, &am, &fr))) {
        return NULL;
    }
    AcquireSRWLockExclusive(&g_scs_lock);
    for (i = 0; i < 16; i++) {
        if (g_scs[i] && g_scs[i]->sc == sc && g_scs[i]->o.comp == comp) {
            s = g_scs[i];
            comp_addref(&s->o);
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_scs_lock);
    if (s) {
        return &s->o;
    }
    o = comp_new(CLS_CompositionDrawingSurface, comp);
    if (!o) {
        return NULL;
    }
    s = (DSurf *)o;
    s->w = (int)w;
    s->h = (int)hg;
    s->fmt = fmt ? (DXGI_FORMAT)fmt : DXGI_FORMAT_B8G8R8A8_UNORM;
    s->pixfmt = (int)s->fmt;
    s->am = am == DXGI_ALPHA_MODE_PREMULTIPLIED ? DXGI_ALPHA_MODE_PREMULTIPLIED : DXGI_ALPHA_MODE_IGNORE;
    s->scframe = fr - 1; /* the current frame is still to be read: the swap chain publishes no other until it is */
    s->sc = sc;
    IUnknown_AddRef(sc);
    share(sc, ds_sc_presented, s, NULL, NULL, NULL, NULL, NULL, NULL);
    AcquireSRWLockExclusive(&g_scs_lock);
    for (i = 0; i < 16; i++) {
        if (!g_scs[i]) {
            g_scs[i] = s;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_scs_lock);
    comp_log("swap-chain surface %p for swap chain %p: %ux%u fmt %u alpha %u\n", (void *)s, (void *)sc, w, hg, fmt, am);
    return o;
}

/* A8 <-> BGRA pair in wxrsys (WxrDx_PairA8): where Direct2D refuses A8 bitmaps (VBoxSVGA, feature level 9), wxrsys
   also writes each upload into the A8 texture to the BGRA one. Pairs are made until Direct2D has converted one. */
static void a8_pair(DSurf *s, int on)
{
    static void(WINAPI * pair)(void *, void *);
    static LONG looked;
    if (!InterlockedExchange(&looked, 1)) {
        pair = (void(WINAPI *)(void *, void *))GetProcAddress(GetModuleHandleW(L"wxrsys.dll"), "WxrDx_PairA8");
    }
    if (pair && s->a8) {
        pair(s->a8, on ? s->tex : NULL);
    }
}
/* the update rect of the A8 mirror -> the BGRA texture, on the GPU: the A8 texture as an opacity mask painting white
   into the BGRA target (premultiplied white = alpha in every channel). */
static void a8_to_bgra(DSurf *s)
{
    IDXGISurface *ds = NULL;
    ID2D1Bitmap1 *ab = NULL;
    ID2D1SolidColorBrush *wb = NULL;
    D2D1_BITMAP_PROPERTIES1 bp;
    D2D1_COLOR_F white = {1, 1, 1, 1}, none = {0, 0, 0, 0};
    D2D1_RECT_F r;
    D2D1_MATRIX_3X2_F id = {1, 0, 0, 1, 0, 0};
    HRESULT hr;
    if (!s->dc || !s->bmp || FAILED(ID3D11Texture2D_QueryInterface(s->a8, &IID_IDXGISurface, (void **)&ds))) {
        return;
    }
    memset(&bp, 0, sizeof bp);
    bp.pixelFormat.format = DXGI_FORMAT_A8_UNORM;
    bp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    bp.dpiX = 96;
    bp.dpiY = 96;
    hr = ID2D1DeviceContext_CreateBitmapFromDxgiSurface(s->dc, ds, &bp, &ab);
    IDXGISurface_Release(ds);
    if (FAILED(hr)) {
        static LONG n;
        if (InterlockedIncrement(&n) <= 3) {
            comp_log("surface A8 mirror: bitmap 0x%08lX: uploads mirrored by wxrsys instead\n", (unsigned long)hr);
        }
        g_a8_d2d = -1;
        return;
    }
    if (!g_a8_d2d) {
        g_a8_d2d = 1;
    }
    if (g_a8_d2d > 0) {
        a8_pair(s, 0); /* Direct2D converts it: no pair needed */
    }
    r.left = (float)s->upd.left;
    r.top = (float)s->upd.top;
    r.right = (float)s->upd.right;
    r.bottom = (float)s->upd.bottom;
    ID2D1DeviceContext_SetTarget(s->dc, (void *)s->bmp);
    DCB_BeginDraw(s->dc);
    DCB_SetTransform(s->dc, &id);
    DCB_PushAxisAlignedClip(s->dc, &r, D2D1_ANTIALIAS_MODE_ALIASED);
    DCB_Clear(s->dc, &none);
    if (SUCCEEDED(DCB_CreateSolidColorBrush(s->dc, &white, NULL, &wb))) {
        D2D1_ANTIALIAS_MODE aa = DCB_(GetAntialiasMode, s->dc);
        DCB_SetAntialiasMode(s->dc, D2D1_ANTIALIAS_MODE_ALIASED);
        DCB_(FillOpacityMask, s->dc, (ID2D1Bitmap *)ab, (ID2D1Brush *)wb, D2D1_OPACITY_MASK_CONTENT_GRAPHICS, &r, &r);
        DCB_SetAntialiasMode(s->dc, aa);
        ID2D1SolidColorBrush_Release(wb);
    }
    DCB_PopAxisAlignedClip(s->dc);
    hr = DCB_EndDraw(s->dc, NULL, NULL);
    ID2D1DeviceContext_SetTarget(s->dc, NULL);
    if (FAILED(hr)) {
        static LONG n2;
        if (InterlockedIncrement(&n2) <= 3) {
            comp_log("surface A8 mirror: EndDraw 0x%08lX\n", (unsigned long)hr);
        }
    }
    UREL(ab);
}
/* ---- shared BeginDraw / EndDraw ---- */
static HRESULT surf_begin(DSurf *s, const RECT *upd, REFIID iid, void **obj, POINT *off, int clear, int gutter,
                          void *caller)
{
    RECT u;
    HRESULT hr;
    D2D1_RECT_F clip;
    if (!obj || !off) {
        return E_POINTER;
    }
    *obj = NULL;
    off->x = off->y = 0;
    {
        static LONG nlog;
        char g[40];
        if (InterlockedIncrement(&nlog) <= 400) {
            comp_log("surface BeginDraw dc %p %dx%d fmt %d iid %s upd %s(%ld,%ld,%ld,%ld) clear %d\n", (void *)s->dc,
                     s->w, s->h, (int)s->fmt, dc_guid(iid, g), upd ? "" : "null ", upd ? upd->left : 0,
                     upd ? upd->top : 0, upd ? upd->right : 0, upd ? upd->bottom : 0, clear);
        }
    }
    if (s->drawing) {
        return E_FAIL;
    }
    /* what DComp returns: XAML's device-lost path takes over */
    if (dc_dev_loss_reportable()) {
        return DXGI_ERROR_DEVICE_REMOVED;
    }
    /* WinUI 3's lifted compositor (dwmcorei) draws on its own D3D device: hand it the texture opened on that device
       (shared). Recognised by the caller module; the device comes from wxrsys (WxrDx_GetLiftedDevice). The texture
       is recreated SHARED the first time. */
    if (!s->cdev && caller && (IsEqualGUID(iid, &IID_ID3D11Texture2D) || IsEqualGUID(iid, &IID_ID3D11Resource))) {
        HMODULE cm = NULL;
        WCHAR mp[MAX_PATH];
        const WCHAR *b;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)caller, &cm) &&
            GetModuleFileNameW(cm, mp, MAX_PATH) && (b = wcsrchr(mp, L'\\')) && !lstrcmpiW(b + 1, L"dwmcorei.dll")) {
            typedef HRESULT(WINAPI * PGD)(REFIID, void **);
            PGD gl = (PGD)GetProcAddress(GetModuleHandleW(L"wxrsys.dll"), "WxrDx_GetLiftedDevice");
            ID3D11Device *ld = NULL;
            DcDev *d = dc_dev();
            if (gl && SUCCEEDED(gl(&IID_ID3D11Device, (void **)&ld)) && ld) {
                /* wxrsys keeps the device alive */
                if (!d || ld != d->d3d) {
                    s->cdev = ld;
                    if (s->tex) {
                        ds_free_gpu(s);
                    }
                }
                ID3D11Device_Release(ld);
            }
        }
    }
    /* GDI drawing wanted: recreate the texture GDI-compatible */
    if (IsEqualGUID(iid, &IID_IDXGISurface1) && !s->gdi && s->fmt == DXGI_FORMAT_B8G8R8A8_UNORM) {
        s->gdi = 1;
        if (s->tex) {
            ds_free_gpu(s);
            comp_log("surface %dx%d: recreated GDI-compatible for IDXGISurface1 (content restarts)\n", s->w, s->h);
        }
    }
    hr = ds_ensure(s);
    if (FAILED(hr)) {
        return hr;
    }
    if (upd) {
        u = *upd;
        if (gutter) {
            u.left -= gutter;
            u.top -= gutter;
            u.right += gutter;
            u.bottom += gutter;
        }
        if (u.left < 0) {
            u.left = 0;
        }
        if (u.top < 0) {
            u.top = 0;
        }
        if (u.right > s->w) {
            u.right = s->w;
        }
        if (u.bottom > s->h) {
            u.bottom = s->h;
        }
        if (u.left >= u.right || u.top >= u.bottom) {
            return E_INVALIDARG;
        }
    } else {
        u.left = u.top = 0;
        u.right = s->w;
        u.bottom = s->h;
    }
    /* texture-level access: IDXGISurface (XAML's CPU rasterizer) and the D3D11 resource itself - WinUI 3's title bar
       (Windowing.Core DCompUtil::UpdateSinglePixelSurfaceColor) asks for ID3D11Texture2D and writes it through the
       device context */
    if (IsEqualGUID(iid, &IID_IDXGISurface) || IsEqualGUID(iid, &IID_IDXGISurface1) ||
        IsEqualGUID(iid, &IID_ID3D11Texture2D) || IsEqualGUID(iid, &IID_ID3D11Resource)) {
        ID3D11Texture2D *tx = s->tex;
        /* A8 backed by BGRA: XAML writes alpha bytes, so it gets a real A8 texture (kept: it mirrors the content) */
        if (ds_texfmt(s) != s->fmt && s->fmt == DXGI_FORMAT_A8_UNORM) {
            /* no A8 render targets: this driver mishandles them */
            if (!s->a8) {
                D3D11_TEXTURE2D_DESC td;
                DcDev *d = dc_dev();
                ID3D11Texture2D_GetDesc(s->tex, &td);
                td.Format = DXGI_FORMAT_A8_UNORM;
                td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                if (!d || FAILED(hr = ID3D11Device_CreateTexture2D(d->d3d, &td, NULL, &s->a8))) {
                    comp_log("surface A8 mirror failed 0x%08lX\n", (unsigned long)hr);
                    return E_FAIL;
                }
                if (g_a8_d2d <= 0) {
                    a8_pair(s, 1);
                }
            }
            tx = s->a8;
        } else if (s->cdev) { /* client device (WinUI 3 dwmcorei): the same texture opened on its device */
            if (!s->ctex) {
                IDXGIResource *r = NULL;
                HANDLE sh = NULL;
                if (SUCCEEDED(ID3D11Texture2D_QueryInterface(s->tex, &IID_IDXGIResource, (void **)&r)) && r) {
                    IDXGIResource_GetSharedHandle(r, &sh);
                    IDXGIResource_Release(r);
                }
                hr = sh ? ID3D11Device_OpenSharedResource(s->cdev, sh, &IID_ID3D11Texture2D, (void **)&s->ctex)
                        : E_FAIL;
                {
                    static LONG nl;
                    if (InterlockedIncrement(&nl) <= 8) {
                        comp_log("surface %dx%d: opened on client device %p (shared %p) -> 0x%08lX\n", s->w, s->h,
                                 (void *)s->cdev, (void *)sh, (unsigned long)hr);
                    }
                }
            }
            if (s->ctex) {
                tx = s->ctex;
            }
        }
        s->upd = u;
        off->x = u.left;
        off->y = u.top;
        hr = ID3D11Texture2D_QueryInterface(tx, iid, obj);
        if (SUCCEEDED(hr)) {
            s->drawing = 2;
        }
        return hr;
    }
    hr = IUnknown_QueryInterface((IUnknown *)s->dc, iid, obj);
    if (FAILED(hr)) {
        char g[40];
        comp_log("surface BeginDraw: interface %s not available on the context (0x%08lX)\n", dc_guid(iid, g),
                 (unsigned long)hr);
        return hr;
    }
    dc_text_hooks_install(s->dc); /* d2d1 glyph runs -> CPU rasterizer (dcomp_textproxy.c) */
    ID2D1DeviceContext_SetTarget(s->dc, (void *)s->bmp);
    DCB_BeginDraw(s->dc);
    /* ClearType cannot render into alpha-only targets (XAML's glyph masks) */
    if (s->fmt == DXGI_FORMAT_A8_UNORM) {
        DCB_(SetTextAntialiasMode, s->dc, D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }
    clip.left = (float)u.left;
    clip.top = (float)u.top;
    clip.right = (float)u.right;
    clip.bottom = (float)u.bottom;
    DCB_PushAxisAlignedClip(s->dc, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
    if (clear) {
        D2D1_COLOR_F c = {0, 0, 0, 0};
        DCB_Clear(s->dc, &c);
    }
    s->drawing = 1;
    s->upd = u;
    off->x = u.left;
    off->y = u.top;
    return S_OK;
}
static HRESULT surf_end(DSurf *s)
{
    HRESULT hr = S_OK;
    if (!s->drawing) {
        return E_FAIL;
    }
    if (s->drawing == 1) {
        DCB_PopAxisAlignedClip(s->dc);
        hr = DCB_EndDraw(s->dc, NULL, NULL);
        ID2D1DeviceContext_SetTarget(s->dc, NULL);
        if (FAILED(hr)) {
            comp_log("surface EndDraw failed 0x%08lX\n", (unsigned long)hr);
        }
        /* the GPU is not back yet: see dc_dev_loss_reportable */
        if (FAILED(hr) && dc_dev_lost() && !dc_dev_loss_reportable()) {
            hr = S_OK;
        }
    }
    if (s->drawing == 2 && s->a8) {
        a8_to_bgra(s);
    }
    /* the client's commands must reach the GPU before we compose */
    if (s->drawing == 2 && s->ctex && s->cdev) {
        ID3D11DeviceContext *cx = NULL;
        ID3D11Device_GetImmediateContext(s->cdev, &cx);
        if (cx) {
            ID3D11DeviceContext_Flush(cx);
            ID3D11DeviceContext_Release(cx);
        }
        g_dc_lifted_drawn = 1;
        {
            static LONG nl;
            if (InterlockedIncrement(&nl) <= 12) {
                SBrush fk;
                int v;
                LONG vv;
                memset(&fk, 0, sizeof fk);
                fk.surface = &s->o;
                comp_log("surface %dx%d (client device) EndDraw #%ld upd (%ld,%ld,%ld,%ld): alpha-px %d\n", s->w, s->h,
                         s->version + 1, s->upd.left, s->upd.top, s->upd.right, s->upd.bottom,
                         comp_surface_census(&fk, &v, &vv));
            }
        }
    }
    s->drawing = 0;
    s->valid = 1;
    s->version++;
    INVALIDATE(&s->o);
    {
        static LONG nlog2;
        if (s->drawing == 0 && s->w == 78 && InterlockedIncrement(&nlog2) <= 3) {
            SBrush fake;
            int valid;
            LONG ver;
            memset(&fake, 0, sizeof fake);
            fake.surface = &s->o;
            comp_log("surface EndDraw (DXGI route) %dx%d tex %p: alpha-px now %d\n", s->w, s->h, (void *)s->tex,
                     comp_surface_census(&fake, &valid, &ver));
        }
    }
    {
        static LONG nlog;
        if (InterlockedIncrement(&nlog) <= 6) {
            SBrush fake;
            int valid;
            LONG ver;
            memset(&fake, 0, sizeof fake);
            fake.surface = &s->o;
            comp_log("surface EndDraw %dx%d -> 0x%08lX, alpha-px now %d\n", s->w, s->h, (unsigned long)hr,
                     comp_surface_census(&fake, &valid, &ver));
        }
    }
    return hr;
}
#define SU(T) ((DSurf *)OBJ_OF(T))
/* IDCompositionSurface (and the XAML-internal extension; one vtable, see DCVT_Surf) */
HRESULT STDMETHODCALLTYPE dcS_BeginDraw(void *This, const RECT *upd, REFIID iid, void **obj, POINT *off)
{
    return surf_begin(SU(This), upd, iid, obj, off, 0, 0, __builtin_return_address(0));
}
HRESULT STDMETHODCALLTYPE dcS_BeginDrawWithClear(void *This, const RECT *upd, REFIID iid, void **obj, POINT *off)
{
    return surf_begin(SU(This), upd, iid, obj, off, 1, 0, __builtin_return_address(0));
}
/* XAML 19041 DCompSurface::BeginDrawWithGutters: (rect, iid, obj, offset, gutters*); the gutters pointer is an
   int-sized local, never written (wine-uwp) */
HRESULT STDMETHODCALLTYPE dcS_BeginDrawWithGutters(void *This, const RECT *upd, REFIID iid, void **obj, POINT *off,
                                                   void *gutters)
{
    (void)gutters;
    return surf_begin(SU(This), upd, iid, obj, off, 0, 0, __builtin_return_address(0));
}
HRESULT STDMETHODCALLTYPE dcS_EndDraw(void *This)
{
    return surf_end(SU(This));
}
HRESULT STDMETHODCALLTYPE dcS_SuspendDraw(void *This)
{
    (void)This;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE dcS_ResumeDraw(void *This)
{
    (void)This;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE dcS_HasValidPixels(void *This, BOOL *r)
{
    if (r) {
        *r = SU(This)->valid;
    }
    return S_OK;
}
HRESULT STDMETHODCALLTYPE dcS_Scroll(void *This, const RECT *scroll, const RECT *clip, int dx, int dy)
{
    DSurf *s = SU(This);
    RECT sc, dst;
    D3D11_BOX box;
    DcDev *d = dc_dev();
    ID3D11DeviceContext *ctx = NULL;
    if (!s->tex || !d || s->drawing) {
        return E_FAIL;
    }
    /* made on a removed device: nothing to scroll */
    if (s->gen != d->gen) {
        ds_ensure(s);
        s->version++;
        INVALIDATE(&s->o);
        return S_OK;
    }
    sc.left = sc.top = 0;
    sc.right = s->w;
    sc.bottom = s->h;
    if (scroll) {
        sc = *scroll;
    }
    dst.left = sc.left + dx;
    dst.right = sc.right + dx;
    dst.top = sc.top + dy;
    dst.bottom = sc.bottom + dy;
    if (clip) {
        if (dst.left < clip->left) {
            dst.left = clip->left;
        }
        if (dst.top < clip->top) {
            dst.top = clip->top;
        }
        if (dst.right > clip->right) {
            dst.right = clip->right;
        }
        if (dst.bottom > clip->bottom) {
            dst.bottom = clip->bottom;
        }
    }
    if (dst.left < 0) {
        dst.left = 0;
    }
    if (dst.top < 0) {
        dst.top = 0;
    }
    if (dst.right > s->w) {
        dst.right = s->w;
    }
    if (dst.bottom > s->h) {
        dst.bottom = s->h;
    }
    if (dst.left >= dst.right || dst.top >= dst.bottom) {
        return S_OK;
    }
    /* overlapping copy through a temporary texture */
    {
        D3D11_TEXTURE2D_DESC td;
        ID3D11Texture2D *tmp = NULL;
        ID3D11Texture2D_GetDesc(s->tex, &td);
        td.Width = (UINT)(dst.right - dst.left);
        td.Height = (UINT)(dst.bottom - dst.top);
        td.BindFlags = 0;
        td.MiscFlags = 0;
        if (SUCCEEDED(ID3D11Device_CreateTexture2D(d->d3d, &td, NULL, &tmp))) {
            ID3D11Device_GetImmediateContext(d->d3d, &ctx);
            box.left = (UINT)(dst.left - dx);
            box.right = (UINT)(dst.right - dx);
            box.top = (UINT)(dst.top - dy);
            box.bottom = (UINT)(dst.bottom - dy);
            box.front = 0;
            box.back = 1;
            ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)tmp, 0, 0, 0, 0, (ID3D11Resource *)s->tex,
                                                      0, &box);
            ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)s->tex, 0, (UINT)dst.left, (UINT)dst.top,
                                                      0, (ID3D11Resource *)tmp, 0, NULL);
            ID3D11DeviceContext_Release(ctx);
            ID3D11Texture2D_Release(tmp);
        }
    }
    s->version++;
    INVALIDATE(&s->o);
    return S_OK;
}
HRESULT STDMETHODCALLTYPE dcS_Resize(void *This, UINT w, UINT h)
{
    DSurf *s = SU(This);
    ID3D11Texture2D *old = s->tex;
    int ow = s->w, oh = s->h;
    HRESULT hr;
    DcDev *cur = dc_dev();
    if (s->drawing) {
        return E_FAIL;
    }
    /* made on a removed device: its pixels are not kept */
    if (old && (!cur || s->gen != cur->gen)) {
        old = NULL;
    }
    if (w > 16384 || h > 16384) {
        return E_INVALIDARG;
    }
    if (old) {
        ID3D11Texture2D_AddRef(old);
    }
    ds_free_gpu(s);
    s->w = (int)w;
    s->h = (int)h;
    hr = (w && h) ? ds_ensure(s) : S_OK;
    if (SUCCEEDED(hr) && old && s->tex) { /* DComp keeps the pixels */
        DcDev *d = dc_dev();
        ID3D11DeviceContext *ctx = NULL;
        D3D11_BOX box;
        box.left = box.top = 0;
        box.front = 0;
        box.back = 1;
        box.right = (UINT)(ow < s->w ? ow : s->w);
        box.bottom = (UINT)(oh < s->h ? oh : s->h);
        if (d && box.right && box.bottom) {
            ID3D11Device_GetImmediateContext(d->d3d, &ctx);
            ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)s->tex, 0, 0, 0, 0, (ID3D11Resource *)old,
                                                      0, &box);
            ID3D11DeviceContext_Release(ctx);
        }
    }
    if (old) {
        ID3D11Texture2D_Release(old);
    }
    s->version++;
    INVALIDATE(&s->o);
    return hr;
}
HRESULT STDMETHODCALLTYPE dcS_Trim(void *This, const RECT *r, UINT n)
{
    (void)This;
    (void)r;
    (void)n;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE dcS_CopySurface(void *This, void *src, const RECT *srcRect, int dx, int dy)
{
    DSurf *s = SU(This);
    CObj *so = dc_surface_from_unknown((IUnknown *)src);
    DSurf *ss = (DSurf *)so;
    DcDev *d = dc_dev();
    ID3D11DeviceContext *ctx = NULL;
    D3D11_BOX box;
    if (!so || !d || !ss->tex || FAILED(ds_ensure(s))) {
        return E_INVALIDARG;
    }
    if (ss->gen != s->gen) {
        return S_OK; /* the source was made on a removed device: nothing to copy */
    }
    box.left = srcRect ? srcRect->left : 0;
    box.top = srcRect ? srcRect->top : 0;
    box.right = srcRect ? srcRect->right : ss->w;
    box.bottom = srcRect ? srcRect->bottom : ss->h;
    box.front = 0;
    box.back = 1;
    ID3D11Device_GetImmediateContext(d->d3d, &ctx);
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)s->tex, 0, (UINT)dx, (UINT)dy, 0,
                                              (ID3D11Resource *)ss->tex, 0, &box);
    ID3D11DeviceContext_Release(ctx);
    s->valid = 1;
    s->version++;
    INVALIDATE(&s->o);
    return S_OK;
}

/* WinRT ICompositionDrawingSurfaceInterop (IUnknown-derived): BeginDraw, EndDraw, Resize(SIZE), Scroll, ResumeDraw,
   SuspendDraw */
typedef struct DSInteropVtbl {
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(void *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(void *);
    ULONG(STDMETHODCALLTYPE *Release)(void *);
    HRESULT(STDMETHODCALLTYPE *BeginDraw)(void *, const RECT *, REFIID, void **, POINT *);
    HRESULT(STDMETHODCALLTYPE *EndDraw)(void *);
    HRESULT(STDMETHODCALLTYPE *Resize)(void *, SIZE);
    HRESULT(STDMETHODCALLTYPE *Scroll)(void *, const RECT *, const RECT *, int, int);
    HRESULT(STDMETHODCALLTYPE *ResumeDraw)(void *);
    HRESULT(STDMETHODCALLTYPE *SuspendDraw)(void *);
} DSInteropVtbl;
static HRESULT STDMETHODCALLTYPE dsi_Resize(void *This, SIZE sz)
{
    return dcS_Resize(This, (UINT)sz.cx, (UINT)sz.cy);
}
static const DSInteropVtbl VT_DSInterop = {hv_QI,      hv_AddRef,  hv_Release,     dcS_BeginDraw,  dcS_EndDraw,
                                           dsi_Resize, dcS_Scroll, dcS_ResumeDraw, dcS_SuspendDraw};
/* ICompositionSurfaceWrapperPartner {09AEF4AE-...} (IUnknown-based, slot 3 = set the IDCompositionSurface the
   wrapper shows). XAML 19041 gives a LoadedImageSurface whose image is not decoded yet a surface made from no
   surface, and attaches the real one here once the pixels exist, or after a resize or device loss. Every drawing
   surface answers it: `fwd` is then drawn in its place (ds_of). */
static const GUID IID_SurfaceWrapperPartner_ = {
        0x09AEF4AE, 0xD045, 0x4AF2, {0x8F, 0x1F, 0x32, 0x0F, 0x92, 0x81, 0x23, 0xF9}};
static HRESULT STDMETHODCALLTYPE wp_Set(void *This, IUnknown *surf)
{
    DSurf *s = (DSurf *)((CView *)This)->obj;
    CObj *o = surf ? dc_surface_from_unknown(surf) : NULL;
    static LONG nlog;
    if (surf && !o) {
        comp_log("surface wrapper %p: SetSurface(%p) is not one of our surfaces\n", (void *)s, (void *)surf);
        return E_INVALIDARG;
    }
    if (o == &s->o) {
        o = NULL;
    }
    comp_assign(&s->fwd, o);
    INVALIDATE(&s->o);
    if (InterlockedIncrement(&nlog) <= 12) {
        comp_log("surface wrapper %p now shows surface %p (%dx%d)\n", (void *)s, (void *)o, o ? ((DSurf *)o)->w : 0,
                 o ? ((DSurf *)o)->h : 0);
    }
    return S_OK;
}
static const struct {
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(void *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(void *);
    ULONG(STDMETHODCALLTYPE *Release)(void *);
    HRESULT(STDMETHODCALLTYPE *SetSurface)(void *, IUnknown *);
} VT_WrapperPartner = {hv_QI, hv_AddRef, hv_Release, wp_Set};
/* {43390DE3-...} (IUnknown-based), slot 3 (const RECT *, NULL = all; IDXGISurface **): the surface's pixels as a
   surface the CPU can map. XAML reads a RenderTargetBitmap back with it (GetPixelsAsync) and saves surfaces. */
static const GUID IID_SurfaceReader_ = {
        0x43390DE3, 0xAC87, 0x4FC4, {0xA8, 0xEE, 0xBE, 0x3A, 0x1F, 0x43, 0xEB, 0xDD}};
static HRESULT STDMETHODCALLTYPE rd_read(void *This, const RECT *rc, IDXGISurface **out)
{
    DSurf *s = ds_of(((CView *)This)->obj);
    DcDev *d;
    D3D11_TEXTURE2D_DESC td;
    D3D11_BOX box;
    ID3D11Texture2D *cpu = NULL;
    ID3D11DeviceContext *imm = NULL;
    HRESULT hr;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    /* those are kept as BGRA */
    if (s->fmt == DXGI_FORMAT_A8_UNORM) {
        return E_NOTIMPL;
    }
    EnterCriticalSection(&g_dc_lock);
    hr = ds_ensure(s);
    d = dc_dev();
    if (SUCCEEDED(hr)) {
        box.left = rc && rc->left > 0 ? rc->left : 0;
        box.top = rc && rc->top > 0 ? rc->top : 0;
        box.right = rc && rc->right < s->w ? rc->right : s->w;
        box.bottom = rc && rc->bottom < s->h ? rc->bottom : s->h;
        box.front = 0;
        box.back = 1;
        hr = (LONG)box.right > (LONG)box.left && (LONG)box.bottom > (LONG)box.top ? S_OK : E_INVALIDARG;
    }
    if (SUCCEEDED(hr)) {
        ID3D11Texture2D_GetDesc(s->tex, &td);
        td.Width = box.right - box.left;
        td.Height = box.bottom - box.top;
        td.Usage = D3D11_USAGE_STAGING;
        td.BindFlags = 0;
        td.MiscFlags = 0;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        hr = ID3D11Device_CreateTexture2D(d->d3d, &td, NULL, &cpu);
    }
    if (SUCCEEDED(hr)) {
        ID3D11Device_GetImmediateContext(d->d3d, &imm);
        ID3D11DeviceContext_CopySubresourceRegion(imm, (ID3D11Resource *)cpu, 0, 0, 0, 0, (ID3D11Resource *)s->tex, 0,
                                                  &box);
        ID3D11DeviceContext_Release(imm);
        hr = ID3D11Texture2D_QueryInterface(cpu, &IID_IDXGISurface, (void **)out);
        ID3D11Texture2D_Release(cpu);
    }
    LeaveCriticalSection(&g_dc_lock);
    comp_log("surface %p %dx%d read back -> 0x%08lX\n", (void *)s, s->w, s->h, (unsigned long)hr);
    return hr;
}
static const void *const VT_SurfaceReader[] = {hv_QI, hv_AddRef, hv_Release, rd_read};
HRESULT dc_surface_qi_extra(CObj *o, REFIID r, void **p)
{
    DSurf *s = (DSurf *)o;
    if (IsEqualGUID(r, &IID_SurfaceReader_)) {
        s->reader.vt = VT_SurfaceReader;
        s->reader.obj = o;
        comp_addref(o);
        *p = &s->reader;
        return S_OK;
    }
    if (IsEqualGUID(r, &IID_SurfaceWrapperPartner_)) {
        s->wpart.vt = &VT_WrapperPartner;
        s->wpart.obj = o;
        comp_addref(o);
        *p = &s->wpart;
        return S_OK;
    }
    if (IsEqualGUID(r, &IID_ICompositionDrawingSurfaceInterop_)) {
        s->interop.vt = &VT_DSInterop;
        s->interop.obj = o;
        comp_addref(o);
        *p = &s->interop;
        return S_OK;
    }
    if (IsEqualGUID(r, &DCIID_Surface)) {
        s->surf.vt = DCVT_Surf;
        s->surf.obj = o;
        comp_addref(o);
        *p = &s->surf;
        return S_OK;
    }
    if (IsEqualGUID(r, &DCIID_VirtualSurface)) {
        s->vsurf.vt = DCVT_VSurf;
        s->vsurf.obj = o;
        comp_addref(o);
        *p = &s->vsurf;
        return S_OK;
    }
    /* IDCompositionSurfaceInternal: only the first 32 bits are known (wine-uwp); log the full IID */
    if (r->Data1 == 0x5680c979) {
        char g[40];
        comp_log("QI IDCompositionSurfaceInternal %s answered (layout: wine-uwp)\n", dc_guid(r, g));
        s->sint.vt = DCVT_SurfInt;
        s->sint.obj = o;
        comp_addref(o);
        *p = &s->sint;
        return S_OK;
    }
    return E_NOINTERFACE;
}

/* ============================ WinRT: graphics device, drawing surface properties ============================ */
#define DS(T) ((DSurf *)OBJ_OF(T))
HRESULT STDMETHODCALLTYPE CI_(ICompositionDrawingSurface, get_AlphaMode)(W(ICompositionDrawingSurface) * This,
                                                                         Windows_Graphics_DirectX_DirectXAlphaMode *r)
{
    *r = (int)DS(This)->am;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionDrawingSurface,
                              get_PixelFormat)(W(ICompositionDrawingSurface) * This,
                                               Windows_Graphics_DirectX_DirectXPixelFormat *r)
{
    *r = DS(This)->pixfmt;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionDrawingSurface, get_Size)(W(ICompositionDrawingSurface) * This,
                                                                    Windows_Foundation_Size *r)
{
    r->Width = (float)DS(This)->w;
    r->Height = (float)DS(This)->h;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionDrawingSurface2, get_SizeInt32)(W(ICompositionDrawingSurface2) * This,
                                                                          Windows_Graphics_SizeInt32 *r)
{
    r->Width = DS(This)->w;
    r->Height = DS(This)->h;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionDrawingSurface2, Resize)(W(ICompositionDrawingSurface2) * This,
                                                                   Windows_Graphics_SizeInt32 sz)
{
    return dcS_Resize(&OBJ_OF(This)->views[0], (UINT)sz.Width, (UINT)sz.Height);
}
static HRESULT ds_new(CObj *comp, int w, int h, int pf, int am, int virt, REFIID iid, void **out)
{
    CObj *o;
    HRESULT hr;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    o = dc_create_surface(comp, w, h, (DXGI_FORMAT)pf, (DXGI_ALPHA_MODE)am, virt);
    if (!o) {
        return E_FAIL;
    }
    hr = comp_qi(o, iid, out);
    comp_release(o);
    return hr;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionGraphicsDevice,
                              CreateDrawingSurface)(W(ICompositionGraphicsDevice) * This, Windows_Foundation_Size sz,
                                                    Windows_Graphics_DirectX_DirectXPixelFormat pf,
                                                    Windows_Graphics_DirectX_DirectXAlphaMode am,
                                                    W(ICompositionDrawingSurface) * *r)
{
    return ds_new(OBJ_OF(This)->comp, (int)(sz.Width + 0.5f), (int)(sz.Height + 0.5f), (int)pf, (int)am, 0,
                  &IID_(ICompositionDrawingSurface), (void **)r);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionGraphicsDevice2,
                              CreateDrawingSurface2)(W(ICompositionGraphicsDevice2) * This,
                                                     Windows_Graphics_SizeInt32 sz,
                                                     Windows_Graphics_DirectX_DirectXPixelFormat pf,
                                                     Windows_Graphics_DirectX_DirectXAlphaMode am,
                                                     W(ICompositionDrawingSurface) * *r)
{
    return ds_new(OBJ_OF(This)->comp, sz.Width, sz.Height, (int)pf, (int)am, 0, &IID_(ICompositionDrawingSurface),
                  (void **)r);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionGraphicsDevice2,
                              CreateVirtualDrawingSurface)(W(ICompositionGraphicsDevice2) * This,
                                                           Windows_Graphics_SizeInt32 sz,
                                                           Windows_Graphics_DirectX_DirectXPixelFormat pf,
                                                           Windows_Graphics_DirectX_DirectXAlphaMode am,
                                                           W(ICompositionVirtualDrawingSurface) * *r)
{
    return ds_new(OBJ_OF(This)->comp, sz.Width, sz.Height, (int)pf, (int)am, 1,
                  &IID_(ICompositionVirtualDrawingSurface), (void **)r);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionGraphicsDevice, add_RenderingDeviceReplaced)(
        W(ICompositionGraphicsDevice) * This,
        Windows_Foundation_TypedEventHandler_2__Windows_UI_Composition_CompositionGraphicsDevice__Windows_UI_Composition_RenderingDeviceReplacedEventArgs
                *h,
        Windows_Foundation_EventRegistrationToken *t)
{
    (void)This;
    (void)h;
    if (t) {
        t->Value = 1;
    }
    return S_OK;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionGraphicsDevice,
                              remove_RenderingDeviceReplaced)(W(ICompositionGraphicsDevice) * This,
                                                              Windows_Foundation_EventRegistrationToken t)
{
    (void)This;
    (void)t;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionGraphicsDevice3, Trim)(W(ICompositionGraphicsDevice3) * This)
{
    (void)This;
    return S_OK;
}

typedef struct CInteropVtbl {
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(void *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(void *);
    ULONG(STDMETHODCALLTYPE *Release)(void *);
    HRESULT(STDMETHODCALLTYPE *CreateCompositionSurfaceForHandle)(void *, HANDLE, W(ICompositionSurface) **);
    HRESULT(STDMETHODCALLTYPE *CreateCompositionSurfaceForSwapChain)(void *, IUnknown *, W(ICompositionSurface) **);
    HRESULT(STDMETHODCALLTYPE *CreateGraphicsDevice)(void *, IUnknown *, W(ICompositionGraphicsDevice) **);
} CInteropVtbl;
static HRESULT STDMETHODCALLTYPE ci_Handle(void *This, HANDLE h, W(ICompositionSurface) * *r)
{
    (void)This;
    (void)h;
    if (r) {
        *r = NULL;
    }
    return comp_unimpl("ICompositorInterop.CreateCompositionSurfaceForHandle");
}
static HRESULT STDMETHODCALLTYPE ci_Swap(void *This, IUnknown *s, W(ICompositionSurface) * *r)
{
    (void)This;
    (void)s;
    if (r) {
        *r = NULL;
    }
    return comp_unimpl("ICompositorInterop.CreateCompositionSurfaceForSwapChain");
}
static HRESULT STDMETHODCALLTYPE ci_Dev(void *This, IUnknown *renderingDevice, W(ICompositionGraphicsDevice) * *r)
{
    CObj *o;
    HRESULT hr;
    if (!r) {
        return E_POINTER;
    }
    *r = NULL;
    if (renderingDevice) {
        hr = dc_set_rendering_device(renderingDevice);
        if (FAILED(hr)) {
            comp_log("CreateGraphicsDevice: rendering device not usable (0x%08lX); using the default device\n",
                     (unsigned long)hr);
        }
    }
    o = comp_new(CLS_CompositionGraphicsDevice, OBJ_OF(This));
    if (!o) {
        return E_OUTOFMEMORY;
    }
    hr = comp_qi(o, &IID_(ICompositionGraphicsDevice), (void **)r);
    comp_release(o);
    return hr;
}
static const CInteropVtbl VT_CInterop = {hv_QI, hv_AddRef, hv_Release, ci_Handle, ci_Swap, ci_Dev};
HRESULT dc_compositor_interop_qi(CObj *o, REFIID r, void **p)
{
    Compositor *c = (Compositor *)o;
    if (IsEqualGUID(r, &IID_ICompositorInterop_)) {
        c->compInterop.vt = &VT_CInterop;
        c->compInterop.obj = o;
        comp_addref(o);
        *p = &c->compInterop;
        return S_OK;
    }
    return E_NOINTERFACE;
}
/* ICompositorPrivate5 slot 6 */
HRESULT STDMETHODCALLTYPE dcX_CreateCompositionSurfaceForDCompositionSurface(void *This, IUnknown *surf, void **out)
{
    CObj *o;
    HRESULT hr;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    /* no surface yet: an empty wrapper, filled through ICompositionSurfaceWrapperPartner (wp_Set). E_INVALIDARG here
       was a fail-fast in XAML. */
    if (!surf) {
        o = dc_create_surface(((CView *)This)->obj, 0, 0, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, 0);
        if (!o) {
            return E_OUTOFMEMORY;
        }
        hr = comp_qi(o, &IID_(ICompositionSurface), out);
        comp_release(o);
        return hr;
    }
    o = dc_surface_from_unknown(surf);
    if (!o) {
        return E_INVALIDARG;
    }
    return comp_qi(o, &IID_(ICompositionSurface), out);
}

/* ============================ surface brush ============================ */
static void sb_init(CObj *o)
{
    SBrush *b = (SBrush *)o;
    b->stretch = 1;
    b->interp = 1;
    b->hr = b->vr = 0.5f;
    b->scale.X = b->scale.Y = 1.0f;
    b->tm.M11 = b->tm.M22 = 1.0f;
}
static void sb_destroy(CObj *o)
{
    SBrush *b = (SBrush *)o;
    if (b->surface) {
        comp_release(b->surface);
    }
    if (b->xsurf) {
        b->xsurf->lpVtbl->Release(b->xsurf);
    }
}
/* a brush's surface: ours directly, or a XAML surface (LoadedImageSurface) whose real surface XAML creates only once
   the image is decoded. Such a surface is kept (xsurf) and resolved through its facade partner when the brush is
   drawn (sb_resolve). */
static void sb_set(SBrush *b, void *v, const char *what)
{
    CObj *o = comp_obj_of_any(v, what);
    if (b->xsurf) {
        b->xsurf->lpVtbl->Release(b->xsurf);
        b->xsurf = NULL;
    }
    comp_assign(&b->surface, o);
    /* a XAML surface is kept also when it named a real surface: XAML swaps the real surface behind it (sb_resolve) */
    if (v && comp_is_foreign(v)) {
        b->xsurf = (IUnknown *)v;
        b->xsurf->lpVtbl->AddRef(b->xsurf);
        b->xcheck = GetTickCount();
    }
}
/* The real surface behind a XAML surface changes: a LoadedImageSurface shows an empty placeholder until its image is
   decoded, and another surface after a scale change or device loss. The brush asks again when drawn: every time
   while it has nothing to show, else every half second. */
static void sb_resolve(SBrush *b)
{
    static const GUID IID_FacadePartner = {
            0x3C1C3D30, 0x7C6F, 0x40C2, {0x89, 0x43, 0xB1, 0x51, 0xF3, 0x6E, 0xE0, 0x8D}};
    IUnknown *fp = NULL;
    void *real = NULL;
    CObj *o = NULL;
    static LONG nlog;
    DWORD now;
    if (!b->xsurf) {
        return;
    }
    now = GetTickCount();
    if (b->surface && (!ds_of(b->surface) || ds_of(b->surface)->valid) && now - b->xcheck < 500) {
        return;
    }
    b->xcheck = now;
    if (FAILED(b->xsurf->lpVtbl->QueryInterface(b->xsurf, &IID_FacadePartner, (void **)&fp)) || !fp) {
        return;
    }
    if (SUCCEEDED(xaml_facade_GetRealSurface(fp, &real)) && real) {
        if (!comp_is_foreign(real)) {
            o = OBJ_OF(real);
        }
        if (o && o != b->surface) {
            comp_assign(&b->surface, o);
            INVALIDATE(&b->o);
            if (InterlockedIncrement(&nlog) <= 20) {
                comp_log("SurfaceBrush %p: XAML surface %p now shows real surface %p\n", (void *)b, (void *)b->xsurf,
                         (void *)o);
            }
        }
        wxr_Release(real);
    }
    fp->lpVtbl->Release(fp);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositor, CreateSurfaceBrush)(W(ICompositor) * This, W(ICompositionSurfaceBrush) * *r)
{
    CObj *o;
    HRESULT hr;
    if (!r) {
        return E_POINTER;
    }
    o = comp_new(CLS_CompositionSurfaceBrush, OBJ_OF(This));
    if (!o) {
        return E_OUTOFMEMORY;
    }
    hr = comp_qi(o, &IID_(ICompositionSurfaceBrush), (void **)r);
    comp_release(o);
    return hr;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositor, CreateSurfaceBrush_2)(W(ICompositor) * This, W(ICompositionSurface) * surf,
                                                                 W(ICompositionSurfaceBrush) * *r)
{
    HRESULT hr = CI_ICompositor_CreateSurfaceBrush(This, r);
    if (SUCCEEDED(hr) && surf) {
        sb_set((SBrush *)OBJ_OF(*r), surf, "CreateSurfaceBrush");
    }
    return hr;
}
#define SB(T) ((SBrush *)OBJ_OF(T))
HRESULT STDMETHODCALLTYPE CI_(ICompositionSurfaceBrush, get_Surface)(W(ICompositionSurfaceBrush) * This,
                                                                     W(ICompositionSurface) * *r)
{
    return comp_return(SB(This)->surface, &IID_(ICompositionSurface), (void **)r);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionSurfaceBrush, put_Surface)(W(ICompositionSurfaceBrush) * This,
                                                                     W(ICompositionSurface) * v)
{
    sb_set(SB(This), v, "SurfaceBrush.put_Surface");
    INVALIDATE(OBJ_OF(This));
    return S_OK;
}
#define SBP(Iface, name, type, field)                                           \
    HRESULT STDMETHODCALLTYPE CI_(Iface, get_##name)(W(Iface) * This, type * r) \
    {                                                                           \
        *r = (type)SB(This)->field;                                             \
        return S_OK;                                                            \
    }                                                                           \
    HRESULT STDMETHODCALLTYPE CI_(Iface, put_##name)(W(Iface) * This, type v)   \
    {                                                                           \
        SB(This)->field = v;                                                    \
        INVALIDATE(OBJ_OF(This));                                               \
        return S_OK;                                                            \
    }
SBP(ICompositionSurfaceBrush, BitmapInterpolationMode, Windows_UI_Composition_CompositionBitmapInterpolationMode,
    interp)
SBP(ICompositionSurfaceBrush, HorizontalAlignmentRatio, float, hr)
SBP(ICompositionSurfaceBrush, VerticalAlignmentRatio, float, vr)
SBP(ICompositionSurfaceBrush, Stretch, Windows_UI_Composition_CompositionStretch, stretch)
SBP(ICompositionSurfaceBrush2, AnchorPoint, V2, anchor)
SBP(ICompositionSurfaceBrush2, CenterPoint, V2, center)
SBP(ICompositionSurfaceBrush2, Offset, V2, offset)
SBP(ICompositionSurfaceBrush2, RotationAngle, float, rotation)
SBP(ICompositionSurfaceBrush2, Scale, V2, scale)
SBP(ICompositionSurfaceBrush2, TransformMatrix, M32, tm)
SBP(ICompositionSurfaceBrush3, SnapToPixels, boolean, snap)
HRESULT STDMETHODCALLTYPE CI_(ICompositionSurfaceBrush2,
                              get_RotationAngleInDegrees)(W(ICompositionSurfaceBrush2) * This, float *r)
{
    *r = SB(This)->rotation * (180.0f / 3.14159265358979f);
    return S_OK;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionSurfaceBrush2,
                              put_RotationAngleInDegrees)(W(ICompositionSurfaceBrush2) * This, float v)
{
    SB(This)->rotation = v * (3.14159265358979f / 180.0f);
    INVALIDATE(OBJ_OF(This));
    return S_OK;
}

static void sb_dest(SBrush *b, float iw, float ih, float w, float h, float *dx, float *dy, float *dw, float *dh)
{
    float sx = 1, sy = 1;
    switch (b->stretch) {
    case 0:
        break;
    case 2: {
        float k = w / iw < h / ih ? w / iw : h / ih;
        sx = sy = k;
        break;
    }
    case 3: {
        float k = w / iw > h / ih ? w / iw : h / ih;
        sx = sy = k;
        break;
    }
    default:
        sx = w / iw;
        sy = h / ih;
        break;
    }
    *dw = iw * sx;
    *dh = ih * sy;
    *dx = (w - *dw) * b->hr;
    *dy = (h - *dh) * b->vr;
}
void comp_surface_draw(void *rtp, SBrush *b, float w, float h, float opacity)
{
    ID2D1DeviceContext *dc = (ID2D1DeviceContext *)rtp;
    DSurf *s;
    D2D1_RECT_F d, clip;
    float dx, dy, dw, dh;
    D2D1_INTERPOLATION_MODE im;
    sb_resolve(b);
    s = ds_of(b->surface);
    if (!s || !s->w || !s->h || FAILED(ds_ensure(s))) {
        return;
    }
    /* the client's late work (WinUI 3: D2D fills submitted after EndDraw) must reach the GPU first */
    if (s->cdev && s->ctex) {
        ID3D11DeviceContext *cx = NULL;
        ID3D11Device_GetImmediateContext(s->cdev, &cx);
        if (cx) {
            ID3D11DeviceContext_Flush(cx);
            ID3D11DeviceContext_Release(cx);
        }
    }
    /* content visual without a size: natural size */
    if (w <= 0 || h <= 0) {
        w = (float)s->w;
        h = (float)s->h;
    }
    sb_dest(b, (float)s->w, (float)s->h, w, h, &dx, &dy, &dw, &dh);
    d.left = dx;
    d.top = dy;
    d.right = dx + dw;
    d.bottom = dy + dh;
    clip.left = 0;
    clip.top = 0;
    clip.right = w;
    clip.bottom = h;
    im = b->interp == 0 ? D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_INTERPOLATION_MODE_LINEAR;
    DCB_PushAxisAlignedClip(dc, &clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    DCB_DrawBitmap(dc, s->bmp, &d, opacity,
                   (D2D1_BITMAP_INTERPOLATION_MODE)(im == D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR ? 0 : 1), NULL);
    DCB_PopAxisAlignedClip(dc);
}
void *comp_surface_make_brush(void *rtp, SBrush *b, float x, float y, float w, float h, float opacity)
{
    ID2D1DeviceContext *dc = (ID2D1DeviceContext *)rtp;
    DSurf *s;
    ID2D1BitmapBrush *bb = NULL;
    D2D1_BITMAP_BRUSH_PROPERTIES pp;
    D2D1_BRUSH_PROPERTIES bp;
    float dx, dy, dw, dh;
    sb_resolve(b);
    s = ds_of(b->surface);
    if (!s || !s->w || !s->h || FAILED(ds_ensure(s))) {
        return NULL;
    }
    sb_dest(b, (float)s->w, (float)s->h, w, h, &dx, &dy, &dw, &dh);
    pp.extendModeX = D2D1_EXTEND_MODE_CLAMP;
    pp.extendModeY = D2D1_EXTEND_MODE_CLAMP;
    pp.interpolationMode =
            b->interp == 0 ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR;
    bp.opacity = opacity;
    bp.transform._11 = dw / s->w;
    bp.transform._12 = 0;
    bp.transform._21 = 0;
    bp.transform._22 = dh / s->h;
    bp.transform._31 = x + dx;
    bp.transform._32 = y + dy;
    if (FAILED(dc->lpVtbl->Base.CreateBitmapBrush((ID2D1RenderTarget *)dc, (ID2D1Bitmap *)s->bmp, &pp, &bp, &bb))) {
        return NULL;
    }
    return bb;
}
/* the D2D bitmap and pixel size behind a surface brush (nine-grid slicing in dcomp_render.c); NULL when it has no
   drawable surface */
void *comp_surface_bitmap(SBrush *b, int *w, int *h)
{
    DSurf *s;
    if (b) {
        sb_resolve(b);
    }
    s = b ? ds_of(b->surface) : NULL;
    if (!s || !s->w || !s->h || FAILED(ds_ensure(s))) {
        return NULL;
    }
    *w = s->w;
    *h = s->h;
    return s->bmp;
}
/* a surface brush as an opacity mask over (0,0,w,h): its bitmap (not AddRef'd) and where it lands (the same
   placement as comp_surface_make_brush); NULL when it has no drawable surface */
void *comp_surface_mask_rect(SBrush *b, float w, float h, D2D1_RECT_F *dst, D2D1_RECT_F *src)
{
    DSurf *s;
    float dx, dy, dw, dh;
    sb_resolve(b);
    s = ds_of(b->surface);
    if (!s || !s->w || !s->h || FAILED(ds_ensure(s))) {
        return NULL;
    }
    sb_dest(b, (float)s->w, (float)s->h, w, h, &dx, &dy, &dw, &dh);
    dst->left = dx;
    dst->top = dy;
    dst->right = dx + dw;
    dst->bottom = dy + dh;
    src->left = 0;
    src->top = 0;
    src->right = (float)s->w;
    src->bottom = (float)s->h;
    return s->bmp;
}
/* diagnostics (tree dump): has the surface been drawn (valid, version), and how many pixels have non-zero alpha (GPU
   copy to a staging texture) */
int comp_surface_census(SBrush *b, int *valid, LONG *version)
{
    DSurf *s;
    DcDev *d = dc_dev();
    D3D11_TEXTURE2D_DESC td;
    ID3D11Texture2D *st = NULL;
    ID3D11DeviceContext *ctx = NULL;
    D3D11_MAPPED_SUBRESOURCE m;
    int n = -1, x, y, bpp;
    s = b ? ds_of(b->surface) : NULL;
    if (!s || !d) {
        return -1;
    }
    *valid = s->valid;
    *version = s->version;
    if (!s->tex) {
        return -1;
    }
    ID3D11Texture2D_GetDesc(s->tex, &td);
    td.BindFlags = 0;
    td.MiscFlags = 0;
    td.Usage = D3D11_USAGE_STAGING;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    bpp = td.Format == DXGI_FORMAT_A8_UNORM ? 1 : 4;
    if (FAILED(ID3D11Device_CreateTexture2D(d->d3d, &td, NULL, &st))) {
        return -1;
    }
    ID3D11Device_GetImmediateContext(d->d3d, &ctx);
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)st, (ID3D11Resource *)s->tex);
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
        n = 0;
        for (y = 0; y < (int)td.Height; y++) {
            const BYTE *r = (const BYTE *)m.pData + (size_t)y * m.RowPitch;
            for (x = 0; x < (int)td.Width; x++) {
                if (r[x * bpp + bpp - 1]) {
                    n++;
                }
            }
        }
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)st, 0);
    }
    ID3D11DeviceContext_Release(ctx);
    ID3D11Texture2D_Release(st);
    return n;
}
/* content visuals: the surface of a brush (for IDCompositionVisual::SetContent) */
void dc_surface_register(void)
{
    g_impl[CLS_CompositionGraphicsDevice].size = sizeof(CObj);
    g_impl[CLS_CompositionDrawingSurface].size = sizeof(DSurf);
    g_impl[CLS_CompositionDrawingSurface].init = ds_init;
    g_impl[CLS_CompositionDrawingSurface].destroy = ds_destroy;
    g_impl[CLS_CompositionDrawingSurface].qi_extra = dc_surface_qi_extra;
    g_impl[CLS_CompositionVirtualDrawingSurface].size = sizeof(DSurf);
    g_impl[CLS_CompositionSurfaceBrush].size = sizeof(SBrush);
    g_impl[CLS_CompositionSurfaceBrush].init = sb_init;
    g_impl[CLS_CompositionSurfaceBrush].destroy = sb_destroy;
}
