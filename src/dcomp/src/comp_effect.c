/* comp_effect.c - CompositionEffectFactory / CompositionEffectBrush. A factory walks its effect graph once and
   collects every colour layer (D2D1 Flood effects), composited in graph order and made opaque: what acrylic looks
   like when Windows falls back (transparency effects off). A graph without colour layers draws nothing. Every
   factory also keeps its graph as D2D effects (eff_build_graph): a brush with a backdrop source (Mica's blurred
   wallpaper, acrylic's backdrop) is drawn through that graph with real D2D effects instead. */
#include "comp_types.h"

#define CI_(i, m) CI_##i##_##m

/* Composite graphs: WinUI's animated icons build mattes and masks as CompositeEffect(Mode, source parameters) over
   surface brushes of CompositionVisualSurfaces. The factory records the mode and parameter names in input order;
   dcomp_render.c draws them with the D2D Composite effect. */
#define EFF_MAXSRC 8
/* Layered graphs: any other graph without colour layers whose leaves are source parameters (the Store's tile icons:
   Opacity/Blend/Composite over two brushes, faded in by animating 'OpacityEffect.Opacity'). Such a brush draws its
   sources bottom to top, each with the product of the Opacity / CrossFade weights above it (lop); lopname = "<effect
   name>." of the nearest such effect. Blend modes, blurs and saturation are not applied. */
typedef struct EffFact {
    CObj o;
    Col color;
    BYTE has;
    BYTE composite;
    BYTE layered;
    UINT32 mode;
    int nsrc;
    WCHAR names[EFF_MAXSRC][40];
    float lop[EFF_MAXSRC];
    WCHAR lopname[EFF_MAXSRC][40];
    EffGraph *graph;
} EffFact;
typedef struct EffBrush {
    CObj o;
    Col color;
    BYTE has;
    BYTE composite;
    BYTE layered;
    UINT32 mode;
    int nsrc;
    WCHAR names[EFF_MAXSRC][40];
    float lop[EFF_MAXSRC];
    WCHAR lopname[EFF_MAXSRC][40];
    CObj *srcs[EFF_MAXSRC];
    CObj *fact;
    EffGraph *own; /* the factory's graph with this brush's colours; NULL until it sets one */
} EffBrush;

static const GUID IID_GfxEffectD2D1Interop_ = {
        0x2FC57384, 0xA068, 0x44D7, {0xA3, 0x31, 0x30, 0x98, 0x2F, 0xCF, 0x71, 0x77}};
static const GUID CLSID_D2D1Flood_ = {0x61C23C20, 0xAE69, 0x4D8E, {0x94, 0xCF, 0x50, 0x07, 0x8D, 0xF6, 0x38, 0xF2}};

/* IGraphicsEffectD2D1Interop (Win10 windows.graphics.effects.interop.h, IUnknown-based): how an effect description
   (Win2D or Windows.UI.Composition) tells us its D2D effect, properties and sources. */
WXR_INLINE HRESULT gfx_GetEffectId(void *ip, GUID *id)
{
    return WXR_SLOT(ip, 3, HRESULT(STDMETHODCALLTYPE *)(void *, GUID *))(ip, id);
}
WXR_INLINE HRESULT gfx_GetPropertyCount(void *ip, UINT *n)
{
    return WXR_SLOT(ip, 5, HRESULT(STDMETHODCALLTYPE *)(void *, UINT *))(ip, n);
}
/* the property value is an IPropertyValue */
WXR_INLINE HRESULT gfx_GetProperty(void *ip, UINT i, IUnknown **value)
{
    return WXR_SLOT(ip, 6, HRESULT(STDMETHODCALLTYPE *)(void *, UINT, IUnknown **))(ip, i, value);
}
WXR_INLINE HRESULT gfx_GetSource(void *ip, UINT i, IUnknown **source)
{
    return WXR_SLOT(ip, 7, HRESULT(STDMETHODCALLTYPE *)(void *, UINT, IUnknown **))(ip, i, source);
}
WXR_INLINE HRESULT gfx_GetSourceCount(void *ip, UINT *n)
{
    return WXR_SLOT(ip, 8, HRESULT(STDMETHODCALLTYPE *)(void *, UINT *))(ip, n);
}

/* IGraphicsEffect and ICompositionEffectSourceParameter (WinRT): both have get_Name in slot 6 */
WXR_INLINE HRESULT gfx_effect_get_Name(void *effect, HSTRING *name)
{
    return WXR_SLOT(effect, 6, HRESULT(STDMETHODCALLTYPE *)(void *, HSTRING *))(effect, name);
}
WXR_INLINE HRESULT effect_param_get_Name(void *param, HSTRING *name)
{
    return WXR_SLOT(param, 6, HRESULT(STDMETHODCALLTYPE *)(void *, HSTRING *))(param, name);
}

/* IPropertyValue (windows.foundation.h): the getters used for effect properties. get_Type answers a PropertyType. */
WXR_INLINE HRESULT pv_get_Type(void *pv, int *type)
{
    return WXR_SLOT(pv, 6, HRESULT(STDMETHODCALLTYPE *)(void *, int *))(pv, type);
}
WXR_INLINE HRESULT pv_GetInt32(void *pv, INT32 *v)
{
    return WXR_SLOT(pv, 11, HRESULT(STDMETHODCALLTYPE *)(void *, INT32 *))(pv, v);
}
WXR_INLINE HRESULT pv_GetUInt32(void *pv, UINT32 *v)
{
    return WXR_SLOT(pv, 12, HRESULT(STDMETHODCALLTYPE *)(void *, UINT32 *))(pv, v);
}
WXR_INLINE HRESULT pv_GetSingle(void *pv, float *v)
{
    return WXR_SLOT(pv, 15, HRESULT(STDMETHODCALLTYPE *)(void *, float *))(pv, v);
}
WXR_INLINE HRESULT pv_GetDouble(void *pv, double *v)
{
    return WXR_SLOT(pv, 16, HRESULT(STDMETHODCALLTYPE *)(void *, double *))(pv, v);
}
WXR_INLINE HRESULT pv_GetBoolean(void *pv, BYTE *v)
{
    return WXR_SLOT(pv, 18, HRESULT(STDMETHODCALLTYPE *)(void *, BYTE *))(pv, v);
}
WXR_INLINE HRESULT pv_GetSingleArray(void *pv, UINT32 *n, float **v)
{
    return WXR_SLOT(pv, 33, HRESULT(STDMETHODCALLTYPE *)(void *, UINT32 *, float **))(pv, n, v);
}

/* Colour layers are visited sources-first, so later (upper) layers are composited over earlier ones. */
static void eff_walk(IUnknown *e, float acc[4], int *found, int depth)
{
    IUnknown *ip = NULL;
    GUID id;
    UINT n = 0, i;
    if (!e || depth > 16 || FAILED(e->lpVtbl->QueryInterface(e, &IID_GfxEffectD2D1Interop_, (void **)&ip)) || !ip) {
        return;
    }
    if (SUCCEEDED(gfx_GetSourceCount(ip, &n))) {
        for (i = 0; i < n && i < 16; i++) {
            IUnknown *src = NULL;
            if (SUCCEEDED(gfx_GetSource(ip, i, &src)) && src) {
                eff_walk(src, acc, found, depth + 1);
                src->lpVtbl->Release(src);
            }
        }
    }
    if (SUCCEEDED(gfx_GetEffectId(ip, &id)) && IsEqualGUID(&id, &CLSID_D2D1Flood_)) {
        IUnknown *pv = NULL;
        UINT32 len = 0;
        float *v = NULL;
        /* property 0 = D2D1_FLOOD_PROP_COLOR, a Vector4 (r, g, b, a) handed out as IPropertyValue::GetSingleArray
           (slot 33) */
        if (SUCCEEDED(gfx_GetProperty(ip, 0, &pv)) && pv) {
            if (SUCCEEDED(pv_GetSingleArray(pv, &len, &v)) && v && len >= 4) {
                float a = v[3] < 0 ? 0 : v[3] > 1 ? 1 : v[3];
                int k;
                /* source-over, straight alpha */
                for (k = 0; k < 3; k++) {
                    acc[k] = v[k] * a + acc[k] * (1 - a);
                }
                acc[3] = a + acc[3] * (1 - a);
                (*found)++;
                comp_log("effect graph: colour layer %.3f %.3f %.3f a %.3f\n", v[0], v[1], v[2], v[3]);
            }
            if (v) {
                CoTaskMemFree(v);
            }
            pv->lpVtbl->Release(pv);
        }
    }
    ip->lpVtbl->Release(ip);
}

static const GUID CLSID_D2D1Composite_ = {0x48FC9F51, 0xF6AC, 0x48F1, {0x8B, 0x58, 0x3B, 0x28, 0xAC, 0x46, 0xF7, 0x6D}};
/* ICompositionEffectSourceParameter */
static const GUID IID_EffSrcParam_ = {0x858AB13A, 0x3292, 0x4E4E, {0xB3, 0xBB, 0x2B, 0x6C, 0x65, 0x44, 0xA6, 0xEE}};
/* root = Composite effect whose inputs are all source parameters: record mode + names. 1 = recognised */
static int eff_composite(IUnknown *e, EffFact *f)
{
    IUnknown *ip = NULL;
    GUID id;
    UINT n = 0, i;
    int ok = 0;
    if (!e || FAILED(e->lpVtbl->QueryInterface(e, &IID_GfxEffectD2D1Interop_, (void **)&ip)) || !ip) {
        return 0;
    }
    if (SUCCEEDED(gfx_GetEffectId(ip, &id)) && IsEqualGUID(&id, &CLSID_D2D1Composite_) &&
        SUCCEEDED(gfx_GetSourceCount(ip, &n)) && n >= 1 && n <= EFF_MAXSRC) {
        IUnknown *pv = NULL;
        /* D2D1_COMPOSITE_PROP_MODE: IPropertyValue get_Type 6, GetInt32 11, GetUInt32 12 */
        f->mode = 0;
        if (SUCCEEDED(gfx_GetProperty(ip, 0, &pv)) && pv) {
            int ty = 0;
            pv_get_Type(pv, &ty);
            if (ty == 4) {
                INT32 v = 0;
                if (SUCCEEDED(pv_GetInt32(pv, &v))) {
                    f->mode = (UINT32)v;
                }
            } else {
                UINT32 v = 0;
                if (SUCCEEDED(pv_GetUInt32(pv, &v))) {
                    f->mode = v;
                }
            }
            pv->lpVtbl->Release(pv);
        }
        ok = 1;
        for (i = 0; i < n; i++) {
            IUnknown *src = NULL, *sp = NULL;
            HSTRING nm = NULL;
            if (SUCCEEDED(gfx_GetSource(ip, i, &src)) && src &&
                SUCCEEDED(src->lpVtbl->QueryInterface(src, &IID_EffSrcParam_, (void **)&sp)) && sp &&
                SUCCEEDED(effect_param_get_Name(sp, &nm))) {
                UINT32 l = 0;
                const WCHAR *s = WindowsGetStringRawBuffer(nm, &l);
                lstrcpynW(f->names[i], s ? s : L"", 40);
                WindowsDeleteString(nm);
            } else {
                ok = 0;
            }
            if (sp) {
                sp->lpVtbl->Release(sp);
            }
            if (src) {
                src->lpVtbl->Release(src);
            }
        }
        if (ok) {
            f->nsrc = (int)n;
        }
    }
    ip->lpVtbl->Release(ip);
    return ok;
}
static const GUID CLSID_D2D1Opacity_ = {0x811D79A4, 0xDE28, 0x4454, {0x80, 0x94, 0xC6, 0x46, 0x85, 0xF8, 0xBD, 0x4C}};
static const GUID CLSID_D2D1CrossFade_ = {0x12F575E8, 0x4DB1, 0x485F, {0x9A, 0x84, 0x03, 0xA0, 0x7D, 0xD3, 0x82, 0x9F}};
/* IGraphicsEffect: 6 get_Name */
static const GUID IID_GraphicsEffect_ = {0xCB51C0CE, 0x8FE6, 0x4636, {0xB2, 0x02, 0x86, 0x1F, 0xAA, 0x07, 0xD8, 0xF3}};
/* collects the source parameters of a graph in drawing order with their opacity; logs the graph (first few
   factories) */
static void eff_layers(IUnknown *e, EffFact *f, float op, const WCHAR *opname, int depth, int log)
{
    IUnknown *ip = NULL, *sp = NULL, *ge = NULL;
    GUID id;
    UINT n = 0, i;
    WCHAR name[40] = L"", mine[40];
    HSTRING hn = NULL;
    float w = 1.0f;
    int isop = 0, iscf = 0;
    if (!e || depth > 16) {
        return;
    }
    if (SUCCEEDED(e->lpVtbl->QueryInterface(e, &IID_EffSrcParam_, (void **)&sp)) && sp) {
        if (SUCCEEDED(effect_param_get_Name(sp, &hn))) {
            const WCHAR *s = WindowsGetStringRawBuffer(hn, NULL);
            lstrcpynW(name, s ? s : L"", 40);
            WindowsDeleteString(hn);
        }
        if (log) {
            comp_log("effect graph: %*ssource parameter '%ls' (opacity %.2f, animated by '%ls*')\n", depth * 2, "",
                     name, op, opname);
        }
        if (f->nsrc < EFF_MAXSRC) {
            int k = f->nsrc++;
            lstrcpynW(f->names[k], name, 40);
            f->lop[k] = op;
            lstrcpynW(f->lopname[k], opname, 40);
        }
        sp->lpVtbl->Release(sp);
        return;
    }
    if (FAILED(e->lpVtbl->QueryInterface(e, &IID_GfxEffectD2D1Interop_, (void **)&ip)) || !ip) {
        return;
    }
    memset(&id, 0, sizeof id);
    gfx_GetEffectId(ip, &id);
    if (SUCCEEDED(e->lpVtbl->QueryInterface(e, &IID_GraphicsEffect_, (void **)&ge)) && ge) {
        if (SUCCEEDED(gfx_effect_get_Name(ge, &hn)) && hn) {
            const WCHAR *s = WindowsGetStringRawBuffer(hn, NULL);
            lstrcpynW(name, s ? s : L"", 38);
            WindowsDeleteString(hn);
        }
        ge->lpVtbl->Release(ge);
    }
    isop = IsEqualGUID(&id, &CLSID_D2D1Opacity_);
    iscf = IsEqualGUID(&id, &CLSID_D2D1CrossFade_);
    /* property 0: the opacity / the weight of source 0 (IPropertyValue::GetSingle, slot 15) */
    if (isop || iscf) {
        IUnknown *pv = NULL;
        if (SUCCEEDED(gfx_GetProperty(ip, 0, &pv)) && pv) {
            pv_GetSingle(pv, &w);
            pv->lpVtbl->Release(pv);
        }
    }
    gfx_GetSourceCount(ip, &n);
    if (log) {
        comp_log("effect graph: %*seffect {%08lX-%04X-...} '%ls', %u source(s)%s\n", depth * 2, "",
                 (unsigned long)id.Data1, id.Data2, name, n,
                 isop   ? " = Opacity"
                 : iscf ? " = CrossFade"
                        : "");
    }
    lstrcpynW(mine, name, 38);
    lstrcatW(mine, L".");
    for (i = 0; i < n && i < 16; i++) {
        IUnknown *src = NULL;
        if (SUCCEEDED(gfx_GetSource(ip, i, &src)) && src) {
            if (isop) {
                eff_layers(src, f, op * w, name[0] ? mine : opname, depth + 1, log);
            } else if (iscf) {
                eff_layers(src, f, op * (i == 0 ? w : 1.0f - w), i == 0 && name[0] ? mine : opname, depth + 1, log);
            } else {
                eff_layers(src, f, op, opname, depth + 1, log);
            }
            src->lpVtbl->Release(src);
        }
    }
    ip->lpVtbl->Release(ip);
}
/* The graph as D2D effects (IGraphicsEffectD2D1Interop hands out D2D CLSIDs, property indices and values already in
   D2D's units), for dcomp_render.c. Returns the node index, -(k+1) for source parameter k, or EFFG_FAIL. */
#define EFFG_FAIL (-1000)
static int eff_param(EffFact *f, const WCHAR *name)
{
    int i;
    for (i = 0; i < f->nsrc; i++) {
        if (!_wcsicmp(f->names[i], name)) {
            return i;
        }
    }
    if (f->nsrc >= EFF_MAXSRC) {
        return -1;
    }
    lstrcpynW(f->names[f->nsrc], name, 40);
    f->lop[f->nsrc] = 1.0f;
    f->lopname[f->nsrc][0] = 0;
    return f->nsrc++;
}
static int eff_prop(IUnknown *pv, EffProp *o)
{
    int ty = 0;
    HRESULT hr = E_FAIL;
    if (FAILED(pv_get_Type(pv, &ty))) {
        return 0;
    }
    switch (ty) {
    case 4:
        hr = pv_GetInt32(pv, (INT32 *)o->data);
        /* Int32 */
        o->size = 4;
        break;
    case 5:
        hr = pv_GetUInt32(pv, (UINT32 *)o->data);
        /* UInt32 */
        o->size = 4;
        break;
    case 8:
        hr = pv_GetSingle(pv, (float *)o->data);
        /* Single */
        o->size = 4;
        break;
    case 9: {
        double d = 0;
        hr = pv_GetDouble(pv, &d);
        *(float *)o->data = (float)d;
        o->size = 4;
        break;
    }
    /* Boolean */
    case 11: {
        BYTE b = 0;
        hr = pv_GetBoolean(pv, &b);
        *(BOOL *)o->data = b != 0;
        o->size = 4;
        break;
    }
    /* SingleArray */
    case 1032: {
        UINT32 n = 0;
        float *v = NULL;
        hr = pv_GetSingleArray(pv, &n, &v);
        if (SUCCEEDED(hr) && v && n && n * 4 <= sizeof o->data) {
            memcpy(o->data, v, n * 4);
            o->size = n * 4;
        } else {
            hr = E_FAIL;
        }
        if (v) {
            CoTaskMemFree(v);
        }
        break;
    }
    }
    return SUCCEEDED(hr);
}
static int eff_graph(IUnknown *e, EffFact *f, EffGraph *g, int depth)
{
    IUnknown *ip = NULL, *sp = NULL;
    HSTRING hn = NULL;
    UINT n = 0, np = 0, i;
    int k, r = EFFG_FAIL;
    EffNode *nd;
    if (!e || depth > 16) {
        return EFFG_FAIL;
    }
    if (SUCCEEDED(e->lpVtbl->QueryInterface(e, &IID_EffSrcParam_, (void **)&sp)) && sp) {
        WCHAR name[40] = L"";
        if (SUCCEEDED(effect_param_get_Name(sp, &hn))) {
            const WCHAR *s = WindowsGetStringRawBuffer(hn, NULL);
            lstrcpynW(name, s ? s : L"", 40);
            WindowsDeleteString(hn);
        }
        sp->lpVtbl->Release(sp);
        k = eff_param(f, name);
        if (k < 0) {
            comp_log("effect graph: source parameter '%ls' not kept\n", name);
        }
        return k < 0 ? EFFG_FAIL : -(k + 1);
    }
    if (g->n >= EFFG_MAXNODE || FAILED(e->lpVtbl->QueryInterface(e, &IID_GfxEffectD2D1Interop_, (void **)&ip)) || !ip) {
        comp_log("effect graph: node at depth %d refused (%s)\n", depth,
                 g->n >= EFFG_MAXNODE ? "too many nodes" : "no D2D interop");
        return EFFG_FAIL;
    }
    k = g->n++;
    nd = &g->node[k];
    memset(nd, 0, sizeof *nd);
    if (FAILED(gfx_GetEffectId(ip, &nd->clsid))) {
        goto out;
    }
    if (IsEqualGUID(&nd->clsid, &CLSID_D2D1Flood_)) {
        IUnknown *ge = NULL;
        if (SUCCEEDED(e->lpVtbl->QueryInterface(e, &IID_GraphicsEffect_, (void **)&ge)) && ge) {
            if (SUCCEEDED(gfx_effect_get_Name(ge, &hn)) && hn) {
                const WCHAR *s = WindowsGetStringRawBuffer(hn, NULL);
                if (s && s[0] && lstrlenW(s) < 33) {
                    lstrcpyW(nd->colorname, s);
                    lstrcatW(nd->colorname, L".Color");
                }
                WindowsDeleteString(hn);
                hn = NULL;
            }
            ge->lpVtbl->Release(ge);
        }
    }
    gfx_GetSourceCount(ip, &n);
    if (n > 8) {
        goto out;
    }
    for (i = 0; i < n; i++) {
        IUnknown *src = NULL;
        int s = EFFG_FAIL;
        if (SUCCEEDED(gfx_GetSource(ip, i, &src)) && src) {
            s = eff_graph(src, f, g, depth + 1);
            src->lpVtbl->Release(src);
        }
        if (s == EFFG_FAIL) {
            goto out;
        }
        nd->in[i] = s;
    }
    nd->nin = (int)n;
    gfx_GetPropertyCount(ip, &np);
    for (i = 0; i < np && nd->nprop < EFFG_MAXPROP; i++) {
        IUnknown *pv = NULL;
        if (SUCCEEDED(gfx_GetProperty(ip, i, &pv)) && pv) {
            EffProp *o = &nd->prop[nd->nprop];
            o->idx = i;
            if (eff_prop(pv, o)) {
                nd->nprop++;
            }
            pv->lpVtbl->Release(pv);
        }
    }
    /* Windows.UI.Composition draws BlendEffectMode Color as D2D Luminosity and Luminosity as Color, and WinUI's Mica
       and Acrylic graphs rely on that: do the same, or Mica loses the wallpaper's hue */
    {
        static const GUID blend = {0x81C5B77B, 0x13F8, 0x4CDD, {0xAD, 0x20, 0xC8, 0x90, 0x54, 0x7A, 0xC6, 0x5D}};
        if (IsEqualGUID(&nd->clsid, &blend)) {
            for (i = 0; i < (UINT)nd->nprop; i++) {
                if (nd->prop[i].idx == 0 && nd->prop[i].size == 4) {
                    UINT32 m;
                    memcpy(&m, nd->prop[i].data, 4);
                    if (m == 22 || m == 23) {
                        m = 45 - m;
                        memcpy(nd->prop[i].data, &m, 4);
                    }
                }
            }
        }
    }
    r = k;
out:
    if (r == EFFG_FAIL) {
        comp_log("effect graph: {%08lX-%04X} at depth %d not translated (%u source(s))\n",
                 (unsigned long)nd->clsid.Data1, nd->clsid.Data2, depth, n);
    }
    ip->lpVtbl->Release(ip);
    return r;
}
static void eff_graph_log(const EffGraph *g, int k, int depth, const EffFact *f)
{
    const EffNode *nd;
    int i;
    if (k < 0) {
        comp_log("effect graph: %*ssource parameter '%ls'\n", depth * 2, "", f->names[-k - 1]);
        return;
    }
    nd = &g->node[k];
    comp_log("effect graph: %*s{%08lX-%04X} %d input(s), %d propert%s\n", depth * 2, "", (unsigned long)nd->clsid.Data1,
             nd->clsid.Data2, nd->nin, nd->nprop, nd->nprop == 1 ? "y" : "ies");
    for (i = 0; i < nd->nin; i++) {
        eff_graph_log(g, nd->in[i], depth + 1, f);
    }
}
/* after the mode is chosen: every parameter it did not record yet is added (a solid-colour graph records none), so
   SetSourceParameter keeps them */
static void eff_build_graph(EffFact *f, IUnknown *graph)
{
    EffGraph *g = (EffGraph *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(EffGraph));
    int saved = f->nsrc, root;
    static LONG nl;
    if (!g) {
        return;
    }
    root = eff_graph(graph, f, g, 0);
    /* not translatable (or a bare parameter): the modes above stay */
    if (root < 0) {
        f->nsrc = saved;
        HeapFree(GetProcessHeap(), 0, g);
        return;
    }
    g->root = root;
    f->graph = g;
    {
        static LONG nb;
        int i, bd = 0;
        for (i = 0; i < f->nsrc; i++) {
            bd |= wcsstr(f->names[i], L"Backdrop") != NULL;
        }
        /* graphs over a backdrop are few, and worth seeing whenever one is made */
        if (bd && InterlockedIncrement(&nb) <= 30) {
            nl = 0;
        }
    }
    if (InterlockedIncrement(&nl) <= 6) {
        comp_log(
                "effect factory: graph of %d D2D effect(s) kept (drawn with real effects over the blurred wallpaper)\n",
                g->n);
        eff_graph_log(g, root, 1, f);
    }
}
/* Reveal (XAML's RevealBrush) lights a flat grey surface with a SceneLightingEffect and turns the result into alpha;
   its colour layers are the lighting's inputs. Lights are not rendered here, so such a graph draws nothing - what
   Reveal shows on Windows while no light falls on the element. */
static const GUID IID_SceneLighting_ = {0x91BB5E52, 0x95D1, 0x4F8B, {0x9A, 0x5A, 0x64, 0x08, 0xB2, 0x4B, 0x8C, 0x6A}};
static int eff_lit(IUnknown *e, int depth)
{
    IUnknown *ip = NULL;
    UINT n = 0, i;
    int lit = 0;
    if (!e || depth > 16) {
        return 0;
    }
    if (SUCCEEDED(e->lpVtbl->QueryInterface(e, &IID_SceneLighting_, (void **)&ip)) && ip) {
        ip->lpVtbl->Release(ip);
        return 1;
    }
    if (FAILED(e->lpVtbl->QueryInterface(e, &IID_GfxEffectD2D1Interop_, (void **)&ip)) || !ip) {
        return 0;
    }
    if (SUCCEEDED(gfx_GetSourceCount(ip, &n))) {
        for (i = 0; i < n && i < 16 && !lit; i++) {
            IUnknown *src = NULL;
            if (SUCCEEDED(gfx_GetSource(ip, i, &src)) && src) {
                lit = eff_lit(src, depth + 1);
                src->lpVtbl->Release(src);
            }
        }
    }
    ip->lpVtbl->Release(ip);
    return lit;
}
static HRESULT make_factory(W(ICompositor) * This, void *graph, W(ICompositionEffectFactory) * *result)
{
    CObj *c = OBJ_OF(This), *o;
    EffFact *f;
    HRESULT hr;
    float acc[4] = {0, 0, 0, 0};
    int found = 0;
    if (!result) {
        return E_POINTER;
    }
    *result = NULL;
    o = comp_new(CLS_CompositionEffectFactory, c->cls == CLS_Compositor ? c : c->comp);
    if (!o) {
        return E_OUTOFMEMORY;
    }
    f = (EffFact *)o;
    if (eff_composite((IUnknown *)graph, f)) {
        static LONG n;
        f->composite = 1;
        if (InterlockedIncrement(&n) <= 5) {
            comp_log("effect factory: Composite mode %u over %d source parameter(s) ('%ls', '%ls') -> drawn with D2D "
                     "Composite\n",
                     f->mode, f->nsrc, f->names[0], f->nsrc > 1 ? f->names[1] : L"");
        }
        eff_build_graph(f, (IUnknown *)graph);
        hr = comp_return_default(o, (void **)result);
        comp_release(o);
        return hr;
    }
    if (eff_lit((IUnknown *)graph, 0)) {
        static LONG n;
        if (InterlockedIncrement(&n) <= 3) {
            comp_log("effect factory: lit by a SceneLightingEffect (Reveal) -> draws nothing (no lights rendered)\n");
        }
        hr = comp_return_default(o, (void **)result);
        comp_release(o);
        return hr;
    }
    eff_walk((IUnknown *)graph, acc, &found, 0);
    if (found && acc[3] > 0) { /* un-premultiply against the accumulated coverage, then opaque */
        f->color.R = (BYTE)(acc[0] * 255.0f + 0.5f);
        f->color.G = (BYTE)(acc[1] * 255.0f + 0.5f);
        f->color.B = (BYTE)(acc[2] * 255.0f + 0.5f);
        f->color.A = 255;
        f->has = 1;
        comp_log("effect factory: %d colour layer(s) -> solid #%02X%02X%02X (effects drawn as their colour, no blur)\n",
                 found, f->color.R, f->color.G, f->color.B);
    } else {
        static LONG nl;
        int log = InterlockedIncrement(&nl) <= 6;
        f->nsrc = 0;
        eff_layers((IUnknown *)graph, f, 1.0f, L"", 0, log);
        if (f->nsrc > 0) {
            f->layered = 1;
            if (log) {
                comp_log("effect factory: %d source parameter(s), no colour layer -> drawn as layers (opacity only)\n",
                         f->nsrc);
            }
        } else if (log) {
            comp_log(
                    "effect factory: no colour layer and no source parameter in the graph; its brushes draw nothing\n");
        }
    }
    eff_build_graph(f, (IUnknown *)graph);
    hr = comp_return_default(o, (void **)result);
    comp_release(o);
    return hr;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositor, CreateEffectFactory)(W(ICompositor) * This,
                                                                Windows_Graphics_Effects_IGraphicsEffect *g,
                                                                W(ICompositionEffectFactory) * *r)
{
    return make_factory(This, g, r);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositor,
                              CreateEffectFactory_2)(W(ICompositor) * This, Windows_Graphics_Effects_IGraphicsEffect *g,
                                                     Windows_Foundation_Collections_IIterable_1__HSTRING *anim,
                                                     W(ICompositionEffectFactory) * *r)
{
    (void)anim;
    return make_factory(This, g, r);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionEffectFactory, CreateBrush)(W(ICompositionEffectFactory) * This,
                                                                      W(ICompositionEffectBrush) * *result)
{
    EffFact *f = (EffFact *)OBJ_OF(This);
    CObj *o;
    HRESULT hr;
    if (!result) {
        return E_POINTER;
    }
    *result = NULL;
    o = comp_new(CLS_CompositionEffectBrush, f->o.comp);
    if (!o) {
        return E_OUTOFMEMORY;
    }
    ((EffBrush *)o)->fact = &f->o;
    comp_addref(&f->o);
    {
        EffBrush *b = (EffBrush *)o;
        b->color = f->color;
        b->has = f->has;
        b->composite = f->composite;
        b->layered = f->layered;
        b->mode = f->mode;
        b->nsrc = f->nsrc;
        memcpy(b->names, f->names, sizeof b->names);
        memcpy(b->lop, f->lop, sizeof b->lop);
        memcpy(b->lopname, f->lopname, sizeof b->lopname);
    }
    hr = comp_return_default(o, (void **)result);
    comp_release(o);
    return hr;
}
static int eb_index(EffBrush *b, HSTRING name)
{
    const WCHAR *s = name ? WindowsGetStringRawBuffer(name, NULL) : L"";
    int i;
    for (i = 0; i < b->nsrc; i++) {
        if (!_wcsicmp(b->names[i], s)) {
            return i;
        }
    }
    return -1;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionEffectBrush, GetSourceParameter)(W(ICompositionEffectBrush) * This,
                                                                           HSTRING name, W(ICompositionBrush) * *result)
{
    EffBrush *b = (EffBrush *)OBJ_OF(This);
    int i = eb_index(b, name);
    if (!result) {
        return E_POINTER;
    }
    *result = NULL;
    return i < 0 ? E_INVALIDARG
                 : comp_return(b->srcs[i], &IID_Windows_UI_Composition_ICompositionBrush, (void **)result);
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionEffectBrush, SetSourceParameter)(W(ICompositionEffectBrush) * This,
                                                                           HSTRING name, W(ICompositionBrush) * source)
{
    EffBrush *b = (EffBrush *)OBJ_OF(This);
    int i = eb_index(b, name);
    if (i < 0) {
        static LONG n;
        if (InterlockedIncrement(&n) <= 5) {
            comp_log("EffectBrush.SetSourceParameter('%ls'): not a parameter of a drawn graph (ignored)\n",
                     name ? WindowsGetStringRawBuffer(name, NULL) : L"");
        }
        return S_OK;
    }
    comp_assign(&b->srcs[i], source ? comp_obj_of_any(source, "EffectBrush.SetSourceParameter") : NULL);
    {
        static LONG nl;
        CObj *s = b->srcs[i];
        if (InterlockedIncrement(&nl) <= 40) {
            char d[160] = "";
            if (s && s->cls == CLS_CompositionColorBrush) {
                Col c = ((ColorBrush *)s)->color;
                _snprintf(d, sizeof d - 1, " #%02X%02X%02X%02X", c.A, c.R, c.G, c.B);
            } else if (s && s->cls == CLS_CompositionEffectBrush && ((EffBrush *)s)->fact) {
                EffFact *sf = (EffFact *)((EffBrush *)s)->fact;
                _snprintf(d, sizeof d - 1, " (factory %p: graph %p, %d source(s), first '%ls')", (void *)sf,
                          (void *)sf->graph, sf->nsrc, sf->nsrc ? sf->names[0] : L"");
            }
            comp_log("EffectBrush %p.SetSourceParameter('%ls') = %p %s%s\n", (void *)b,
                     WindowsGetStringRawBuffer(name, NULL), (void *)s, s ? g_cd[s->cls].sname : "null", d);
        }
    }
    INVALIDATE(OBJ_OF(This));
    return S_OK;
}
static void eb_destroy(CObj *o)
{
    EffBrush *b = (EffBrush *)o;
    int i;
    for (i = 0; i < EFF_MAXSRC; i++) {
        if (b->srcs[i]) {
            comp_release(b->srcs[i]);
        }
    }
    if (b->fact) {
        comp_release(b->fact);
    }
    if (b->own) {
        HeapFree(GetProcessHeap(), 0, b->own);
    }
}
static void ef_destroy(CObj *o)
{
    EffFact *f = (EffFact *)o;
    if (f->graph) {
        HeapFree(GetProcessHeap(), 0, f->graph);
    }
}
/* A factory is made once and shared (WinUI's AcrylicBrush keeps one per compositor), so its graph holds the colours of
   whoever came first. Each brush then writes its own into Properties ("TintColor.Color", "LuminosityColor.Color") and
   again on a theme change: without them a Light app kept Dark acrylic under its black text. */
static const EffGraph *eff_brush_graph(EffBrush *b, const EffGraph *g)
{
    int k, j;
    if (!b->o.props) {
        return g;
    }
    for (k = 0; k < g->n; k++) {
        const PEntry *p = g->node[k].colorname[0] ? comp_pset_find(b->o.props, g->node[k].colorname) : NULL;
        float rgba[4];
        if (!p || p->kind != 6 /* Color: a, r, g, b in 0-255 */) {
            continue;
        }
        if (!b->own) {
            if (!(b->own = (EffGraph *)HeapAlloc(GetProcessHeap(), 0, sizeof *g))) {
                return g;
            }
            memcpy(b->own, g, sizeof *g);
        }
        for (j = 0; j < 3; j++) {
            rgba[j] = p->v[j + 1] / 255.0f;
        }
        rgba[3] = p->v[0] / 255.0f;
        for (j = 0; j < b->own->node[k].nprop; j++) {
            EffProp *fp = &b->own->node[k].prop[j];
            if (fp->idx == 0 /* D2D1_FLOOD_PROP_COLOR */ && fp->size == sizeof rgba) {
                memcpy(fp->data, rgba, sizeof rgba);
            }
        }
    }
    return b->own ? b->own : g;
}
const EffGraph *comp_effect_graph(CObj *o, CObj **srcs, int max, int *nsrc)
{
    EffBrush *b = (EffBrush *)o;
    EffFact *f;
    int i;
    if (!o || o->cls != CLS_CompositionEffectBrush || !b->fact || !(f = (EffFact *)b->fact)->graph) {
        return NULL;
    }
    for (i = 0; i < b->nsrc && i < max; i++) {
        srcs[i] = b->srcs[i];
    }
    *nsrc = i;
    return eff_brush_graph(b, f->graph);
}
int comp_effect_composite(CObj *o, UINT32 *mode, CObj **srcs, int max)
{
    EffBrush *b = (EffBrush *)o;
    int i;
    if (!o || o->cls != CLS_CompositionEffectBrush || !b->composite) {
        return 0;
    }
    *mode = b->mode;
    for (i = 0; i < b->nsrc && i < max; i++) {
        srcs[i] = b->srcs[i];
    }
    return i;
}
HRESULT STDMETHODCALLTYPE CI_(ICompositionEffectFactory,
                              get_LoadStatus)(W(ICompositionEffectFactory) * This,
                                              Windows_UI_Composition_CompositionEffectFactoryLoadStatus *r)
{
    (void)This;
    if (!r) {
        return E_POINTER;
    }
    *r = Windows_UI_Composition_CompositionEffectFactoryLoadStatus_Success;
    return S_OK;
}

/* layered brush: its sources bottom to top with their opacities; 0 = not such a brush */
int comp_effect_layers(CObj *o, CObj **srcs, float *op, int max)
{
    EffBrush *b = (EffBrush *)o;
    int i;
    if (!o || o->cls != CLS_CompositionEffectBrush || !b->layered) {
        return 0;
    }
    for (i = 0; i < b->nsrc && i < max; i++) {
        srcs[i] = b->srcs[i];
        op[i] = b->lop[i];
    }
    return i;
}
/* "<effect name>.<property>" of a layered brush ('OpacityEffect.Opacity'): the opacity of the layers under that
   effect */
int comp_effect_prop(CObj *o, const WCHAR *path, int set, float *v)
{
    EffBrush *b = (EffBrush *)o;
    int i, hit = 0;
    if (!o || o->cls != CLS_CompositionEffectBrush || !b->layered) {
        return 0;
    }
    for (i = 0; i < b->nsrc; i++) {
        int l = lstrlenW(b->lopname[i]);
        if (l && !_wcsnicmp(path, b->lopname[i], l)) {
            if (set) {
                b->lop[i] = v[0] < 0 ? 0 : v[0] > 1 ? 1 : v[0];
            } else if (!hit) {
                v[0] = b->lop[i];
            }
            hit = 1;
        }
    }
    if (hit && set) {
        INVALIDATE(o);
    }
    return hit;
}
/* the solid colour an effect brush draws with; 0 when it has none */
int comp_effect_brush_color(CObj *b, Col *out)
{
    EffBrush *e = (EffBrush *)b;
    if (!b || b->cls != CLS_CompositionEffectBrush || !e->has) {
        return 0;
    }
    *out = e->color;
    return 1;
}

static void vsurf_destroy(CObj *o)
{
    VisSurf *v = (VisSurf *)o;
    if (v->src) {
        comp_release(v->src);
    }
}
/* Windows.UI.Composition.Internal.ICompositionVisualSurfacePartner {F26DA89E-...}: XAML 19041's connected animations
   ask every visual surface for it, and E_NOINTERFACE failed the whole frame. Seen calls: slot 7 (Vector2 by value:
   snapshot size) and slot 9 (1: freeze). Names are guesses; the surface stays live, the other slots are inert. */
static HRESULT STDMETHODCALLTYPE vsp_inert(void *This)
{
    static LONG n;
    (void)This;
    if (InterlockedIncrement(&n) <= 5) {
        comp_log("VisualSurfacePartner: an unknown slot was called (inert, S_OK)\n");
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE vsp_size(void *This, V2 v)
{
    VisSurf *s = (VisSurf *)OBJ_OF(This);
    s->realization = v;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE vsp_freeze(void *This, int on)
{
    VisSurf *s = (VisSurf *)OBJ_OF(This);
    s->frozen = on;
    return S_OK;
}
static const void *const VT_VSPartner[] = {(void *)cv_QI,
                                           (void *)cv_AddRef,
                                           (void *)cv_Release,
                                           (void *)cv_GetIids,
                                           (void *)cv_GetRuntimeClassName,
                                           (void *)cv_GetTrustLevel,
                                           (void *)vsp_inert,
                                           (void *)vsp_size,
                                           (void *)vsp_inert,
                                           (void *)vsp_freeze,
                                           (void *)vsp_inert,
                                           (void *)vsp_inert,
                                           (void *)vsp_inert,
                                           (void *)vsp_inert,
                                           (void *)vsp_inert,
                                           (void *)vsp_inert};
static HRESULT vsurf_qi_extra(CObj *o, REFIID r, void **p)
{
    static const GUID IID_VSPartner = {0xF26DA89E, 0x683D, 0x4C67, {0xAE, 0xA7, 0xBA, 0x29, 0xB2, 0x21, 0x7A, 0x70}};
    VisSurf *v = (VisSurf *)o;
    if (IsEqualGUID(r, &IID_VSPartner)) {
        v->partner.vt = VT_VSPartner;
        v->partner.obj = o;
        comp_addref(o);
        *p = &v->partner;
        return S_OK;
    }
    return E_NOINTERFACE;
}
void comp_register_impls_effect(void)
{
    g_impl[CLS_CompositionEffectFactory].size = sizeof(EffFact);
    g_impl[CLS_CompositionEffectFactory].destroy = ef_destroy;
    g_impl[CLS_CompositionEffectBrush].size = sizeof(EffBrush);
    g_impl[CLS_CompositionEffectBrush].destroy = eb_destroy;
    g_impl[CLS_CompositionVisualSurface].size = sizeof(VisSurf);
    g_impl[CLS_CompositionVisualSurface].destroy = vsurf_destroy;
    g_impl[CLS_CompositionVisualSurface].qi_extra = vsurf_qi_extra;
}
