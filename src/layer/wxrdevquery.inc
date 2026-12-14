/* wxrdevquery.inc - devquery (api-ms-win-devices-query, Win8+), the backend of Windows.Devices.Enumeration. Win7 has
   no devquery, but the data lives in its PnP store. Device interfaces (object types 1 and 8: FindAllAsync,
   CreateWatcher, CreateFromIdAsync) are answered through SetupAPI: the interfaces of the class the filter names (or
   all), filtered by the devquery expression, with the requested properties. The object id is the interface path
   (Windows.Devices.Custom opens it with CreateFileW). Other object types complete with no objects; FromId queries
   for them fail with ERROR_NOT_FOUND. Watchers report the enumeration and then stay quiet. Results are delivered
   asynchronously, as Windows does. */
typedef struct {
    GUID fmtid;
    ULONG pid;
} DqKey;
/* DEVPROPCOMPKEY, 32 bytes */
typedef struct {
    DqKey key;
    int store;
    const WCHAR *locale;
} DqCompKey;
/* DEVPROPERTY, 48 bytes */
typedef struct {
    DqCompKey ck;
    ULONG type;
    ULONG size;
    void *buf;
} DqProp;
/* DEV_OBJECT, 32 bytes */
typedef struct {
    int type;
    const WCHAR *id;
    ULONG nprop;
    const DqProp *props;
} DqObj;
/* DEVPROP_FILTER_EXPRESSION, 56 bytes */
typedef struct {
    int op;
    DqProp prop;
} DqFilter;
/* DEV_QUERY_RESULT_ACTION_DATA */
typedef struct {
    int action;
    union {
        int state;
        DqObj obj;
    } u;
} DqAction;
typedef void(WINAPI *DevQCb)(void *hq, void *ctx, const DqAction *action);
/* DEVPKEY_DeviceInterface_* */
static const GUID dq_fmt_ifc = {0x026E516E, 0xB814, 0x414B, {0x83, 0xCD, 0x85, 0x6D, 0x6F, 0xEF, 0x48, 0x22}};
/* DEVPKEY_NAME (10) */
static const GUID dq_fmt_name = {0xB725F130, 0x47EF, 0x101A, {0xA5, 0xF1, 0x02, 0x60, 0x8C, 0x9E, 0xEB, 0xAC}};
/* DEVPKEY_Device_* (2 DeviceDesc, 14 FriendlyName) */
static const GUID dq_fmt_dev = {0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}};
/* DEVPKEY_Device_InstanceId (256) */
static const GUID dq_fmt_inst = {0x78C34FC8, 0x104A, 0x4ACA, {0x9E, 0xA4, 0x52, 0x4D, 0x52, 0x99, 0x6E, 0x57}};
#define DQ_TYPE_EMPTY   0
#define DQ_TYPE_STRING  0x12
#define DQ_TYPE_BOOLEAN 0x11
#define DQ_TYPE_GUID    0x0D
/* SP_DEVICE_INTERFACE_DETAIL_DATA_W: the path at offset 4, cbSize 8 on x64 */
typedef struct {
    DWORD cb;
    WCHAR path[1];
} DqDetail;
/* SP_DEVICE_INTERFACE_DATA */
typedef struct {
    DWORD cb;
    GUID cls;
    DWORD flags;
    ULONG_PTR res;
} DqIfData;
/* SP_DEVINFO_DATA */
typedef struct {
    DWORD cb;
    GUID cls;
    DWORD inst;
    ULONG_PTR res;
} DqDevData;
static struct {
    HANDLE(WINAPI *classdevs)(const GUID *, const WCHAR *, HWND, DWORD);
    BOOL(WINAPI *enumifc)(HANDLE, void *, const GUID *, DWORD, DqIfData *);
    BOOL(WINAPI *detail)(HANDLE, DqIfData *, void *, DWORD, DWORD *, DqDevData *);
    BOOL(WINAPI *ifprop)(HANDLE, DqIfData *, const DqKey *, ULONG *, BYTE *, DWORD, DWORD *, DWORD);
    BOOL(WINAPI *devprop)(HANDLE, DqDevData *, const DqKey *, ULONG *, BYTE *, DWORD, DWORD *, DWORD);
    BOOL(WINAPI *openifc)(HANDLE, const WCHAR *, DWORD, DqIfData *);
    BOOL(WINAPI *destroy)(HANDLE);
    HANDLE(WINAPI *createlist)(const GUID *, HWND);
    int ok;
} g_dq;
static int dq_init(void)
{
    static LONG once;
    HMODULE m;
    if (!InterlockedExchange(&once, 1) && (m = LoadLibraryA("setupapi.dll")) != NULL) {
        *(FARPROC *)&g_dq.classdevs = GetProcAddress(m, "SetupDiGetClassDevsW");
        *(FARPROC *)&g_dq.enumifc = GetProcAddress(m, "SetupDiEnumDeviceInterfaces");
        *(FARPROC *)&g_dq.detail = GetProcAddress(m, "SetupDiGetDeviceInterfaceDetailW");
        *(FARPROC *)&g_dq.ifprop = GetProcAddress(m, "SetupDiGetDeviceInterfacePropertyW");
        *(FARPROC *)&g_dq.devprop = GetProcAddress(m, "SetupDiGetDevicePropertyW");
        *(FARPROC *)&g_dq.openifc = GetProcAddress(m, "SetupDiOpenDeviceInterfaceW");
        *(FARPROC *)&g_dq.destroy = GetProcAddress(m, "SetupDiDestroyDeviceInfoList");
        *(FARPROC *)&g_dq.createlist = GetProcAddress(m, "SetupDiCreateDeviceInfoList");
        g_dq.ok = g_dq.classdevs && g_dq.enumifc && g_dq.detail && g_dq.ifprop && g_dq.devprop && g_dq.openifc &&
                  g_dq.destroy && g_dq.createlist;
    }
    return g_dq.ok;
}
static int dq_is_ifc(int type)
{
    return type == 1 || type == 8;
}

/* one property of an interface: interface store, then its device's store; the class GUID, enabled state and display
   name are made from the enumeration when the store has none. Returns the type (DQ_TYPE_EMPTY = none); *len = bytes
   (written up to cap) */
typedef struct {
    HANDLE set;
    DqIfData ifd;
    DqDevData dev;
    const WCHAR *path;
    /* an audio endpoint (dq_enum_mm): its IPropertyStore, interface class and MMDevice id; set is unused */
    void *ps;
    const GUID *mmcls;
    const WCHAR *mmid;
} DqIfc;
static ULONG dq_get_mm(DqIfc *x, const DqKey *k, BYTE *buf, DWORD cap, DWORD *len);
static ULONG dq_get(DqIfc *x, const DqKey *k, BYTE *buf, DWORD cap, DWORD *len)
{
    ULONG t = 0;
    DWORD need = 0;
    *len = 0;
    if (x->ps) {
        return dq_get_mm(x, k, buf, cap, len);
    }
    if (g_dq.ifprop(x->set, &x->ifd, k, &t, buf, cap, &need, 0) || GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
        *len = need;
        return t;
    }
    if (g_dq.devprop(x->set, &x->dev, k, &t, buf, cap, &need, 0) || GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
        *len = need;
        return t;
    }
    /* ClassGuid */
    if (IsEqualGUID(&k->fmtid, &dq_fmt_ifc) && k->pid == 4) {
        *len = sizeof(GUID);
        if (cap >= sizeof(GUID)) {
            memcpy(buf, &x->ifd.cls, sizeof(GUID));
        }
        return DQ_TYPE_GUID;
    }
    /* Enabled: SPINT_ACTIVE */
    if (IsEqualGUID(&k->fmtid, &dq_fmt_ifc) && k->pid == 3) {
        *len = 1;
        if (cap >= 1) {
            buf[0] = (x->ifd.flags & 1) ? 0xFF : 0;
        }
        return DQ_TYPE_BOOLEAN;
    }
    /* System.ItemNameDisplay: the interface's friendly name, else the device's */
    if (IsEqualGUID(&k->fmtid, &dq_fmt_name) && k->pid == 10) {
        static const DqKey alt[3] = {
                {{0x026E516E, 0xB814, 0x414B, {0x83, 0xCD, 0x85, 0x6D, 0x6F, 0xEF, 0x48, 0x22}}, 2},
                {{0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 14},
                {{0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 2}};
        int i;
        for (i = 0; i < 3; i++) {
            t = dq_get(x, &alt[i], buf, cap, len);
            if (t == DQ_TYPE_STRING) {
                return t;
            }
        }
        *len = 0;
    }
    return DQ_TYPE_EMPTY;
}
static BYTE *dq_get_alloc(DqIfc *x, const DqKey *k, ULONG *type, DWORD *len)
{
    BYTE stackbuf[512], *b;
    ULONG t = dq_get(x, k, stackbuf, sizeof stackbuf, len);
    *type = t;
    if (t == DQ_TYPE_EMPTY || !*len) {
        return NULL;
    }
    if (!(b = (BYTE *)HeapAlloc(GetProcessHeap(), 0, *len))) {
        *type = DQ_TYPE_EMPTY;
        return NULL;
    }
    if (*len <= sizeof stackbuf) {
        memcpy(b, stackbuf, *len);
    } else {
        DWORD l2;
        *type = dq_get(x, k, b, *len, &l2);
    }
    return b;
}

/* the filter expression (Windows' operator encoding): logical groups 0x100000 AND/0x300000 OR/0x500000 NOT
   (+0x100000 = close), comparisons in the low 12 bits (1 exists, 2 equals, 9 begins-with, 10 ends-with, 11
   contains), modifier 0x10000 NOT, 0x20000 ignore case */
static int dq_cmp(DqIfc *x, const DqFilter *f)
{
    int op = f->op & 0xFFF, neg = (f->op & 0x10000) != 0, icase = (f->op & 0x20000) != 0, r = 0;
    ULONG t;
    DWORD len;
    BYTE *v = dq_get_alloc(x, &f->prop.ck.key, &t, &len);
    if (op == 1) {
        r = t != DQ_TYPE_EMPTY;
    } else if (t == DQ_TYPE_EMPTY) {
        r = f->prop.type == DQ_TYPE_EMPTY && op == 2;
    } else if (t == DQ_TYPE_BOOLEAN && f->prop.type == DQ_TYPE_BOOLEAN && op == 2) {
        r = (v && v[0] ? 1 : 0) == (f->prop.buf && *(BYTE *)f->prop.buf ? 1 : 0);
    } else if (t == DQ_TYPE_STRING && f->prop.type == DQ_TYPE_STRING && v && f->prop.buf) {
        const WCHAR *a = (const WCHAR *)v, *b = (const WCHAR *)f->prop.buf;
        int la = lstrlenW(a), lb = lstrlenW(b);
        int(WINAPI * cmp)(LCID, DWORD, const WCHAR *, int, const WCHAR *, int) = CompareStringW;
        DWORD fl = icase ? NORM_IGNORECASE : 0;
        if (op == 2) {
            r = cmp(LOCALE_INVARIANT, fl, a, la, b, lb) == CSTR_EQUAL;
        } else if (op == 9) {
            r = la >= lb && cmp(LOCALE_INVARIANT, fl, a, lb, b, lb) == CSTR_EQUAL;
        } else if (op == 10) {
            r = la >= lb && cmp(LOCALE_INVARIANT, fl, a + la - lb, lb, b, lb) == CSTR_EQUAL;
        } else if (op == 11) {
            int i;
            for (i = 0; i + lb <= la && !r; i++) {
                r = cmp(LOCALE_INVARIANT, fl, a + i, lb, b, lb) == CSTR_EQUAL;
            }
        }
    } else if (op == 2) {
        r = t == f->prop.type && len == f->prop.size && v && f->prop.buf && !memcmp(v, f->prop.buf, len);
    } else {
        static LONG nl;
        if (InterlockedIncrement(&nl) <= 8) {
            slog("[devq] filter operator 0x%X on type 0x%lX not handled: no match", (unsigned)f->op, t);
        }
    }
    if (v) {
        HeapFree(GetProcessHeap(), 0, v);
    }
    return neg ? !r : r;
}
/* evaluates f[*i ..] up to the close of the group it is in; kind 0x100000 AND, 0x300000 OR, 0x500000 NOT (an AND
   that is negated) */
static int dq_group(DqIfc *x, const DqFilter *f, ULONG n, ULONG *i, int kind)
{
    int r = kind == 0x300000 ? 0 : 1;
    while (*i < n) {
        const DqFilter *e = &f[(*i)++];
        int lg = e->op & 0x0FF00000, v;
        if (lg == 0x200000 || lg == 0x400000 || lg == 0x600000) {
            break; /* close */
        }
        if (lg == 0x100000 || lg == 0x300000 || lg == 0x500000) {
            v = dq_group(x, f, n, i, lg);
        } else {
            v = dq_cmp(x, e);
        }
        if (kind == 0x300000) {
            r = r || v;
        } else {
            r = r && v;
        }
    }
    return kind == 0x500000 ? !r : r;
}
static int dq_match(DqIfc *x, const DqFilter *f, ULONG n)
{
    ULONG i = 0;
    return !n || !f || dq_group(x, f, n, &i, 0x100000);
}
/* the interface class a top-level "ClassGuid equals" names: enumerate only that class */
static int dq_filter_class(const DqFilter *f, ULONG n, GUID *out)
{
    ULONG i;
    int depth = 0;
    for (i = 0; f && i < n; i++) {
        int lg = f[i].op & 0x0FF00000;
        if (lg == 0x100000 || lg == 0x300000 || lg == 0x500000) {
            depth++;
            continue;
        }
        if (lg) {
            depth--;
            continue;
        }
        if ((depth == 0 || (depth == 1 && i && (f[0].op & 0x0FF00000) == 0x100000)) && (f[i].op & 0x1FFFF) == 2 &&
            IsEqualGUID(&f[i].prop.ck.key.fmtid, &dq_fmt_ifc) && f[i].prop.ck.key.pid == 4 &&
            f[i].prop.type == DQ_TYPE_GUID && f[i].prop.buf) {
            *out = *(GUID *)f[i].prop.buf;
            return 1;
        }
    }
    return 0;
}

/* one result object (DEV_OBJECT + its properties) in a single heap block: the id, the DEVPROPERTY array, the values */
static DqObj *dq_make_obj(DqIfc *x, int type, ULONG np, const DqCompKey *keys)
{
    SIZE_T idb = (lstrlenW(x->path) + 1) * sizeof(WCHAR), total = sizeof(DqObj) + np * sizeof(DqProp) + idb;
    ULONG i;
    BYTE **vals;
    ULONG *types;
    DWORD *lens;
    DqObj *o;
    BYTE *p;
    if (!(vals = (BYTE **)calloc(np + 1, sizeof *vals)) || !(types = (ULONG *)calloc(np + 1, sizeof *types)) ||
        !(lens = (DWORD *)calloc(np + 1, sizeof *lens))) {
        return NULL;
    }
    for (i = 0; i < np; i++) {
        vals[i] = dq_get_alloc(x, &keys[i].key, &types[i], &lens[i]);
        total += (lens[i] + 7) & ~7u;
    }
    o = (DqObj *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total);
    if (o) {
        DqProp *pr = (DqProp *)(o + 1);
        p = (BYTE *)(pr + np);
        o->type = type;
        o->nprop = np;
        o->props = np ? pr : NULL;
        memcpy(p, x->path, idb);
        o->id = (const WCHAR *)p;
        p += (idb + 7) & ~(SIZE_T)7;
        for (i = 0; i < np; i++) {
            pr[i].ck = keys[i];
            pr[i].ck.locale = NULL;
            pr[i].type = types[i];
            pr[i].size = types[i] ? lens[i] : 0;
            if (vals[i] && lens[i]) {
                memcpy(p, vals[i], lens[i]);
                pr[i].buf = p;
                p += (lens[i] + 7) & ~7u;
            }
        }
    }
    for (i = 0; i < np; i++) {
        if (vals[i]) {
            HeapFree(GetProcessHeap(), 0, vals[i]);
        }
    }
    free(vals);
    free(types);
    free(lens);
    return o;
}

/* enumerates the matching interfaces; each one goes to emit(ctx, obj) (which takes ownership of obj). id != NULL:
   that interface only */
typedef void (*DqEmit)(void *ctx, DqObj *o);
static void devq_free_obj_cb(void *ctx, DqObj *o);

/* ---- audio endpoints ---- Win10 publishes each MMDevice endpoint as a software device interface
   (\\?\SWD#MMDEVAPI#{endpoint id}#{class}, class DEVINTERFACE_AUDIO_RENDER / _CAPTURE), which is how UWP code
   (MediaDevice.GetAudioRenderSelector + DeviceInformation.FindAllAsync, FMOD's device count) finds them. Win7's
   endpoints exist only inside MMDevAPI: listed from there. Their property stores use the same keys (PROPERTYKEY =
   DEVPROPKEY), so other properties are read from the endpoint's own store. */
static const GUID dq_cls_render = {0xE6327CAD, 0xDCEC, 0x4949, {0xAE, 0x8A, 0x99, 0x1E, 0x97, 0x6A, 0x79, 0xD2}};
static const GUID dq_cls_capture = {0x2EEF81BE, 0x33FA, 0x4800, {0x96, 0x70, 0x1C, 0xD4, 0x74, 0x97, 0x2C, 0x3F}};
static void *mm_enum(void); /* wxraudio.inc */
static ULONG dq_put(BYTE *buf, DWORD cap, DWORD *len, const void *v, DWORD n, ULONG type)
{
    *len = n;
    if (cap >= n) {
        memcpy(buf, v, n);
    }
    return type;
}
static ULONG dq_get_mm(DqIfc *x, const DqKey *k, BYTE *buf, DWORD cap, DWORD *len)
{
    PROPVARIANT pv;
    ULONG t = DQ_TYPE_EMPTY;
    *len = 0;
    if (IsEqualGUID(&k->fmtid, &dq_fmt_ifc) && k->pid == 4) {
        return dq_put(buf, cap, len, x->mmcls, sizeof(GUID), DQ_TYPE_GUID);
    }
    if (IsEqualGUID(&k->fmtid, &dq_fmt_ifc) && k->pid == 3) {
        BYTE on = 0xFF; /* only active endpoints are listed */
        return dq_put(buf, cap, len, &on, 1, DQ_TYPE_BOOLEAN);
    }
    if (IsEqualGUID(&k->fmtid, &dq_fmt_inst) && k->pid == 256) {
        WCHAR inst[300];
        _snwprintf(inst, 300, L"SWD\\MMDEVAPI\\%ls", x->mmid);
        inst[299] = 0;
        return dq_put(buf, cap, len, inst, (DWORD)(wcslen(inst) + 1) * 2, DQ_TYPE_STRING);
    }
    /* System.ItemNameDisplay and the interface's FriendlyName: the endpoint's FriendlyName */
    if ((IsEqualGUID(&k->fmtid, &dq_fmt_name) && k->pid == 10) || (IsEqualGUID(&k->fmtid, &dq_fmt_ifc) && k->pid == 2)) {
        static const DqKey fn = {{0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 14};
        return dq_get_mm(x, &fn, buf, cap, len);
    }
    PropVariantInit(&pv);
    /* IPropertyStore::GetValue (slot 5) */
    if (FAILED(WXR_SLOT(x->ps, 5, HRESULT(STDMETHODCALLTYPE *)(void *, const DqKey *, PROPVARIANT *))(x->ps, k, &pv))) {
        return DQ_TYPE_EMPTY;
    }
    switch (pv.vt) {
    case VT_LPWSTR:
        if (pv.pwszVal) {
            t = dq_put(buf, cap, len, pv.pwszVal, (DWORD)(wcslen(pv.pwszVal) + 1) * 2, DQ_TYPE_STRING);
        }
        break;
    case VT_BOOL: {
        BYTE b = pv.boolVal ? 0xFF : 0;
        t = dq_put(buf, cap, len, &b, 1, DQ_TYPE_BOOLEAN);
        break;
    }
    case VT_UI4:
        t = dq_put(buf, cap, len, &pv.ulVal, 4, 0x07 /* DEVPROP_TYPE_UINT32 */);
        break;
    case VT_CLSID:
        if (pv.puuid) {
            t = dq_put(buf, cap, len, pv.puuid, sizeof(GUID), DQ_TYPE_GUID);
        }
        break;
    case VT_BLOB:
        t = dq_put(buf, cap, len, pv.blob.pBlobData, pv.blob.cbSize, 0x1003 /* DEVPROP_TYPE_BINARY */);
        break;
    default:
        break;
    }
    PropVariantClear(&pv);
    return t;
}
/* the active endpoints of the class the filter names (render, capture, or both when it names none), or the one id */
static int dq_enum_mm(int type, const WCHAR *id, ULONG np, const DqCompKey *keys, ULONG nf, const DqFilter *f,
                      DqEmit emit, void *ctx)
{
    GUID cls;
    int one, flow, count = 0;
    HRESULT ci;
    void *e;
    if (!dq_is_ifc(type)) {
        return 0;
    }
    if (id && !wcsstr(id, L"MMDEVAPI#") && !wcsstr(id, L"mmdevapi#")) {
        return 0;
    }
    one = !id && dq_filter_class(f, nf, &cls);
    if (one && !IsEqualGUID(&cls, &dq_cls_render) && !IsEqualGUID(&cls, &dq_cls_capture)) {
        return 0;
    }
    /* the device queries' worker threads have no COM; an STA caller keeps its apartment (RPC_E_CHANGED_MODE) */
    ci = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if ((e = mm_enum()) != NULL) {
        for (flow = 0; flow < 2; flow++) {
            const GUID *fc = flow ? &dq_cls_capture : &dq_cls_render;
            void *col = NULL;
            UINT n = 0, i;
            if (one && !IsEqualGUID(&cls, fc)) {
                continue;
            }
            /* IMMDeviceEnumerator::EnumAudioEndpoints (3), DEVICE_STATE_ACTIVE; IMMDeviceCollection 3 GetCount, 4 Item */
            if (FAILED(WXR_SLOT(e, 3, HRESULT(STDMETHODCALLTYPE *)(void *, int, DWORD, void **))(e, flow, 1, &col)) ||
                !col) {
                continue;
            }
            WXR_SLOT(col, 3, HRESULT(STDMETHODCALLTYPE *)(void *, UINT *))(col, &n);
            for (i = 0; i < n; i++) {
                void *dev = NULL, *ps = NULL;
                LPWSTR mid = NULL;
                WCHAR path[400];
                if (FAILED(WXR_SLOT(col, 4, HRESULT(STDMETHODCALLTYPE *)(void *, UINT, void **))(col, i, &dev)) ||
                    !dev) {
                    continue;
                }
                /* IMMDevice 4 OpenPropertyStore(STGM_READ), 5 GetId */
                if (SUCCEEDED(WXR_SLOT(dev, 5, HRESULT(STDMETHODCALLTYPE *)(void *, LPWSTR *))(dev, &mid)) && mid &&
                    SUCCEEDED(WXR_SLOT(dev, 4, HRESULT(STDMETHODCALLTYPE *)(void *, DWORD, void **))(dev, 0, &ps)) &&
                    ps) {
                    DqIfc x;
                    WCHAR cs[40];
                    StringFromGUID2(fc, cs, 40);
                    CharLowerW(cs);
                    _snwprintf(path, 400, L"\\\\?\\SWD#MMDEVAPI#%ls#%ls", mid, cs);
                    path[399] = 0;
                    memset(&x, 0, sizeof x);
                    x.path = path;
                    x.ps = ps;
                    x.mmcls = fc;
                    x.mmid = mid;
                    if ((!id || !_wcsicmp(id, path)) && dq_match(&x, f, nf)) {
                        DqObj *o = dq_make_obj(&x, type, np, keys);
                        if (o) {
                            emit(ctx, o);
                            count++;
                        }
                    }
                }
                if (ps) {
                    wxr_Release(ps);
                }
                if (mid) {
                    CoTaskMemFree(mid);
                }
                wxr_Release(dev);
            }
            wxr_Release(col);
        }
        wxr_Release(e);
    }
    if (SUCCEEDED(ci)) {
        CoUninitialize();
    }
    return count;
}
static int dq_enum_setupapi(int type, const WCHAR *id, ULONG np, const DqCompKey *keys, ULONG nf, const DqFilter *f,
                            DqEmit emit, void *ctx);
static int dq_enum(int type, const WCHAR *id, ULONG np, const DqCompKey *keys, ULONG nf, const DqFilter *f, DqEmit emit,
                   void *ctx)
{
    int n = dq_enum_setupapi(type, id, np, keys, nf, f, emit, ctx);
    return n + dq_enum_mm(type, id, np, keys, nf, f, emit, ctx);
}
static int dq_enum_setupapi(int type, const WCHAR *id, ULONG np, const DqCompKey *keys, ULONG nf, const DqFilter *f,
                            DqEmit emit, void *ctx)
{
    GUID cls;
    int one = 0, count = 0;
    HANDLE set;
    DWORD k;
    if (!dq_is_ifc(type) || !dq_init()) {
        return 0;
    }
    if (id) {
        set = g_dq.createlist(NULL, NULL);
        if (set == INVALID_HANDLE_VALUE) {
            return 0;
        }
    }
    /* PRESENT|DEVICEINTERFACE (|ALLCLASSES) */
    else {
        one = dq_filter_class(f, nf, &cls);
        set = g_dq.classdevs(one ? &cls : NULL, NULL, NULL, 0x12 | (one ? 0 : 0x4));
        if (set == INVALID_HANDLE_VALUE) {
            return 0;
        }
    }
    if (id) {
        DqIfc x;
        memset(&x, 0, sizeof x);
        x.set = set;
        x.ifd.cb = sizeof x.ifd;
        x.dev.cb = sizeof x.dev;
        DWORD need = 0;
        DqDetail *d = NULL;
        if (g_dq.openifc(set, id, 0, &x.ifd)) {
            g_dq.detail(set, &x.ifd, NULL, 0, &need, NULL);
            if (need && (d = (DqDetail *)calloc(1, need + 8)) != NULL) {
                d->cb = 8;
                if (g_dq.detail(set, &x.ifd, d, need, NULL, &x.dev)) {
                    x.path = id;
                    if (dq_match(&x, f, nf)) {
                        DqObj *o = dq_make_obj(&x, type, np, keys);
                        if (o) {
                            emit(ctx, o);
                            count++;
                        }
                    }
                }
                free(d);
            }
        }
    } else {
        /* ALLCLASSES: SetupDiEnumDeviceInterfaces needs a class, so walk the classes registered under DeviceClasses */
        HKEY dc = NULL;
        WCHAR cn[64];
        DWORD ci = 0, cnl;
        if (!one && RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceClasses", 0, KEY_READ,
                                  &dc) != ERROR_SUCCESS) {
            dc = NULL;
        }
        for (;;) {
            GUID c;
            if (one) {
                if (ci++) {
                    break;
                }
                c = cls;
            } else {
                typedef HRESULT(WINAPI * PCLS)(const WCHAR *, GUID *);
                static PCLS clsid;
                if (!clsid) {
                    clsid = (PCLS)GetProcAddress(GetModuleHandleA("ole32.dll"), "CLSIDFromString");
                }
                cnl = 64;
                if (!dc || RegEnumKeyExW(dc, ci++, cn, &cnl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
                    break;
                }
                if (!clsid || FAILED(clsid(cn, &c))) {
                    continue;
                }
            }
            for (k = 0;; k++) {
                DqIfc x;
                DWORD need = 0;
                DqDetail *d;
                memset(&x, 0, sizeof x);
                x.set = set;
                x.ifd.cb = sizeof x.ifd;
                x.dev.cb = sizeof x.dev;
                if (!g_dq.enumifc(set, NULL, &c, k, &x.ifd)) {
                    break;
                }
                g_dq.detail(set, &x.ifd, NULL, 0, &need, NULL);
                if (!need || !(d = (DqDetail *)calloc(1, need + 8))) {
                    continue;
                }
                d->cb = 8;
                if (g_dq.detail(set, &x.ifd, d, need, NULL, &x.dev)) {
                    x.path = d->path;
                    if (dq_match(&x, f, nf)) {
                        DqObj *o = dq_make_obj(&x, type, np, keys);
                        if (o) {
                            emit(ctx, o);
                            count++;
                        }
                    }
                }
                free(d);
            }
        }
        if (dc) {
            RegCloseKey(dc);
        }
    }
    g_dq.destroy(set);
    return count;
}

/* ---- asynchronous queries ---- */
typedef struct DevQ {
    LONG ref;
    volatile LONG closed;
    DevQCb cb;
    void *ctx;
    int type;
    WCHAR *id;
    ULONG np, nf;
    DqCompKey *keys;
    DqFilter *filt;
    BYTE *fbuf;
} DevQ;
static void devq_rel(DevQ *q)
{
    if (InterlockedDecrement(&q->ref) == 0) {
        free(q->id);
        free(q->keys);
        free(q->filt);
        free(q->fbuf);
        free(q);
    }
}
static void devq_emit(void *ctx, DqObj *o)
{
    DevQ *q = (DevQ *)ctx;
    DqAction ad;
    /* DevQueryResultAdd */
    if (!q->closed && q->cb) {
        memset(&ad, 0, sizeof ad);
        ad.action = 1;
        ad.u.obj = *o;
        q->cb(q, q->ctx, &ad);
    }
    HeapFree(GetProcessHeap(), 0, o);
}
static DWORD WINAPI devq_run(void *p)
{
    DevQ *q = (DevQ *)p;
    DqAction ad;
    int n;
    n = dq_enum(q->type, q->id, q->np, q->keys, q->nf, q->filt, devq_emit, q);
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 12) {
            slog("[devq] query type %d%s%ls: %d object(s)", q->type, q->id ? ", id " : "", q->id ? q->id : L"", n);
        }
    }
    memset(&ad, 0, sizeof ad);
    ad.action = 0;
    /* DevQueryResultStateChange, DevQueryStateEnumCompleted */
    ad.u.state = 1;
    if (!q->closed && q->cb) {
        q->cb(q, q->ctx, &ad);
    }
    devq_rel(q);
    return 0;
}
static HRESULT devq_new(const char *what, int type, const WCHAR *id, ULONG np, const DqCompKey *props, ULONG nf,
                        const DqFilter *filt, void *cb, void *ctx, void **out)
{
    DevQ *q;
    ULONG i;
    SIZE_T fb = 0;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!cb) {
        return E_INVALIDARG;
    }
    /* a FromId query for an object that is not there: not found (a query completing without the object becomes a
       DeviceInformation with no data, which Windows.Devices.Enumeration dereferences) */
    if (id && (!dq_is_ifc(type) || !dq_enum(type, id, 0, NULL, 0, NULL, devq_free_obj_cb, NULL))) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 8) {
            slog("[devq] %s(type %d, id %ls) -> not found", what, type, id);
        }
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    if (!(q = (DevQ *)calloc(1, sizeof *q))) {
        return E_OUTOFMEMORY;
    }
    q->ref = 2;
    q->cb = (DevQCb)cb;
    q->ctx = ctx;
    q->type = type;
    if (id && (q->id = (WCHAR *)malloc((lstrlenW(id) + 1) * sizeof(WCHAR))) != NULL) {
        lstrcpyW(q->id, id);
    }
    if (np && props && (q->keys = (DqCompKey *)malloc(np * sizeof *props)) != NULL) {
        memcpy(q->keys, props, np * sizeof *props);
        q->np = np;
    }
    if (nf && filt) { /* the filter values belong to the caller: copied */
        for (i = 0; i < nf; i++) {
            fb += (filt[i].prop.size + 7) & ~7u;
        }
        if ((q->filt = (DqFilter *)malloc(nf * sizeof *filt)) != NULL &&
            (!fb || (q->fbuf = (BYTE *)malloc(fb)) != NULL)) {
            BYTE *p = q->fbuf;
            memcpy(q->filt, filt, nf * sizeof *filt);
            q->nf = nf;
            for (i = 0; i < nf; i++) {
                if (filt[i].prop.size && filt[i].prop.buf) {
                    memcpy(p, filt[i].prop.buf, filt[i].prop.size);
                    q->filt[i].prop.buf = p;
                    p += (filt[i].prop.size + 7) & ~7u;
                } else {
                    q->filt[i].prop.buf = NULL;
                }
            }
        }
    }
    *out = q;
    if (!QueueUserWorkItem(devq_run, q, WT_EXECUTELONGFUNCTION)) {
        q->ref = 1;
        devq_run(q);
    }
    (void)what;
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI DevCreateObjectQuery(int type, ULONG fl, ULONG np, const void *props, ULONG nf,
                                                          const void *filt, void *cb, void *ctx, void **hq)
{
    (void)fl;
    return devq_new("DevCreateObjectQuery", type, NULL, np, (const DqCompKey *)props, nf, (const DqFilter *)filt, cb,
                    ctx, hq);
}
__declspec(dllexport) HRESULT WINAPI DevCreateObjectQueryEx(int type, ULONG fl, ULONG np, const void *props, ULONG nf,
                                                            const void *filt, ULONG ne, const void *ext, void *cb,
                                                            void *ctx, void **hq)
{
    (void)fl;
    (void)ne;
    (void)ext;
    return devq_new("DevCreateObjectQueryEx", type, NULL, np, (const DqCompKey *)props, nf, (const DqFilter *)filt, cb,
                    ctx, hq);
}
__declspec(dllexport) HRESULT WINAPI DevCreateObjectQueryFromId(int type, const WCHAR *id, ULONG fl, ULONG np,
                                                                const void *props, ULONG nf, const void *filt, void *cb,
                                                                void *ctx, void **hq)
{
    (void)fl;
    return devq_new("DevCreateObjectQueryFromId", type, id, np, (const DqCompKey *)props, nf, (const DqFilter *)filt,
                    cb, ctx, hq);
}
__declspec(dllexport) HRESULT WINAPI DevCreateObjectQueryFromIdEx(int type, const WCHAR *id, ULONG fl, ULONG np,
                                                                  const void *props, ULONG nf, const void *filt,
                                                                  ULONG ne, const void *ext, void *cb, void *ctx,
                                                                  void **hq)
{
    (void)fl;
    (void)ne;
    (void)ext;
    return devq_new("DevCreateObjectQueryFromIdEx", type, id, np, (const DqCompKey *)props, nf, (const DqFilter *)filt,
                    cb, ctx, hq);
}
__declspec(dllexport) HRESULT WINAPI DevCreateObjectQueryFromIds(int type, const WCHAR *ids, ULONG fl, ULONG np,
                                                                 const void *props, ULONG nf, const void *filt,
                                                                 void *cb, void *ctx, void **hq)
{
    (void)fl;
    (void)ids;
    /* multi-id queries: answered as an unfiltered-by-id query */
    return devq_new("DevCreateObjectQueryFromIds", type, NULL, np, (const DqCompKey *)props, nf, (const DqFilter *)filt,
                    cb, ctx, hq);
}
__declspec(dllexport) void WINAPI DevCloseObjectQuery(void *hq)
{
    if (hq) {
        ((DevQ *)hq)->closed = 1;
        devq_rel((DevQ *)hq);
    }
}

/* ---- synchronous calls: one heap block per result, freed by DevFreeObjects / DevFreeObjectProperties ---- */
typedef struct {
    DqObj **v;
    ULONG n, cap;
} DqList;
static void dq_collect(void *ctx, DqObj *o)
{
    DqList *l = (DqList *)ctx;
    if (l->n == l->cap) {
        DqObj **nv = (DqObj **)realloc(l->v, (l->cap ? l->cap * 2 : 8) * sizeof *nv);
        if (!nv) {
            HeapFree(GetProcessHeap(), 0, o);
            return;
        }
        l->v = nv;
        l->cap = l->cap ? l->cap * 2 : 8;
    }
    l->v[l->n++] = o;
}
/* DevGetObjects' result is an array of DEV_OBJECT; each element's properties stay in that object's block, which a
   hidden pointer array right before the array remembers for DevFreeObjects */
static HRESULT dq_get_objects(int type, ULONG np, const DqCompKey *keys, ULONG nf, const DqFilter *f, ULONG *n,
                              const void **objs)
{
    DqList l = {0};
    void **blk;
    ULONG i;
    if (!n || !objs) {
        return E_POINTER;
    }
    *n = 0;
    *objs = NULL;
    dq_enum(type, NULL, np, keys, nf, f, dq_collect, &l);
    {
        static LONG k;
        if (InterlockedIncrement(&k) <= 40) {
            slog("[devq] DevGetObjects type %d (%lu filter terms): %lu object(s)", type, nf, l.n);
        }
    }
    if (!l.n) {
        free(l.v);
        return S_OK;
    }
    if (!(blk = (void **)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                   sizeof(void *) * (l.n + 1) + sizeof(DqObj) * l.n))) {
        for (i = 0; i < l.n; i++) {
            HeapFree(GetProcessHeap(), 0, l.v[i]);
        }
        free(l.v);
        return E_OUTOFMEMORY;
    }
    blk[0] = (void *)(ULONG_PTR)l.n;
    for (i = 0; i < l.n; i++) {
        blk[i + 1] = l.v[i];
        ((DqObj *)(blk + l.n + 1))[i] = *l.v[i];
    }
    free(l.v);
    *n = l.n;
    *objs = blk + l.n + 1;
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI DevGetObjects(int type, ULONG fl, ULONG np, const void *props, ULONG nf,
                                                   const void *filt, ULONG *n, const void **objs)
{
    (void)fl;
    return dq_get_objects(type, np, (const DqCompKey *)props, nf, (const DqFilter *)filt, n, objs);
}
__declspec(dllexport) HRESULT WINAPI DevGetObjectsEx(int type, ULONG fl, ULONG np, const void *props, ULONG nf,
                                                     const void *filt, ULONG ne, const void *ext, ULONG *n,
                                                     const void **objs)
{
    (void)fl;
    (void)ne;
    (void)ext;
    return dq_get_objects(type, np, (const DqCompKey *)props, nf, (const DqFilter *)filt, n, objs);
}
__declspec(dllexport) void WINAPI DevFreeObjects(ULONG n, const void *objs)
{
    void **blk;
    ULONG i, cnt;
    if (!objs || !n) {
        return;
    }
    blk = (void **)objs - (n + 1);
    cnt = (ULONG)(ULONG_PTR)blk[0];
    if (cnt != n) {
        return;
    }
    for (i = 0; i < n; i++) {
        HeapFree(GetProcessHeap(), 0, blk[i + 1]);
    }
    HeapFree(GetProcessHeap(), 0, blk);
}
/* DevGetObjectProperties: the object's block (DEV_OBJECT header first), handed out as its DEVPROPERTY array */
static void dq_take_one(void *ctx, DqObj *o)
{
    DqObj **slot = (DqObj **)ctx;
    if (*slot) {
        HeapFree(GetProcessHeap(), 0, o);
    } else {
        *slot = o;
    }
}
static void devq_free_obj_cb(void *ctx, DqObj *o)
{
    (void)ctx;
    HeapFree(GetProcessHeap(), 0, o);
}
static HRESULT dq_get_props(int type, const WCHAR *id, ULONG np, const DqCompKey *keys, ULONG *n, const void **out)
{
    DqObj *o = NULL;
    if (!n || !out) {
        return E_POINTER;
    }
    *n = 0;
    *out = NULL;
    if (!id || !dq_enum(type, id, np, keys, 0, NULL, dq_take_one, &o) || !o) {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    *n = o->nprop;
    *out = o->nprop ? (const void *)o->props : (const void *)(o + 1);
    if (!o->nprop) {
        HeapFree(GetProcessHeap(), 0, o); /* nothing asked for: nothing to free later */
    }
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI DevGetObjectProperties(int type, const WCHAR *id, ULONG fl, ULONG np,
                                                            const void *props, ULONG *n, const void **out)
{
    (void)fl;
    return dq_get_props(type, id, np, (const DqCompKey *)props, n, out);
}
__declspec(dllexport) HRESULT WINAPI DevGetObjectPropertiesEx(int type, const WCHAR *id, ULONG fl, ULONG np,
                                                              const void *props, ULONG ne, const void *ext, ULONG *n,
                                                              const void **out)
{
    (void)fl;
    (void)ne;
    (void)ext;
    return dq_get_props(type, id, np, (const DqCompKey *)props, n, out);
}
__declspec(dllexport) void WINAPI DevFreeObjectProperties(ULONG n, const void *props)
{
    if (n && props) {
        HeapFree(GetProcessHeap(), 0, (DqObj *)props - 1);
    }
}
__declspec(dllexport) const void *WINAPI DevFindProperty(const void *key, int store, const WCHAR *locale, ULONG n,
                                                         const void *props)
{
    const DqProp *p = (const DqProp *)props;
    ULONG i;
    (void)locale;
    for (i = 0; p && key && i < n; i++) {
        if (!memcmp(&p[i].ck.key, key, sizeof(DqKey)) && p[i].ck.store == store) {
            return &p[i];
        }
    }
    return NULL;
}
__declspec(dllexport) NTSTATUS NTAPI RtlConvertDeviceFamilyInfoToString(PULONG fsz, PULONG msz, PWSTR fam, PWSTR form)
{
    static const WCHAR F[] = L"Windows.Desktop", M[] = L"Unknown";
    NTSTATUS r = STATUS_SUCCESS;
    if (!fsz || !msz) {
        return STATUS_INVALID_PARAMETER;
    }
    if (!fam || *fsz < sizeof F) {
        *fsz = sizeof F;
        r = STATUS_BUFFER_TOO_SMALL;
    } else {
        memcpy(fam, F, sizeof F);
        *fsz = sizeof F;
    }
    if (!form || *msz < sizeof M) {
        *msz = sizeof M;
        r = STATUS_BUFFER_TOO_SMALL;
    } else {
        memcpy(form, M, sizeof M);
        *msz = sizeof M;
    }
    return r;
}
/* RtlQueryPackageClaims and the GetCurrentPackage... / GetPackage... family live in wxrpackage.inc */
static void log_callers(const char *tag);
/* no logging here: CoreMessaging calls this holding its own lock, and a thread leaving the process waits for that
   lock inside the loader, so anything that reaches the loader lock from here (logging does) hangs the app on close */
__declspec(dllexport) NTSTATUS NTAPI NtQueryWnfStateData(PVOID a, PVOID b, PVOID c, PVOID d, PVOID e, PVOID f)
{
    (void)a;
    (void)b;
    (void)c;
    (void)e;
    /* no publisher exists for any WNF state here: report "never published" (change stamp 0, no data) */
    if (d) {
        *(ULONG *)d = 0;
    }
    if (f) {
        *(ULONG *)f = 0;
    }
    return STATUS_SUCCESS;
}
__declspec(dllexport) NTSTATUS NTAPI ZwQueryWnfStateData(PVOID a, PVOID b, PVOID c, PVOID d, PVOID e, PVOID f)
{
    return NtQueryWnfStateData(a, b, c, d, e, f);
}
__declspec(dllexport) NTSTATUS NTAPI NtSetInformationVirtualMemory(HANDLE p, int cls, ULONG_PTR n, PVOID e, PVOID i,
                                                                   ULONG l)
{
    (void)p;
    (void)cls;
    (void)n;
    (void)e;
    (void)i;
    (void)l;
    return STATUS_SUCCESS; /* a hint API (prefetch); ignoring is correct */
}

/* ---- CM_Register_Notification / CM_Unregister_Notification (cfgmgr32, Win8+) ---- dxcore registers for adapter
   arrival and removal and gave up without them, which crashed the Windows App SDK's NPU probe in Notepad and Paint.
   Registration succeeds; nothing is ever delivered, and the handle is freed on unregistration. */
__declspec(dllexport) DWORD WINAPI CM_Register_Notification(const void *filter, void *ctx, void *cb, void **out)
{
    void *h;
    (void)filter;
    (void)ctx;
    (void)cb;
    if (!out) {
        return 0x1F; /* CR_INVALID_POINTER */
    }
    h = HeapAlloc(GetProcessHeap(), 0, 16);
    /* CR_OUT_OF_MEMORY */
    if (!h) {
        return 0x02;
    }
    *out = h;
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[cm] CM_Register_Notification -> registered (no notifications on Win7)");
        }
    }
    return 0;
} /* CR_SUCCESS */
__declspec(dllexport) DWORD WINAPI CM_Unregister_Notification(void *h)
{
    if (!h) {
        return 0x1F;
    }
    HeapFree(GetProcessHeap(), 0, h);
    return 0;
}
