/* dcomp_capture.c - a visual drawn into pixels the CPU can read: slot 8 of the visual partner {92179CC0-...}, which
   XAML's RenderTargetBitmap uses (RenderAsync; Paint 3D turns a text box into its picture this way).
     HRESULT Capture(IVisual *transformParent, graphics device, UINT w, UINT h, DXGI_FORMAT, DXGI_ALPHA_MODE,
                     IAsyncOperation<ICompositionSurface> **)
   XAML asks the resulting surface for {FD175946-...} (slot 12: state, 1 = the pixels are there) and {374B307F-...}
   (slot 10: NULL, IDXGISurface **), maps that surface and copies its rows.
   The capture is done before the operation is returned, so its handler runs from put_Completed. Operation and surface
   are one object. */
#include "dcomp_priv.h"

static const GUID IID_CaptureState_ = {0xFD175946, 0xF5F6, 0x446F, {0xAD, 0x1E, 0x51, 0xE1, 0x16, 0x07, 0x14, 0x02}};
static const GUID IID_CapturePixels_ = {0x374B307F, 0x8B79, 0x4BC6, {0xA9, 0x05, 0x2A, 0x2B, 0x47, 0x2D, 0xD2, 0xF4}};
static const GUID IID_Inspectable_ = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
static const GUID IID_Agile_ = {0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}};

typedef struct Capture Capture;
typedef struct CapView {
    const void *vt;
    Capture *c;
} CapView;
struct Capture {
    CapView op, surface, state, pixels;
    LONG ref;
    IDXGISurface *bits; /* staging texture */
    IUnknown *handler;
};
#define CAP(p) (((CapView *)(p))->c)

static HRESULT STDMETHODCALLTYPE cap_qi(void *This, REFIID r, void **p)
{
    Capture *c = CAP(This);
    if (!p) {
        return E_POINTER;
    }
    if (IsEqualGUID(r, &IID_CaptureState_)) {
        *p = &c->state;
    } else if (IsEqualGUID(r, &IID_CapturePixels_)) {
        *p = &c->pixels;
    } else if (IsEqualGUID(r, &IID_Windows_UI_Composition_ICompositionSurface)) {
        *p = &c->surface;
    } else if (IsEqualGUID(r, &IID_IUnknown) || IsEqualGUID(r, &IID_Inspectable_) || IsEqualGUID(r, &IID_Agile_)) {
        *p = &c->op;
    } else {
        *p = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&c->ref);
    return S_OK;
}
static ULONG STDMETHODCALLTYPE cap_addref(void *This)
{
    return (ULONG)InterlockedIncrement(&CAP(This)->ref);
}
static ULONG STDMETHODCALLTYPE cap_release(void *This)
{
    Capture *c = CAP(This);
    LONG n = InterlockedDecrement(&c->ref);
    if (!n) {
        if (c->handler) {
            wxr_Release(c->handler);
        }
        wxr_Release(c->bits);
        HeapFree(GetProcessHeap(), 0, c);
    }
    return (ULONG)n;
}
static HRESULT STDMETHODCALLTYPE cap_iids(void *This, ULONG *n, IID **iids)
{
    (void)This;
    *n = 0;
    *iids = NULL;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cap_name(void *This, HSTRING *s)
{
    (void)This;
    *s = NULL;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cap_trust(void *This, TrustLevel *l)
{
    (void)This;
    *l = BaseTrust;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cap_unused(void *This)
{
    (void)This;
    return E_NOTIMPL;
}
/* AsyncOperationCompletedHandler::Invoke(operation, AsyncStatus) */
typedef struct Handler {
    const struct {
        HRESULT(STDMETHODCALLTYPE *QueryInterface)(void *, REFIID, void **);
        ULONG(STDMETHODCALLTYPE *AddRef)(void *);
        ULONG(STDMETHODCALLTYPE *Release)(void *);
        HRESULT(STDMETHODCALLTYPE *Invoke)(void *, void *, int);
    } *vt;
} Handler;
static HRESULT STDMETHODCALLTYPE cap_put_completed(void *This, Handler *h)
{
    Capture *c = CAP(This);
    if (!h) {
        return S_OK;
    }
    if (c->handler) {
        return (HRESULT)0x80000018L; /* E_ILLEGAL_DELEGATE_ASSIGNMENT */
    }
    h->vt->AddRef(h);
    c->handler = (IUnknown *)h;
    return h->vt->Invoke(h, This, 1);
}
static HRESULT STDMETHODCALLTYPE cap_get_completed(void *This, IUnknown **h)
{
    *h = CAP(This)->handler;
    if (*h) {
        wxr_AddRef(*h);
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cap_results(void *This, void **surface)
{
    if (!surface) {
        return E_POINTER;
    }
    *surface = &CAP(This)->surface;
    cap_addref(This);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cap_state(void *This, int *state)
{
    (void)This;
    *state = 1;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE cap_pixels(void *This, const RECT *rc, IDXGISurface **out)
{
    (void)rc;
    *out = CAP(This)->bits;
    IDXGISurface_AddRef(*out);
    return S_OK;
}
#define CAP_BASE cap_qi, cap_addref, cap_release, cap_iids, cap_name, cap_trust
static const void *const VT_CapOp[] = {CAP_BASE, cap_put_completed, cap_get_completed, cap_results};
static const void *const VT_CapSurface[] = {CAP_BASE};
static const void *const VT_CapState[] = {CAP_BASE,   cap_unused, cap_unused, cap_unused, cap_unused,
                                          cap_unused, cap_unused, cap_state,  cap_unused, cap_unused};
static const void *const VT_CapPixels[] = {CAP_BASE,   cap_unused, cap_unused, cap_unused,
                                           cap_unused, cap_pixels, cap_unused, cap_unused};

HRESULT dc_capture_op(Visual *v, void *transform_parent, UINT w, UINT h, DXGI_FORMAT fmt, void **op)
{
    IDXGISurface *bits = NULL;
    Capture *c;
    HRESULT hr;
    if (!op) {
        return E_POINTER;
    }
    *op = NULL;
    if (fmt != DXGI_FORMAT_B8G8R8A8_UNORM) {
        return E_INVALIDARG;
    }
    hr = dc_draw_to_cpu(v, transform_parent ? dc_visual_from(transform_parent) : NULL, w, h, &bits);
    comp_log("capture of a visual, %ux%u -> 0x%08lX\n", w, h, (unsigned long)hr);
    if (FAILED(hr)) {
        return hr;
    }
    c = (Capture *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *c);
    if (!c) {
        IDXGISurface_Release(bits);
        return E_OUTOFMEMORY;
    }
    c->op.vt = VT_CapOp;
    c->surface.vt = VT_CapSurface;
    c->state.vt = VT_CapState;
    c->pixels.vt = VT_CapPixels;
    c->op.c = c->surface.c = c->state.c = c->pixels.c = c;
    c->ref = 1;
    c->bits = bits;
    *op = &c->op;
    return S_OK;
}
