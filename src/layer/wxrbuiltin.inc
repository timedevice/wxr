/* wxrbuiltin.inc - built-in WinRT classes for Win10 DLLs the image does not have (rmclient.dll, ...).
   Windows.System.MemoryManager and Windows.Foundation.Diagnostics.AsyncCausalityTracer are statics-only classes
   activated unconditionally: tiny in-process implementations (no memory limits, tracing disabled). */
typedef struct {
    const GUID *iid;
    const void *const *vt;
} BiIface;
typedef struct {
    const WCHAR *cls;
    const BiIface *ifaces;
    int n;
} BiClass;
static HRESULT WINAPI bi_noop(void)
{
    return S_OK;
}
static void log_callers(const char *tag);
static HRESULT WINAPI bi_notimpl(void)
{
    log_callers("E_NOTIMPL from a built-in WinRT class");
    return E_NOTIMPL;
}
static HRESULT WINAPI bi_ok_u64(void *t, unsigned long long *o)
{
    (void)t;
    if (o) {
        *o = 0;
    }
    return S_OK;
}
static HRESULT WINAPI bi_limit_u64(void *t, unsigned long long *o)
{
    (void)t;
    if (o) {
        *o = 0x100000000ull;
    }
    return S_OK;
}
static HRESULT WINAPI bi_ok_i32(void *t, int *o)
{
    (void)t;
    if (o) {
        *o = 0;
    }
    return S_OK;
}
static HRESULT WINAPI bi_add(void *t, void *h, unsigned long long *tok)
{
    (void)t;
    (void)h;
    if (tok) {
        *tok = 1;
    }
    return S_OK;
}
static ULONG WINAPI bi_addref(void *t)
{
    (void)t;
    return 2;
}
static ULONG WINAPI bi_release(void *t)
{
    (void)t;
    return 1;
}
static HRESULT WINAPI bi_getiids(void *t, ULONG *n, GUID **ids)
{
    (void)t;
    if (n) {
        *n = 0;
    }
    if (ids) {
        *ids = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI bi_gettrust(void *t, int *lvl)
{
    (void)t;
    if (lvl) {
        *lvl = 0;
    }
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI RoGetActivationFactory(void *hs, const GUID *iid, void **out);
/* KnownFolders.MusicLibrary/PicturesLibrary/VideosLibrary/DocumentsLibrary: Win10's library code fails on Win7. When
   Win10's getter fails, the user's plain folder (FOLDERID_Music ...) is returned as a StorageFolder, where a Win7
   library saves. IKnownFoldersStatics slots 6..9; patched once. */
static void *g_kf_orig[4], *g_kf_rem, *g_kf_sub[2];
static HRESULT kf_fallback(int k, void **out)
{
    /* FOLDERID_Music */
    static const GUID fid[4] = {{0x4BD8D571, 0x6D19, 0x48D3, {0xBE, 0x97, 0x42, 0x22, 0x20, 0x08, 0x0E, 0x43}},
                                /* Pictures */
                                {0x33E28130, 0x4E1E, 0x4676, {0x83, 0x5A, 0x98, 0x39, 0x5C, 0x3B, 0xC3, 0xBB}},
                                /* Videos */
                                {0x18989B1D, 0x99B5, 0x455B, {0x84, 0x1C, 0xAB, 0x7C, 0x74, 0xE4, 0xDD, 0xFC}},
                                /* Documents */
                                {0xFDD39AD0, 0x238F, 0x46AF, {0xAD, 0xB4, 0x6C, 0x85, 0x48, 0x03, 0x69, 0xC7}}};
    static const GUID isfs = {0x08F327FF, 0x85D5, 0x48B9, {0xAE, 0xE9, 0x28, 0x51, 0x1E, 0x33, 0x9F, 0x9F}},
                      iinfo = {0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    typedef HRESULT(WINAPI * PKFP)(REFGUID, DWORD, HANDLE, WCHAR **);
    PKFP kfp = (PKFP)GetProcAddress(LoadLibraryA("shell32.dll"), "SHGetKnownFolderPath");
    WCHAR *path = NULL;
    void *hc = NULL, *hp = NULL, *st = NULL;
    IUnknown *op = NULL, *info = NULL;
    HRESULT hr;
    int status = 0;
    DWORD t0 = GetTickCount();
    /* RemovableDevices: Win10's virtual "removable drives" folder cannot be built here; an empty folder = no devices */
    if (k == 5) {
        WCHAR lp[MAX_PATH];
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", lp, MAX_PATH);
        if (!n || n >= MAX_PATH - 40) {
            return E_FAIL;
        }
        lstrcatW(lp, L"\\wxr");
        CreateDirectoryW(lp, NULL);
        lstrcatW(lp, L"\\RemovableDevices");
        CreateDirectoryW(lp, NULL);
        path = (WCHAR *)CoTaskMemAlloc((lstrlenW(lp) + 1) * sizeof(WCHAR));
        if (!path) {
            return E_OUTOFMEMORY;
        }
        lstrcpyW(path, lp);
    } else if (k >= 6) { /* Camera Roll, Saved Pictures: subfolders of Pictures (their known folder ids are Win8+) */
        static const WCHAR *const sub[2] = {L"\\Camera Roll", L"\\Saved Pictures"};
        WCHAR *pics = NULL;
        size_t n;
        if (!kfp || FAILED(kfp(&fid[1], 0, NULL, &pics))) {
            return E_FAIL;
        }
        n = wcslen(pics) + wcslen(sub[k - 6]) + 1;
        path = (WCHAR *)CoTaskMemAlloc(n * sizeof(WCHAR));
        if (path) {
            lstrcpyW(path, pics);
            lstrcatW(path, sub[k - 6]);
            CreateDirectoryW(path, NULL);
        }
        CoTaskMemFree(pics);
        if (!path) {
            return E_OUTOFMEMORY;
        }
    } else if (!kfp || FAILED(hr = kfp(&fid[k], 0, NULL, &path))) {
        return E_FAIL;
    }
    hr = hs_init() ? p_create(L"Windows.Storage.StorageFolder", 29, &hc) : E_FAIL;
    if (SUCCEEDED(hr)) {
        hr = p_create(path, (UINT32)lstrlenW(path), &hp);
    }
    if (SUCCEEDED(hr)) {
        hr = RoGetActivationFactory(hc, &isfs, &st);
    }
    /* GetFolderFromPathAsync */
    if (SUCCEEDED(hr)) {
        hr = winrt_storagefile_GetFileFromPathAsync(st, hp, &op);
    }
    if (SUCCEEDED(hr) && op && SUCCEEDED(hr = op->lpVtbl->QueryInterface(op, &iinfo, (void **)&info))) {
        /* COM calls only, no window messages (see await_obj in rt_pickers.c) */
        HANDLE never = CreateEventW(NULL, TRUE, FALSE, NULL);
        while (SUCCEEDED(winrt_asyncinfo_get_Status(info, &status)) && status == 0 && GetTickCount() - t0 < 10000) {
            DWORD i;
            if (!never || CoWaitForMultipleHandles(0, 1, 1, &never, &i) != RPC_S_CALLPENDING) {
                Sleep(1);
            }
        }
        if (never) {
            CloseHandle(never);
        }
        hr = status == 1 ? winrt_asyncop_GetResults(op, out) : E_FAIL;
    }
    slog("[storage] KnownFolders fallback %d: %ls -> 0x%08lX (status %d)", k, path, (unsigned long)hr, status);
    if (info) {
        info->lpVtbl->Release(info);
    }
    if (op) {
        op->lpVtbl->Release(op);
    }
    if (st) {
        wxr_Release(st);
    }
    {
        typedef HRESULT(WINAPI * PDS)(void *);
        static PDS ds;
        if (!ds) {
            ds = (PDS)GetProcAddress(GetModuleHandleA("combase.dll")
                                             ? GetModuleHandleA("combase.dll")
                                             : LoadLibraryA("api-ms-win-core-winrt-string-l1-1-0.dll"),
                                     "WindowsDeleteString");
        }
        if (ds) {
            if (hc) {
                ds(hc);
            }
            if (hp) {
                ds(hp);
            }
        }
    }
    CoTaskMemFree(path);
    return hr;
}
#define KF_GET(n)                                                                           \
    static HRESULT STDMETHODCALLTYPE kf_get##n(void *t, void **out)                         \
    {                                                                                       \
        HRESULT hr = ((HRESULT(STDMETHODCALLTYPE *)(void *, void **))g_kf_orig[n])(t, out); \
        if (FAILED(hr) && out) {                                                            \
            HRESULT h2 = kf_fallback(n, out);                                               \
            if (SUCCEEDED(h2))                                                              \
                return h2;                                                                  \
        }                                                                                   \
        return hr;                                                                          \
    }
KF_GET(0)
KF_GET(1)
KF_GET(2)
KF_GET(3)
static HRESULT STDMETHODCALLTYPE kf_getrem(void *t, void **out)
{
    HRESULT hr = ((HRESULT(STDMETHODCALLTYPE *)(void *, void **))g_kf_rem)(t, out);
    slog("[storage] KnownFolders.RemovableDevices (Win10) -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr) && out) {
        HRESULT h2 = kf_fallback(5, out);
        if (SUCCEEDED(h2)) {
            return h2;
        }
    }
    return hr;
}
#define KF_SUB(n)                                                                            \
    static HRESULT STDMETHODCALLTYPE kf_sub##n(void *t, void **out)                          \
    {                                                                                        \
        HRESULT hr = ((HRESULT(STDMETHODCALLTYPE *)(void *, void **))g_kf_sub[n])(t, out);   \
        slog("[storage] KnownFolders %s (Win10) -> 0x%08lX", n ? "SavedPictures" : "CameraRoll", (unsigned long)hr); \
        if (FAILED(hr) && out) {                                                             \
            HRESULT h2 = kf_fallback(6 + n, out);                                            \
            if (SUCCEEDED(h2))                                                               \
                return h2;                                                                   \
        }                                                                                    \
        return hr;                                                                           \
    }
KF_SUB(0)
KF_SUB(1)
/* IKnownFoldersCameraRollStatics, IKnownFoldersSavedPicturesStatics: one getter each, slot 6 */
static void knownfolders_patch_sub(void *factory)
{
    static const GUID iid[2] = {{0x5D115E66, 0x27E8, 0x492F, {0xB8, 0xE5, 0x2F, 0x90, 0x89, 0x6C, 0xD4, 0xCD}},
                                {0x055C93EA, 0x253D, 0x467C, {0xB6, 0xCA, 0xA9, 0x7D, 0xA1, 0xE9, 0xA1, 0x8D}}};
    static void *const fns[2] = {(void *)kf_sub0, (void *)kf_sub1};
    int k;
    for (k = 0; k < 2; k++) {
        void *s = NULL;
        DWORD old;
        if (FAILED(wxr_QueryInterface(factory, &iid[k], &s)) || !s) {
            continue;
        }
        if (VirtualProtect(&WXR_VTBL(s)[6], sizeof(void *), PAGE_READWRITE, &old)) {
            g_kf_sub[k] = WXR_VTBL(s)[6];
            WXR_VTBL(s)[6] = fns[k];
            VirtualProtect(&WXR_VTBL(s)[6], sizeof(void *), old, &old);
        }
        wxr_Release(s);
    }
}
static void knownfolders_patch(void *factory)
{
    static const GUID ikfs = {0x5A2A7520, 0x4802, 0x452D, {0x9A, 0xD9, 0x43, 0x51, 0xAD, 0xA7, 0xEC, 0x35}};
    static LONG done;
    void *s = NULL;
    if (InterlockedExchange(&done, 1)) {
        return;
    }
    knownfolders_patch_sub(factory);
    if (SUCCEEDED(wxr_QueryInterface(factory, &ikfs, &s)) && s) {
        void **vt = WXR_VTBL(s);
        DWORD old;
        static void *const fns[4] = {(void *)kf_get0, (void *)kf_get1, (void *)kf_get2, (void *)kf_get3};
        int k;
        if (VirtualProtect(&vt[6], 4 * sizeof(void *), PAGE_READWRITE, &old)) {
            for (k = 0; k < 4; k++) {
                g_kf_orig[k] = vt[6 + k];
                vt[6 + k] = fns[k];
            }
            VirtualProtect(&vt[6], 4 * sizeof(void *), old, &old);
            if (VirtualProtect(&vt[11], sizeof(void *), PAGE_READWRITE, &old)) {
                g_kf_rem = vt[11];
                vt[11] = (void *)kf_getrem;
                VirtualProtect(&vt[11], sizeof(void *), old, &old);
            }
            slog("[storage] KnownFolders libraries: plain-folder fallback installed");
        }
        wxr_Release(s);
    }
}
static HRESULT(WINAPI *original_ui_color)(void *, int, BYTE *);
static SRWLOCK accent_patch_lock = SRWLOCK_INIT;
static HRESULT WINAPI ui_color_value(void *instance, int kind, BYTE *color)
{
    typedef HRESULT(WINAPI * ReadGlass)(DWORD *, BOOL *);
    HIGHCONTRASTW contrast = {sizeof(HIGHCONTRASTW)};
    DWORD glass;
    BOOL opaque;
    HMODULE module;
    ReadGlass read_glass;
    if (!color) {
        return E_POINTER;
    }
    if (kind >= 2 && kind <= 8 && SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) &&
        !(contrast.dwFlags & HCF_HIGHCONTRASTON) && (module = GetModuleHandleW(L"dwmapi.dll")) &&
        (read_glass = (ReadGlass)GetProcAddress(module, "DwmGetColorizationColor")) &&
        SUCCEEDED(read_glass(&glass, &opaque))) {
        int shade = kind - 5;
        color[0] = 255;
        for (int channel = 0; channel < 3; channel++) {
            int value = (glass >> (16 - channel * 8)) & 255;
            color[channel + 1] = (BYTE)(shade < 0 ? value + value * shade / 6 : value + (255 - value) * shade / 6);
        }
        return S_OK;
    }
    return original_ui_color(instance, kind, color);
}
static HRESULT WINAPI ui_animations_enabled(void *instance, BYTE *enabled)
{
    BOOL animate = FALSE;
    if (!enabled) {
        return E_POINTER;
    }
    *enabled = SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && animate;
    return S_OK;
}
/* UISettings.AdvancedEffectsEnabled (IUISettings4 slot 6): Win10 asks the shell's app theme service, which Win7
   lacks, and WinUI shows Mica only when it is TRUE. Win7's own switch: Aero composition on and "Enable transparency"
   in Window Color (DwmGetColorizationColor: not an opaque blend). */
static HRESULT WINAPI ui_effects_enabled(void *instance, BYTE *enabled)
{
    typedef HRESULT(WINAPI * PComp)(BOOL *);
    typedef HRESULT(WINAPI * PGlass)(DWORD *, BOOL *);
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    PComp comp;
    PGlass glass;
    BOOL on = FALSE, opaque = TRUE;
    DWORD c;
    (void)instance;
    if (!enabled) {
        return E_POINTER;
    }
    if (!dwm) {
        dwm = LoadLibraryW(L"dwmapi.dll");
    }
    comp = dwm ? (PComp)GetProcAddress(dwm, "DwmIsCompositionEnabled") : NULL;
    glass = dwm ? (PGlass)GetProcAddress(dwm, "DwmGetColorizationColor") : NULL;
    *enabled = comp && glass && SUCCEEDED(comp(&on)) && on && SUCCEEDED(glass(&c, &opaque)) && !opaque;
    return S_OK;
}
static void uisettings_patch(void *instance)
{
    static const GUID settings = {0x85361600, 0x1c63, 0x4627, {0xbc, 0xb1, 0x3a, 0x89, 0xe0, 0xbc, 0x9c, 0x55}};
    static const GUID settings3 = {0x03021BE4, 0x5254, 0x4781, {0x81, 0x94, 0x51, 0x68, 0xF7, 0xD0, 0x6D, 0x7B}};
    void *p = NULL;
    if (SUCCEEDED(wxr_QueryInterface(instance, &settings, &p)) && p) {
        void **table = WXR_VTBL(p);
        DWORD protection;
        AcquireSRWLockExclusive(&accent_patch_lock);
        if (table[12] != (void *)ui_animations_enabled &&
            VirtualProtect(&table[12], sizeof(void *), PAGE_READWRITE, &protection)) {
            InterlockedExchangePointer(&table[12], (void *)ui_animations_enabled);
            VirtualProtect(&table[12], sizeof(void *), protection, &protection);
        }
        ReleaseSRWLockExclusive(&accent_patch_lock);
        wxr_Release(p);
        p = NULL;
    }
    {
        static const GUID settings4 = {0x52BB3002, 0x919B, 0x4D6B, {0x9B, 0x78, 0x8D, 0xD6, 0x6F, 0xF4, 0xB9, 0x3B}};
        if (SUCCEEDED(wxr_QueryInterface(instance, &settings4, &p)) && p) {
            void **table = WXR_VTBL(p);
            DWORD protection;
            AcquireSRWLockExclusive(&accent_patch_lock);
            if (table[6] != (void *)ui_effects_enabled &&
                VirtualProtect(&table[6], sizeof(void *), PAGE_READWRITE, &protection)) {
                InterlockedExchangePointer(&table[6], (void *)ui_effects_enabled);
                VirtualProtect(&table[6], sizeof(void *), protection, &protection);
            }
            ReleaseSRWLockExclusive(&accent_patch_lock);
            wxr_Release(p);
            p = NULL;
        }
    }
    if (SUCCEEDED(wxr_QueryInterface(instance, &settings3, &p)) && p) {
        void **table = WXR_VTBL(p);
        DWORD protection;
        AcquireSRWLockExclusive(&accent_patch_lock);
        if (!original_ui_color && VirtualProtect(&table[6], sizeof(void *), PAGE_READWRITE, &protection)) {
            original_ui_color = (HRESULT(WINAPI *)(void *, int, BYTE *))table[6];
            InterlockedExchangePointer(&table[6], (void *)ui_color_value);
            VirtualProtect(&table[6], sizeof(void *), protection, &protection);
        }
        ReleaseSRWLockExclusive(&accent_patch_lock);
        wxr_Release(p);
        p = NULL;
    }
}
static HRESULT WINAPI bi_getclassname(void *t, void **hs);
static HRESULT WINAPI bi_activate(void *t, void **o)
{
    (void)t;
    if (o) {
        *o = NULL;
    }
    return E_NOTIMPL;
}
static HRESULT WINAPI bi_qi(void *t, REFIID iid, void **o);
#define BI_BASE bi_qi, bi_addref, bi_release, bi_getiids, bi_getclassname, bi_gettrust
static const void *const vt_factory[] = {BI_BASE, bi_activate};
static const void *const vt_mm1[] = {BI_BASE, bi_ok_u64, bi_limit_u64, bi_ok_i32, bi_add,
                                     bi_noop, bi_add,    bi_noop,      bi_add,    bi_noop};
/* MemoryManager.GetAppMemoryReport / GetProcessMemoryReport: .NET Native polls them and dies on E_NOTIMPL. Filled
   from the process's own counters; every property is a UInt64 getter (app: PrivateCommit, PeakPrivateCommit,
   TotalCommit, TotalCommitLimit; process: PrivateWorkingSet, TotalWorkingSet). */
typedef struct {
    const void *vt;
    unsigned long long v[4];
    LONG ref;
} MemRep;
static HRESULT WINAPI mr_qi(void *t, REFIID iid, void **o)
{
    static const BYTE com_tail[8] = {0xC0, 0, 0, 0, 0, 0, 0, 0x46};
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    /* classic COM IIDs other than IUnknown (IMarshal, INoMarshal, ...) are refused; the WinRT report interfaces
       (whose IIDs the callers own) are accepted */
    if (!memcmp(iid->Data4, com_tail, 8) && iid->Data2 == 0 && iid->Data3 == 0 && iid->Data1 != 0) {
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&((MemRep *)t)->ref);
    *o = t;
    return S_OK;
}
static ULONG WINAPI mr_ar(void *t)
{
    return InterlockedIncrement(&((MemRep *)t)->ref);
}
static ULONG WINAPI mr_rl(void *t)
{
    LONG r = InterlockedDecrement(&((MemRep *)t)->ref);
    if (!r) {
        free(t);
    }
    return r;
}
static HRESULT WINAPI mr_iids(void *t, ULONG *n, GUID **ids)
{
    (void)t;
    if (n) {
        *n = 0;
    }
    if (ids) {
        *ids = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI mr_name(void *t, void **hs)
{
    (void)t;
    if (hs) {
        *hs = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI mr_trust(void *t, int *l)
{
    (void)t;
    if (l) {
        *l = 0;
    }
    return S_OK;
}
#define MR_GET(k)                                                   \
    static HRESULT WINAPI mr_get##k(void *t, unsigned long long *o) \
    {                                                               \
        if (!o)                                                     \
            return E_POINTER;                                       \
        *o = ((MemRep *)t)->v[k];                                   \
        return S_OK;                                                \
    }
MR_GET(0)
MR_GET(1)
MR_GET(2)
MR_GET(3)
static const void *const vt_memrep[] = {mr_qi,    mr_ar,   mr_rl,   mr_iids, mr_name,
                                        mr_trust, mr_get0, mr_get1, mr_get2, mr_get3};
typedef struct {
    DWORD cb, PageFaultCount;
    SIZE_T PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage, QuotaPeakNonPagedPoolUsage,
            QuotaNonPagedPoolUsage, PagefileUsage, PeakPagefileUsage, PrivateUsage;
} MrPmc;
static HRESULT mr_make(int app, void **o)
{
    typedef BOOL(WINAPI * PGPMI)(HANDLE, MrPmc *, DWORD);
    PGPMI g = (PGPMI)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
    MrPmc c;
    MemRep *r;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    memset(&c, 0, sizeof c);
    c.cb = sizeof c;
    if (g) {
        g(GetCurrentProcess(), &c, sizeof c);
    }
    if (!(r = (MemRep *)calloc(1, sizeof *r))) {
        return E_OUTOFMEMORY;
    }
    r->vt = vt_memrep;
    r->ref = 1;
    /* limit as AppMemoryUsageLimit */
    if (app) {
        r->v[0] = c.PrivateUsage;
        r->v[1] = c.PeakPagefileUsage;
        r->v[2] = c.PagefileUsage;
        r->v[3] = 0x100000000ull;
    } else {
        r->v[0] = c.PrivateUsage < c.WorkingSetSize ? c.PrivateUsage : c.WorkingSetSize;
        r->v[1] = c.WorkingSetSize;
    }
    *o = r;
    return S_OK;
}
static HRESULT WINAPI bi_mm_appreport(void *t, void **o)
{
    (void)t;
    return mr_make(1, o);
}
static HRESULT WINAPI bi_mm_procreport(void *t, void **o)
{
    (void)t;
    return mr_make(0, o);
}
static const void *const vt_mm2[] = {BI_BASE, bi_mm_appreport, bi_mm_procreport};
static HRESULT WINAPI bi_mm_trysetlimit(void *t, unsigned long long v, unsigned char *ok)
{
    (void)t;
    (void)v;
    if (ok) {
        *ok = 0;
    }
    return S_OK;
}
static const void *const vt_mm3[] = {BI_BASE, bi_mm_trysetlimit};
static const void *const vt_mm4[] = {BI_BASE, bi_limit_u64};
static const void *const vt_act[] = {BI_BASE, bi_noop, bi_noop, bi_noop, bi_noop, bi_noop, bi_add, bi_noop};
static const GUID bi_iid_act = {0x00000035, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}},
                  bi_iid_insp = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}},
                  bi_iid_unk = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}},
                  bi_iid_agile = {0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}},
                  bi_iid_mm1 = {0x5C6C279C, 0xD7CA, 0x4779, {0x91, 0x88, 0x40, 0x57, 0x21, 0x9C, 0xE6, 0x4C}},
                  bi_iid_mm2 = {0x6EEE351F, 0x6D62, 0x423F, {0x94, 0x79, 0xB0, 0x1F, 0x9C, 0x9F, 0x76, 0x69}},
                  bi_iid_mm3 = {0x149B59CE, 0x92AD, 0x4E35, {0x89, 0xEB, 0x50, 0xDF, 0xB4, 0xC0, 0xD9, 0x1C}},
                  bi_iid_mm4 = {0xC5A94828, 0xE84E, 0x4886, {0x8A, 0x0D, 0x44, 0xB3, 0x19, 0x0E, 0x3B, 0x72}},
                  bi_iid_act1 = {0x50850B26, 0x267E, 0x451B, {0xA8, 0x90, 0xAB, 0x6A, 0x37, 0x02, 0x45, 0xEE}};
static const void *const *bi_cur_pool[8];
/* each class instance = array of vtable pointers; the pointer handed out is the address of one slot.
   Windows.Networking.Connectivity.NetworkInformation (statics only): Calculator's converters subscribe
   NetworkStatusChanged and ask GetInternetConnectionProfile. The profile comes from Windows 7's Network List Manager
   (WxrInternetProfile in wxrstub.dll, rt_network.c); NULL = no Internet: Clock hid its sign-in behind "No internet
   connection". INetworkInformationStatics {5074F851} 6-13, ...Statics2 {459CED14} 6. */
static HRESULT WINAPI bi_net_profile(void *t, void **o)
{
    typedef HRESULT(WINAPI * PPROFILE)(void **);
    static PPROFILE volatile get;
    HRESULT hr = S_OK;
    (void)t;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!get) {
        WCHAR p[MAX_PATH];
        HMODULE m;
        _snwprintf(p, MAX_PATH, L"%s\\wxrstub.dll", g_dir);
        p[MAX_PATH - 1] = 0;
        m = LoadLibraryW(p);
        get = m ? (PPROFILE)GetProcAddress(m, "WxrInternetProfile") : NULL;
    }
    if (get) {
        hr = get(o);
    }
    slog("[net] GetInternetConnectionProfile -> %s (0x%08lX)", *o ? "a profile" : "none", (unsigned long)hr);
    return hr;
}
/* GetHostNames: an empty IVectorView<HostName> (no host names known). Unity reads it for its device name and threw
   on E_NOTIMPL. One static object; QI answers only the base interfaces (callers use the returned pointer as is). */
static HRESULT WINAPI bi_ev_qi(void *t, const GUID *r, void **o);
static ULONG WINAPI bi_ev_ref(void *t)
{
    (void)t;
    return 2;
}
static HRESULT WINAPI bi_ev_iids(void *t, ULONG *n, GUID **ids)
{
    (void)t;
    if (n) {
        *n = 0;
    }
    if (ids) {
        *ids = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI bi_ev_name(void *t, void **hs)
{
    (void)t;
    if (hs) {
        *hs = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI bi_ev_trust(void *t, int *l)
{
    (void)t;
    if (l) {
        *l = 0;
    }
    return S_OK;
}
static HRESULT WINAPI bi_ev_getat(void *t, UINT32 i, void **o)
{
    (void)t;
    (void)i;
    if (o) {
        *o = NULL;
    }
    return E_BOUNDS;
}
static HRESULT WINAPI bi_ev_size(void *t, UINT32 *n)
{
    (void)t;
    if (!n) {
        return E_POINTER;
    }
    *n = 0;
    return S_OK;
}
static HRESULT WINAPI bi_ev_indexof(void *t, void *v, UINT32 *i, BYTE *found)
{
    (void)t;
    (void)v;
    if (i) {
        *i = 0;
    }
    if (found) {
        *found = 0;
    }
    return S_OK;
}
static HRESULT WINAPI bi_ev_getmany(void *t, UINT32 start, UINT32 cap, void **items, UINT32 *n)
{
    (void)t;
    (void)start;
    (void)cap;
    (void)items;
    if (n) {
        *n = 0;
    }
    return S_OK;
}
static const void *const vt_empty_view[] = {bi_ev_qi,    bi_ev_ref,   bi_ev_ref,      bi_ev_iids,    bi_ev_name,
                                            bi_ev_trust, bi_ev_getat, bi_ev_size,     bi_ev_indexof, bi_ev_getmany};
static const void *const *const g_empty_view = vt_empty_view;
static HRESULT WINAPI bi_ev_qi(void *t, const GUID *r, void **o)
{
    static const GUID unk = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}},
                      insp = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}},
                      agile = {0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}};
    if (!o) {
        return E_POINTER;
    }
    if (IsEqualGUID(r, &unk) || IsEqualGUID(r, &insp) || IsEqualGUID(r, &agile)) {
        *o = t;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI bi_net_hostnames(void *t, void **o)
{
    (void)t;
    if (!o) {
        return E_POINTER;
    }
    *o = (void *)&g_empty_view;
    return S_OK;
}
static HRESULT WINAPI bi_net_notimpl(void *t, void *a, void *b, void *c)
{
    (void)t;
    (void)a;
    (void)b;
    (void)c;
    return E_NOTIMPL;
}
static const void *const vt_net1[] = {BI_BASE,        bi_net_notimpl, bi_net_profile, bi_net_notimpl, bi_net_hostnames,
                                      bi_net_notimpl, bi_net_notimpl, bi_add,           bi_noop};
static const void *const vt_net2[] = {BI_BASE, bi_net_notimpl};
static const GUID bi_iid_net1 = {0x5074F851, 0x950D, 0x4165, {0x9C, 0x15, 0x36, 0x56, 0x19, 0x48, 0x1E, 0xEA}},
                  bi_iid_net2 = {0x459CED14, 0x2832, 0x49B6, {0xBA, 0x6E, 0xE2, 0x65, 0xF0, 0x47, 0x86, 0xA8}};
#include "wxrmodal.inc" /* Windows.Internal.Shell.ModalExperience.ModalExperienceManager */
/* Windows.Internal.StateRepository.User / .ApplicationExtension: Windows 10's StateRepository service (the package
   database) is not hosted; WXR's own package list is the one package store. TokenBroker asks it only which packages
   declare a "windows.webAccountProvider" extension (ExtensionRegistrationResolver::InitializeWamExtensions, before
   any provider list): the answer here is none, as on a Windows 10 with no account-provider plugin installed. The
   built-in providers (Microsoft account) are registered apart from this. User statics {84103CCB} slot 10 (user SID
   string -> user, used only as the argument below); ApplicationExtension statics {B94B62A2} slot 20 (user, category ->
   IVectorView<ApplicationExtension>). The other slots answer E_NOTIMPL, logged. */
static const void *const vt_sr_user_obj[] = {bi_ev_qi, bi_ev_ref, bi_ev_ref, bi_ev_iids, bi_ev_name, bi_ev_trust};
static const void *const *const g_sr_user = vt_sr_user_obj;
static HRESULT WINAPI bi_sr_user(void *t, void *sid, void **o)
{
    (void)t;
    (void)sid;
    if (!o) {
        return E_POINTER;
    }
    *o = (void *)&g_sr_user;
    return S_OK;
}
/* The StateRepository objects of the Microsoft account provider that TokenBroker asks for (the "windows.webAccountProvider"
   extension, its application and package, the resource resolvers): answered slot by slot with what the provider's
   registration says (CloudExperienceHost's BackgroundTokenProvider); the slots nobody asks for answer E_NOTIMPL, logged
   with their slot number. Kinds: 0 extension, 1 application, 2 package, 3/4 resource resolvers. */
__declspec(dllexport) HRESULT WINAPI RoActivateInstance(void *hs, void **inst);
__declspec(dllexport) HRESULT WINAPI RoGetActivationFactory(void *hs, const GUID *iid, void **f);
typedef struct {
    const void *const *vt;
    int kind;
} SpyObj;
static SpyObj g_spyobj[5];
static HRESULT WINAPI spy_qi(void *t, const GUID *r, void **o)
{
    static const GUID com = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    char g[48];
    guid_str(r, g);
    if (!o) {
        return E_POINTER;
    }
    if (!memcmp(&r->Data2, &com.Data2, 12) && r->Data1 != 0) {
        *o = NULL;
        return E_NOINTERFACE;
    }
    slog("[act] StateRepository kind %d QI %s", ((SpyObj *)t)->kind, g);
    *o = t;
    return S_OK;
}
static const GUID wap_iid_map = {0x1B0D3570, 0x0877, 0x5EC2, {0x8A, 0x2C, 0x3B, 0x95, 0x39, 0x50, 0x6A, 0xCA}},
                  wap_iid_pvs = {0x629BDBC8, 0xD932, 0x4FF4, {0x96, 0xB9, 0x8D, 0x96, 0xC5, 0xC1, 0xE8, 0x58}};
/* a new PropertySet, as its IMap<String, Object> */
static IUnknown *wap_propset(void)
{
    void *hs = NULL, *ins = NULL;
    IUnknown *m = NULL;
    if (SUCCEEDED(hs_make(L"Windows.Foundation.Collections.PropertySet", &hs)) &&
        SUCCEEDED(RoActivateInstance(hs, &ins)) && ins) {
        ((IUnknown *)ins)->lpVtbl->QueryInterface((IUnknown *)ins, &wap_iid_map, (void **)&m);
        ((IUnknown *)ins)->lpVtbl->Release((IUnknown *)ins);
    }
    return m;
}
/* map.Insert(key, value) (IMap slot 10) */
static HRESULT wap_put(IUnknown *map, const WCHAR *key, IUnknown *val)
{
    typedef HRESULT(WINAPI * PIns)(void *, void *, void *, BYTE *);
    void *k = NULL;
    BYTE rep = 0;
    HRESULT hr = hs_make(key, &k);
    return SUCCEEDED(hr) ? WXR_SLOT(map, 10, PIns)(map, k, val, &rep) : hr;
}
/* PropertyValue.CreateString (IPropertyValueStatics slot 18) */
static IUnknown *wap_str(const WCHAR *s)
{
    typedef HRESULT(WINAPI * PStr)(void *, void *, void **);
    static void *pvs;
    void *hs = NULL, *v = NULL;
    if (!pvs && SUCCEEDED(hs_make(L"Windows.Foundation.PropertyValue", &hs))) {
        RoGetActivationFactory(hs, &wap_iid_pvs, &pvs);
    }
    hs = NULL;
    if (pvs && SUCCEEDED(hs_make(s, &hs))) {
        WXR_SLOT(pvs, 18, PStr)(pvs, hs, &v);
    }
    return (IUnknown *)v;
}
static HRESULT spy_call(SpyObj *o, int n, void *a, void *b, void *c)
{
    (void)b, (void)c;
    if (o->kind == 0 && n == 80) {
        IUnknown *outer = wap_propset(), *el = wap_propset();
        if (!outer || !el) {
            return E_FAIL;
        }
        wap_put(el, L"@Url", wap_str(L"https://login.live.com"));
        wap_put(el, L"@BackgroundEntryPoint", wap_str(L"MicrosoftAccount.TokenProvider.BackgroundTokenProvider"));
        wap_put(outer, L"WebAccountProvider", el);
        el->lpVtbl->Release(el);
        *(void **)a = outer;
        return S_OK;
    }
    if (o->kind <= 1 && n == 12) {
        *(void **)a = &g_spyobj[o->kind + 1];
        return S_OK;
    }
    if (o->kind == 2 && n == 22) {
        return hs_make(L"Microsoft.Windows.CloudExperienceHost_10.0.19041.3636_neutral_neutral_cw5n1h2txyewy", (void **)a);
    }
    if (o->kind == 3 && n == 6) {
        return hs_make(L"Microsoft account", (void **)a);
    }
    if (o->kind == 4 && n == 7) {
        return hs_make(L"", (void **)a);
    }
    if (o->kind == 1 && n == 132) {
        /* the provider's icon, another package's file to the app that shows the account pane: a resource reference, which
           the pane resolves itself. Anything else it opens with StorageFile.GetFileFromApplicationUriAsync. */
        return hs_make(L"@{Microsoft.Windows.CloudExperienceHost_10.0.19041.3636_neutral_neutral_cw5n1h2txyewy?ms-resource://"
                       L"Microsoft.Windows.CloudExperienceHost/Files/images/SmallLogo.png}",
                       (void **)a);
    }
    if (o->kind == 1 && n == 35) {
        return hs_make(L"Microsoft.Windows.CloudExperienceHost_cw5n1h2txyewy!App", (void **)a);
    }
    if (o->kind == 2 && n == 155) {
        *(UINT32 *)a = 0;
        return S_OK;
    }
    return E_NOTIMPL;
}
#define SPY(n)                                                                                                         \
    static HRESULT WINAPI spy_##n(void *t, void *a, void *b, void *c)                                                  \
    {                                                                                                                  \
        HRESULT hr = spy_call((SpyObj *)t, n, a, b, c);                                                                \
        slog("[act] StateRepository kind %d slot %d -> 0x%08lX (caller %p)", ((SpyObj *)t)->kind, n, (unsigned long)hr,            \
             __builtin_return_address(0));                                                                             \
        return hr;                                                                                                     \
    }
SPY(3) SPY(4) SPY(5) SPY(6) SPY(7) SPY(8) SPY(9) SPY(10) SPY(11) SPY(12) SPY(13) SPY(14) SPY(15) SPY(16) SPY(17) SPY(18) SPY(19) SPY(20) SPY(21) SPY(22) SPY(23) SPY(24) SPY(25) SPY(26) SPY(27) SPY(28) SPY(29) SPY(30) SPY(31) SPY(32) SPY(33) SPY(34) SPY(35) SPY(36) SPY(37) SPY(38) SPY(39) SPY(40) SPY(41) SPY(42) SPY(43) SPY(44) SPY(45) SPY(46) SPY(47) SPY(48) SPY(49) SPY(50) SPY(51) SPY(52) SPY(53) SPY(54) SPY(55) SPY(56) SPY(57) SPY(58) SPY(59) SPY(60) SPY(61) SPY(62) SPY(63) SPY(64) SPY(65) SPY(66) SPY(67) SPY(68) SPY(69) SPY(70) SPY(71) SPY(72) SPY(73) SPY(74) SPY(75) SPY(76) SPY(77) SPY(78) SPY(79) SPY(80) SPY(81) SPY(82) SPY(83) SPY(84) SPY(85) SPY(86) SPY(87) SPY(88) SPY(89) SPY(90) SPY(91) SPY(92) SPY(93) SPY(94) SPY(95) SPY(96) SPY(97) SPY(98) SPY(99) SPY(100) SPY(101) SPY(102) SPY(103) SPY(104) SPY(105) SPY(106) SPY(107) SPY(108) SPY(109) SPY(110) SPY(111) SPY(112) SPY(113) SPY(114) SPY(115) SPY(116) SPY(117) SPY(118) SPY(119) SPY(120) SPY(121) SPY(122) SPY(123) SPY(124) SPY(125) SPY(126) SPY(127) SPY(128) SPY(129) SPY(130) SPY(131) SPY(132) SPY(133) SPY(134) SPY(135) SPY(136) SPY(137) SPY(138) SPY(139) SPY(140) SPY(141) SPY(142) SPY(143) SPY(144) SPY(145) SPY(146) SPY(147) SPY(148) SPY(149) SPY(150) SPY(151) SPY(152) SPY(153) SPY(154) SPY(155) SPY(156) SPY(157) SPY(158) SPY(159) SPY(160) SPY(161) SPY(162) SPY(163) SPY(164) SPY(165) SPY(166) SPY(167) SPY(168) SPY(169) SPY(170) SPY(171) SPY(172) SPY(173) SPY(174) SPY(175) SPY(176) SPY(177) SPY(178) SPY(179) SPY(180) SPY(181) SPY(182) SPY(183) SPY(184) SPY(185) SPY(186) SPY(187) SPY(188) SPY(189) SPY(190) SPY(191) SPY(192) SPY(193) SPY(194) SPY(195) SPY(196) SPY(197) SPY(198) SPY(199)
static const void *const vt_spy[] = {spy_qi, bi_ev_ref, bi_ev_ref, spy_3, spy_4, spy_5, spy_6, spy_7, spy_8, spy_9, spy_10, spy_11, spy_12, spy_13, spy_14, spy_15, spy_16, spy_17, spy_18, spy_19, spy_20, spy_21, spy_22, spy_23, spy_24, spy_25, spy_26, spy_27, spy_28, spy_29, spy_30, spy_31, spy_32, spy_33, spy_34, spy_35, spy_36, spy_37, spy_38, spy_39, spy_40, spy_41, spy_42, spy_43, spy_44, spy_45, spy_46, spy_47, spy_48, spy_49, spy_50, spy_51, spy_52, spy_53, spy_54, spy_55, spy_56, spy_57, spy_58, spy_59, spy_60, spy_61, spy_62, spy_63, spy_64, spy_65, spy_66, spy_67, spy_68, spy_69, spy_70, spy_71, spy_72, spy_73, spy_74, spy_75, spy_76, spy_77, spy_78, spy_79, spy_80, spy_81, spy_82, spy_83, spy_84, spy_85, spy_86, spy_87, spy_88, spy_89, spy_90, spy_91, spy_92, spy_93, spy_94, spy_95, spy_96, spy_97, spy_98, spy_99, spy_100, spy_101, spy_102, spy_103, spy_104, spy_105, spy_106, spy_107, spy_108, spy_109, spy_110, spy_111, spy_112, spy_113, spy_114, spy_115, spy_116, spy_117, spy_118, spy_119, spy_120, spy_121, spy_122, spy_123, spy_124, spy_125, spy_126, spy_127, spy_128, spy_129, spy_130, spy_131, spy_132, spy_133, spy_134, spy_135, spy_136, spy_137, spy_138, spy_139, spy_140, spy_141, spy_142, spy_143, spy_144, spy_145, spy_146, spy_147, spy_148, spy_149, spy_150, spy_151, spy_152, spy_153, spy_154, spy_155, spy_156, spy_157, spy_158, spy_159, spy_160, spy_161, spy_162, spy_163, spy_164, spy_165, spy_166, spy_167, spy_168, spy_169, spy_170, spy_171, spy_172, spy_173, spy_174, spy_175, spy_176, spy_177, spy_178, spy_179, spy_180, spy_181, spy_182, spy_183, spy_184, spy_185, spy_186, spy_187, spy_188, spy_189, spy_190, spy_191, spy_192, spy_193, spy_194, spy_195, spy_196, spy_197, spy_198, spy_199};
static SpyObj g_spyobj[5] = {{vt_spy, 0}, {vt_spy, 1}, {vt_spy, 2}, {vt_spy, 3}, {vt_spy, 4}};
/* ApplicationResourceResolver / PackageResourceResolver statics slot 6: Create(application or package) */
static HRESULT WINAPI spy_ars_create(void *t, void *app, void **o)
{
    (void)t;
    slog("[act] ApplicationResourceResolver.Create(%p)", app);
    *o = &g_spyobj[3];
    return S_OK;
}
static HRESULT WINAPI spy_prs_create(void *t, void *pkg, void **o)
{
    (void)t;
    slog("[act] PackageResourceResolver.Create(%p)", pkg);
    *o = &g_spyobj[4];
    return S_OK;
}
static const void *const vt_spy_ars[] = {BI_BASE, spy_ars_create};
static const void *const vt_spy_prs[] = {BI_BASE, spy_prs_create};
static const GUID spy_iid_ars = {0x84463B2A, 0xC88E, 0x4597, {0xB4, 0x1F, 0x17, 0xD3, 0xBF, 0x64, 0x86, 0xE9}},
                  spy_iid_prs = {0xCB4720B3, 0x052A, 0x4478, {0xB3, 0x48, 0x29, 0xA7, 0xCF, 0x0D, 0x82, 0x8E}};
static HRESULT WINAPI spy_getat(void *t, UINT32 i, void **o)
{
    (void)t;
    if (!o) {
        return E_POINTER;
    }
    *o = i == 0 ? (void *)&g_spyobj[0] : NULL;
    return i == 0 ? S_OK : E_BOUNDS;
}
static HRESULT WINAPI spy_size(void *t, UINT32 *n)
{
    (void)t;
    if (n) {
        *n = 1;
    }
    return S_OK;
}
static HRESULT WINAPI spy_getmany(void *t, UINT32 start, UINT32 cap, void **items, UINT32 *n)
{
    (void)t;
    if (start == 0 && cap && items) {
        items[0] = (void *)&g_spyobj[0];
        *n = 1;
    } else if (n) {
        *n = 0;
    }
    return S_OK;
}
static const void *const vt_spy_view[] = {bi_ev_qi,    bi_ev_ref, bi_ev_ref, bi_ev_iids,    bi_ev_name,
                                          bi_ev_trust, spy_getat, spy_size,  bi_ev_indexof, spy_getmany};
static const void *const *const g_spy_view = vt_spy_view;
static HRESULT WINAPI bi_sr_extensions(void *t, void *user, void *category, void **o)
{
    (void)t;
    (void)user;
    if (!o) {
        return E_POINTER;
    }
    if (hs_raw(category) && !_wcsicmp(hs_raw(category), L"windows.webAccountProvider")) {
        slog("[act] StateRepository: extensions of category %ls -> the Microsoft account provider", hs_raw(category));
        *o = (void *)&g_spy_view;
        return S_OK;
    }
    slog("[act] StateRepository: extensions of category %ls -> none (no package database; WXR's package list)",
         hs_raw(category));
    *o = (void *)&g_empty_view;
    return S_OK;
}
static const void *const vt_sr_user[] = {BI_BASE,    bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl,
                                         bi_sr_user, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl};
static const void *const vt_sr_ext[] = {BI_BASE,    bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl,
                                        bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl,
                                        bi_notimpl, bi_notimpl, bi_notimpl, bi_sr_extensions, bi_notimpl,
                                        bi_notimpl, bi_notimpl, bi_notimpl};
static const GUID bi_iid_sr_user = {0x84103CCB, 0x2FD7, 0x4D6C, {0x96, 0x2E, 0x5D, 0x85, 0x82, 0xB4, 0xC7, 0x20}},
                  bi_iid_sr_ext = {0xB94B62A2, 0x4012, 0x4B7E, {0xA3, 0x95, 0xF2, 0x1C, 0xC6, 0x65, 0xFD, 0x12}};
/* Windows.Internal.StateRepository.Package statics {0450CE77} slot 52: (user, package full name) -> package. Asked by an
   app's Windows.Security.Authentication.Web.Core (CWebTokenRequestResultOperation, IsCallerMUMA) for the caller's own
   package; it then reads package slot 155 (2 = a multi-user app). Answered with the provider's package object.
   Windows.ApplicationModel.dll asks too, for the Package of a PackageCatalog event: "not found" there, and it makes the
   Package from its name (the rtstub's internal Package factory, rt_extra.c), as Windows does for a removed one. */
static HRESULT WINAPI bi_sr_pkg_find(void *t, void *user, void *name, void **o)
{
    (void)t;
    (void)user;
    slog("[act] StateRepository: package %ls", hs_raw(name) ? hs_raw(name) : L"");
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    {
        HMODULE m = NULL;
        WCHAR path[MAX_PATH] = L"", *file;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)__builtin_return_address(0), &m);
        if (m && GetModuleFileNameW(m, path, MAX_PATH) && (file = wcsrchr(path, '\\')) != NULL &&
            !_wcsicmp(file + 1, L"Windows.ApplicationModel.dll")) {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
    }
    *o = &g_spyobj[2];
    return S_OK;
}
static const void *const vt_sr_pkg[] = {BI_BASE, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_notimpl, bi_sr_pkg_find};
static const GUID bi_iid_sr_pkg = {0x0450CE77, 0xAF0D, 0x40AC, {0x93, 0xFD, 0x1E, 0x5D, 0x48, 0xC8, 0x94, 0x19}};
static const void *const vt_mx_static[] = {BI_BASE, mx_static_get};
static const void *bi_srp_obj[2], *bi_sru_obj[2], *bi_sre_obj[2], *bi_mx_obj[2], *bi_ars_obj[2], *bi_prs_obj[2];
static const BiIface bi_ars_if[] = {{&bi_iid_act, vt_factory}, {&spy_iid_ars, vt_spy_ars}};
static const BiIface bi_prs_if[] = {{&bi_iid_act, vt_factory}, {&spy_iid_prs, vt_spy_prs}};
static const BiIface bi_mx_if[] = {{&bi_iid_act, vt_factory}, {&mx_iid_static, vt_mx_static}};
static const BiIface bi_sru_if[] = {{&bi_iid_act, vt_factory}, {&bi_iid_sr_user, vt_sr_user}};
static const BiIface bi_sre_if[] = {{&bi_iid_act, vt_factory}, {&bi_iid_sr_ext, vt_sr_ext}};
static const BiIface bi_srp_if[] = {{&bi_iid_act, vt_factory}, {&bi_iid_sr_pkg, vt_sr_pkg}};
static const void *bi_mm_obj[5], *bi_act_obj[2], *bi_net_obj[3];
static const BiIface bi_mm_if[] = {{&bi_iid_act, vt_factory},
                                   {&bi_iid_mm1, vt_mm1},
                                   {&bi_iid_mm2, vt_mm2},
                                   {&bi_iid_mm3, vt_mm3},
                                   {&bi_iid_mm4, vt_mm4}};
static const BiIface bi_act_if[] = {{&bi_iid_act, vt_factory}, {&bi_iid_act1, vt_act}};
static const BiIface bi_net_if[] = {{&bi_iid_act, vt_factory}, {&bi_iid_net1, vt_net1}, {&bi_iid_net2, vt_net2}};
static const BiClass g_biclass[] = {{L"Windows.System.MemoryManager", bi_mm_if, 5},
                                    {L"Windows.Foundation.Diagnostics.AsyncCausalityTracer", bi_act_if, 2},
                                    {L"Windows.Networking.Connectivity.NetworkInformation", bi_net_if, 3},
                                    {L"Windows.Internal.StateRepository.User", bi_sru_if, 2},
                                    {L"Windows.Internal.StateRepository.ApplicationExtension", bi_sre_if, 2},
                                    {L"Windows.Internal.Shell.ModalExperience.ModalExperienceManager", bi_mx_if, 2},
                                    {L"Windows.Internal.StateRepository.ApplicationResourceResolver", bi_ars_if, 2},
                                    {L"Windows.Internal.StateRepository.PackageResourceResolver", bi_prs_if, 2},
                                    {L"Windows.Internal.StateRepository.Package", bi_srp_if, 2}};
#define BI_NCLASS 9
static const void **bi_slots(const BiClass *c)
{
    return c->ifaces == bi_mm_if    ? bi_mm_obj
           : c->ifaces == bi_net_if ? bi_net_obj
           : c->ifaces == bi_sru_if ? bi_sru_obj
           : c->ifaces == bi_sre_if ? bi_sre_obj
           : c->ifaces == bi_mx_if  ? bi_mx_obj
           : c->ifaces == bi_ars_if ? bi_ars_obj
           : c->ifaces == bi_prs_if ? bi_prs_obj
           : c->ifaces == bi_srp_if ? bi_srp_obj
                                    : bi_act_obj;
}
static const BiClass *bi_class_of(void *t)
{
    int i, k;
    for (i = 0; i < BI_NCLASS; i++) {
        const void **s = bi_slots(&g_biclass[i]);
        for (k = 0; k < g_biclass[i].n; k++) {
            if ((const void **)t == &s[k]) {
                return &g_biclass[i];
            }
        }
    }
    return NULL;
}
static HRESULT WINAPI bi_qi(void *t, REFIID iid, void **o)
{
    const BiClass *c = bi_class_of(t);
    const void **s;
    int k;
    if (!c || !o) {
        return E_POINTER;
    }
    s = bi_slots(c);
    *o = NULL;
    if (!memcmp(iid, &bi_iid_unk, sizeof(GUID)) || !memcmp(iid, &bi_iid_insp, sizeof(GUID)) ||
        !memcmp(iid, &bi_iid_agile, sizeof(GUID))) {
        *o = &s[0];
        return S_OK;
    }
    for (k = 0; k < c->n; k++) {
        if (!memcmp(iid, c->ifaces[k].iid, sizeof(GUID))) {
            *o = &s[k];
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}
static HRESULT WINAPI bi_getclassname(void *t, void **hs)
{
    const BiClass *c = bi_class_of(t);
    if (!c || !hs || !hs_init()) {
        return E_FAIL;
    }
    return p_create(c->cls, (UINT32)wcslen(c->cls), hs);
}
/* returns an IActivationFactory* for a built-in class name, or NULL */
static void *bi_factory(const WCHAR *cls)
{
    int i, k;
    for (i = 0; i < BI_NCLASS; i++) {
        if (!lstrcmpiW(cls, g_biclass[i].cls)) {
            const void **s = bi_slots(&g_biclass[i]);
            for (k = 0; k < g_biclass[i].n; k++) {
                s[k] = g_biclass[i].ifaces[k].vt;
            }
            slog("[act] %ls -> built-in", cls);
            return &s[0];
        }
    }
    return NULL;
}
/* 1 when dll (Windows.UI.dll) is named after a namespace of cls (Windows.UI.Core.CoreWindow) */
static int cat_ns_dll(const WCHAR *cls, const WCHAR *dll)
{
    int n = lstrlenW(dll);
    if (n > 4 && !lstrcmpiW(dll + n - 4, L".dll")) {
        n -= 4;
    }
    return n > 0 && !_wcsnicmp(cls, dll, n) && cls[n] == L'.';
}
/* environment.ini [msa] signin=windows: Windows' own sign-in (the token broker, the AccountsControl app, the Microsoft
   account provider) serves the account classes instead of the signed-out stand-ins. Setup writes it with the sign-in component. */
static int msa_windows_signin(void)
{
    static int v = -1;
    if (v < 0) {
        WCHAR p[MAX_PATH], s[16] = L"";
        if (g_wxr_root[0]) {
            _snwprintf(p, MAX_PATH, L"%ls\\environment.ini", g_wxr_root);
            GetPrivateProfileStringW(L"msa", L"signin", L"", s, 16, p);
        }
        v = !_wcsicmp(s, L"windows");
    }
    return v;
}
/* the stand-ins WXR Sign-in has for those classes (src\rtstub\classes.txt) */
static int msa_account_class(const WCHAR *c)
{
    static const WCHAR core[] = L"Windows.Security.Authentication.Web.Core.";
    return !wcsncmp(c, core, wcslen(core)) ||
           !wcscmp(c, L"Windows.Security.Credentials.WebAccountProvider") ||
           !wcscmp(c, L"Windows.UI.ApplicationSettings.AccountsSettingsPane") ||
           !wcscmp(c, L"Windows.UI.ApplicationSettings.WebAccountProviderCommand") ||
           !wcscmp(c, L"Windows.UI.ApplicationSettings.WebAccountCommand");
}
static HRESULT get_factory(void *hs, void **f)
{
    const WCHAR *c;
    UINT32 n = 0;
    WCHAR cls[200];
    int i, pass;
    HRESULT hr = REGDB_E_CLASSNOTREG;
    if (!hs_init()) {
        return E_NOTIMPL;
    }
    c = p_raw(hs, &n);
    if (n > 190) {
        n = 190;
    }
    memcpy(cls, c, n * 2);
    cls[n] = 0;
    {
        void *b = bi_factory(cls);
        if (!b) {
            b = shell_builtin_factory(cls);
        }
        if (!b && !lstrcmpW(cls, L"Windows.Foundation.Uri")) {
            b = uri_factory();
        }
        if (b) {
            *f = b;
            return S_OK;
        }
    }
    hr = regaf_get(hs, cls, f);
    if (hr != S_FALSE) {
        slog("[act] %ls -> registered by this process (0x%08lX)", cls, (unsigned long)hr);
        return hr;
    }
    alock(1);
    act_init();
    alock(0);
    { /* wxrstub.dll (generated stand-ins for classes whose Win10 implementation needs a Win10 service: background tasks, notifications);
         it answers REGDB_E_CLASSNOTREG for everything else. */
        typedef HRESULT(WINAPI * PDGAF)(void *, void **);
        static PDGAF stub;
        static LONG tried;
        if (!InterlockedExchange(&tried, 1)) {
            WCHAR p[MAX_PATH];
            HMODULE m;
            _snwprintf(p, MAX_PATH, L"%s\\wxrstub.dll", g_dir);
            m = LoadLibraryW(p);
            stub = m ? (PDGAF)GetProcAddress(m, "DllGetActivationFactory") : NULL;
            slog("[act] stand-in classes: %ls %s", p, stub ? "loaded" : "not loaded");
        }
        if (stub && !(msa_account_class(cls) && msa_windows_signin()) && SUCCEEDED(stub(hs, f)) && *f) {
            slog("[act] %ls -> stand-in (wxrstub)", cls);
            return S_OK;
        }
    }
    /* the catalog lists every image DLL that merely mentions the name (TokenBroker.dll and UiaManager.dll mention
       Windows.UI.Core.CoreWindow): a DLL named after the class's namespace (Windows.UI.dll) is tried first, so the
       others are not loaded into every app */
    for (pass = 0; pass < 2; pass++)
    for (i = cat_next_match(cls, -1); i >= 0; i = cat_next_match(cls, i)) {
        if (g_cat[i].dll < 0 || cat_ns_dll(cls, g_dllname[g_cat[i].dll]) != !pass) {
            continue;
        }
        hr = try_dll(g_cat[i].dll, hs, f);
        if (hr == REGDB_E_CLASSNOTREG) {
            HMODULE m = act_load(g_cat[i].dll);
            int none = !m || !GetProcAddress(m, "DllGetActivationFactory");
            slog("[act] %ls: %ls does not serve it (dropped from the catalog%s)", cls, g_dllname[g_cat[i].dll],
                 none ? ": no DllGetActivationFactory" : " for this process");
            cat_drop(i, none);
            continue;
        }
        if (!(SUCCEEDED(hr) && *f) && (hr != (HRESULT)0x80040111 || wcsstr(cls, L"UIContext"))) {
            slog("[act] %ls: %ls DllGetActivationFactory -> 0x%08lX (f=%p)", cls, g_dllname[g_cat[i].dll],
                 (unsigned long)hr, *f);
        }
        if (SUCCEEDED(hr) && *f) {
            slog("[act] %ls -> %ls (0x%08lX)", cls, g_dllname[g_cat[i].dll], (unsigned long)hr);
            if (!lstrcmpW(cls, L"Windows.Internal.UI.ApplicationSettings.AccountsControlBroker")) {
                pkg_account_pane(1);
            }
            if (!lstrcmpW(cls, L"Windows.Storage.KnownFolders")) {
                knownfolders_patch(*f);
            }
            return hr;
        }
    }
    /* Windows.UI.Composition.* classes the catalog does not list (e.g. CompositionEffectSourceParameter): dcomp
       serves that namespace */
    if (!wcsncmp(cls, L"Windows.UI.Composition.", 23)) {
        for (i = 0; i < g_ndll; i++) {
            if (!lstrcmpiW(g_dllname[i], L"dcomp.dll")) {
                HRESULT h2 = try_dll(i, hs, f);
                slog("[act] %ls -> dcomp (not in catalog) 0x%08lX", cls, (unsigned long)h2);
                if (SUCCEEDED(h2) && *f) {
                    return h2;
                }
                break;
            }
        }
    }
    if (hr == REGDB_E_CLASSNOTREG) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 50) {
            slog("[act] %ls: no DLL serves it (0x%08lX)", cls, (unsigned long)hr);
        }
    }
    return hr;
}
/* RoGetActivationFactory on a thread outside COM, with no MTA in the process, is CO_E_NOTINITIALIZED in Win10's
   combase (KxCom answers S_OK). C++/WinRT relies on it: it calls CoIncrementMTAUsage and retries, so the thread
   joins the implicit MTA (Notepad 11 quit without it). Windows 11 XAML's Window also answers
   ICompositionSupportsSystemBackdrop {397DAFE4-...}, where WinUI 2's MicaController puts the Mica brush; 19041's
   Window does not. As in PR #6, IWindowStatics::get_Current and the returned Window's QueryInterface are wrapped:
   when XAML refuses that IID, dcomp's host (WxrDcomp_SystemBackdropHost) answers and draws the brush under the
   content. */
typedef HRESULT(WINAPI *PWinQI_)(void *, REFIID, void **);
typedef HRESULT(WINAPI *PWinCur_)(void *, void **);
static PWinQI_ g_winqi_real;
static PWinCur_ g_wincur_real;
static SRWLOCK g_win_patch = SRWLOCK_INIT;
static void **g_win_vt, **g_winst_vt;
static BOOL win_write_slot(void **slot, void *fn)
{
    DWORD old, x;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) {
        return FALSE;
    }
    InterlockedExchangePointer(slot, fn);
    VirtualProtect(slot, sizeof *slot, old, &x);
    return TRUE;
}
static HRESULT WINAPI win_qi_hook(void *self, REFIID iid, void **pp)
{
    static const GUID sb = {0x397DAFE4, 0xB6C2, 0x5BB9, {0x95, 0x1D, 0xF5, 0x70, 0x7D, 0xE8, 0xB7, 0xBC}};
    typedef HRESULT(WINAPI * PHost)(void *, void **);
    static PHost host;
    static LONG looked;
    HRESULT hr = g_winqi_real(self, iid, pp);
    if (hr != E_NOINTERFACE || !pp || !IsEqualGUID(iid, &sb)) {
        return hr;
    }
    if (!InterlockedExchange(&looked, 1)) {
        HMODULE mods[512];
        DWORD need = 0, i;
        typedef BOOL(WINAPI * PEnum)(HANDLE, HMODULE *, DWORD, DWORD *);
        PEnum en = (PEnum)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32EnumProcessModules");
        if (en && en(GetCurrentProcess(), mods, sizeof mods, &need)) {
            for (i = 0; i < need / sizeof(HMODULE) && !host; i++) {
                host = (PHost)GetProcAddress(mods[i], "WxrDcomp_SystemBackdropHost");
            }
        }
        slog("[xaml] Window: ICompositionSupportsSystemBackdrop asked (WinUI Mica), dcomp host %s",
             host ? "found" : "not found");
    }
    return host ? host(self, pp) : hr;
}
static HRESULT WINAPI win_current_hook(void *factory, void **out)
{
    HRESULT hr = g_wincur_real(factory, out);
    if (SUCCEEDED(hr) && out && *out) {
        void **vt = WXR_VTBL(*out);
        AcquireSRWLockExclusive(&g_win_patch);
        if (!g_win_vt) {
            g_winqi_real = (PWinQI_)vt[0];
            if (win_write_slot(vt, (void *)win_qi_hook)) {
                g_win_vt = vt;
                slog("[xaml] Window.Current: QueryInterface wrapped (system backdrop)");
            }
        }
        ReleaseSRWLockExclusive(&g_win_patch);
    }
    return hr;
}
static void xaml_window_factory(IUnknown *f)
{
    /* IWindowStatics: 6 get_Current */
    static const GUID statics = {0x93328409, 0x4EA1, 0x4AFA, {0x83, 0xDC, 0x0C, 0x4E, 0x73, 0xE8, 0x8B, 0xB1}};
    IUnknown *st = NULL;
    if (g_winst_vt || FAILED(f->lpVtbl->QueryInterface(f, &statics, (void **)&st)) || !st) {
        return;
    }
    AcquireSRWLockExclusive(&g_win_patch);
    if (!g_winst_vt) {
        void **vt = WXR_VTBL(st);
        g_wincur_real = (PWinCur_)vt[6];
        if (win_write_slot(&vt[6], (void *)win_current_hook)) {
            g_winst_vt = vt;
        }
    }
    ReleaseSRWLockExclusive(&g_win_patch);
    st->lpVtbl->Release(st);
}
/* Classes Windows 10 serves out of process from a service (TokenBrokerInternal: the TokenBroker service): the broker
   hosts that service and hands out the factory's interface, marshaled ("factory" request, wxroop.inc). Asked only for
   classes nothing in this process serves; a class the broker does not serve is asked once per process. */
static HRESULT oop_factory(void *hs, const GUID *iid, void **out)
{
    static WCHAR miss[64][128];
    static LONG nmiss;
    static int broker = -1;
    const WCHAR *cls = hs_raw(hs);
    WCHAR pn[96];
    char req[700], gs[48], *rep;
    DWORD n = 0;
    LONG i;
    HRESULT hr = REGDB_E_CLASSNOTREG;
    if (broker < 0) {
        char exe[MAX_PATH], *b;
        GetModuleFileNameA(NULL, exe, MAX_PATH);
        b = strrchr(exe, '\\');
        broker = !lstrcmpiA(b ? b + 1 : exe, "wxrsvc.exe");
    }
    if (broker || !g_wxr_on || !*cls) {
        return hr;
    }
    for (i = 0; i < nmiss && i < 64; i++) {
        if (!lstrcmpW(miss[i], cls)) {
            return hr;
        }
    }
    if (!(rep = (char *)malloc(65536))) {
        return E_OUTOFMEMORY;
    }
    guid_str(iid, gs);
    n = (DWORD)_snprintf(req, sizeof req - 1, "factory\t");
    n += (DWORD)WideCharToMultiByte(CP_UTF8, 0, cls, -1, req + n, 600, NULL, NULL) - 1;
    _snprintf(req + n, sizeof req - 1 - n, "\t%s", gs);
    req[sizeof req - 1] = 0;
    wxr_broker_pipe_w(g_wxr_root, pn, 96);
    if (!CallNamedPipeW(pn, req, (DWORD)strlen(req), rep, 65535, &n, 5000)) {
        /* no answer says nothing about the class: not remembered as missing, the next call asks again */
        slog("[act] %ls: broker not reachable (%lu)", cls, GetLastError());
        free(rep);
        return hr;
    }
    rep[n] = 0;
    if (!strncmp(rep, "ok\t", 3)) {
        SIZE_T len = strlen(rep + 3) / 2, k;
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, len ? len : 1);
        BYTE *b = g ? (BYTE *)GlobalLock(g) : NULL;
        IStream *s = NULL;
        if (b) {
            for (k = 0; k < len; k++) {
                unsigned v = 0;
                sscanf(rep + 3 + k * 2, "%2x", &v);
                b[k] = (BYTE)v;
            }
            GlobalUnlock(g);
        }
        if (b && SUCCEEDED(CreateStreamOnHGlobal(g, TRUE, &s))) {
            ps_ensure();
            hr = CoUnmarshalInterface(s, iid, out);
            s->lpVtbl->Release(s);
        } else if (g) {
            GlobalFree(g);
        }
        slog("[act] %ls %s -> broker-hosted service (%u bytes, unmarshal 0x%08lX)", cls, gs, (unsigned)len,
             (unsigned long)hr);
        free(rep);
        return hr;
    }
    if (n) {
        slog("[act] %ls: broker: %s", cls, rep);
    }
    i = InterlockedIncrement(&nmiss) - 1;
    if (i < 64) {
        lstrcpynW(miss[i], cls, 128);
    }
    free(rep);
    return hr;
}
/* AccountsSettingsPane.Show...ForUserAsync(user) (the Store's "Sign in"): Windows.AccountsControl.dll compares the user
   with the UserManager service's object and hands it to the pane's process. Apps hold WXR's stand-in
   Windows.System.User, which can do neither, and there is only the one user: the calls without a user are the same. */
static HRESULT pane_without_user(IUnknown *statics, int slot, void **out)
{
    static const GUID statics2 = {0xD21DF7C2, 0xCE0D, 0x484F, {0xB8, 0xE8, 0xE8, 0x23, 0xC2, 0x15, 0x76, 0x5E}};
    typedef HRESULT(WINAPI * PShow)(void *, void **);
    IUnknown *s2 = NULL;
    HRESULT hr = statics->lpVtbl->QueryInterface(statics, &statics2, (void **)&s2);
    if (SUCCEEDED(hr)) {
        hr = WXR_SLOT(s2, slot, PShow)(s2, out);
        s2->lpVtbl->Release(s2);
    }
    slog("[act] AccountsSettingsPane.%s for the user -> 0x%08lX", slot == 6 ? "ShowManageAccounts" : "ShowAddAccount",
         (unsigned long)hr);
    return hr;
}
static HRESULT WINAPI pane_manage_for_user(IUnknown *statics, void *user, void **out)
{
    (void)user;
    return pane_without_user(statics, 6, out);
}
static HRESULT WINAPI pane_add_for_user(IUnknown *statics, void *user, void **out)
{
    (void)user;
    return pane_without_user(statics, 7, out);
}
static void accounts_pane_factory(IUnknown *f)
{
    static const GUID statics3 = {0x08410458, 0xA2BA, 0x4C6F, {0xB4, 0xAC, 0x48, 0xF5, 0x14, 0x33, 0x12, 0x16}};
    static BOOL done;
    IUnknown *st = NULL;
    if (done || !msa_windows_signin() || FAILED(f->lpVtbl->QueryInterface(f, &statics3, (void **)&st)) || !st) {
        return;
    }
    AcquireSRWLockExclusive(&g_win_patch);
    if (!done) {
        void **vt = WXR_VTBL(st);
        done = win_write_slot(&vt[6], (void *)pane_manage_for_user) && win_write_slot(&vt[7], (void *)pane_add_for_user);
    }
    ReleaseSRWLockExclusive(&g_win_patch);
    st->lpVtbl->Release(st);
}
/* A saved account's picture in the account pane. It is a stream of the token broker's process, and the pane clones it
   for the AccountsControl app on another thread than the one that received it. On Windows 10 the proxy of an agile
   object is agile; Windows 7 refuses the call (RPC_E_WRONG_THREAD) and the app shows an empty window. The pane gets a
   copy in this process's memory instead, a stream any thread can use. */
typedef HRESULT(WINAPI *PWebAccountData_)(void *, void *, IUnknown *, int, void **);
static PWebAccountData_ g_webaccountdata;
static HRESULT WINAPI pane_account_with_stream(void *t, void *account, IUnknown *icon, int state, void **out)
{
    IStream *from = NULL, *mem = NULL;
    IUnknown *copy = NULL;
    HRESULT hr;
    if (icon && *(const void **)icon != (const void *)rs_vt_ras) {
        ULARGE_INTEGER got;
        LARGE_INTEGER z;
        got.QuadPart = 0;
        z.QuadPart = 0;
        if (SUCCEEDED(hr = CreateStreamOverRandomAccessStream(icon, &IID_IStream, (void **)&from)) &&
            SUCCEEDED(hr = CreateStreamOnHGlobal(NULL, TRUE, &mem))) {
            BYTE part[4096];
            ULONG n = 0;
            while (SUCCEEDED(hr = from->lpVtbl->Read(from, part, sizeof part, &n)) && n &&
                   SUCCEEDED(hr = mem->lpVtbl->Write(mem, part, n, NULL))) {
                got.QuadPart += n;
            }
            mem->lpVtbl->Seek(mem, z, STREAM_SEEK_SET, NULL);
            if (SUCCEEDED(hr)) {
                hr = CreateRandomAccessStreamOverStream(mem, 0, &RS_IID_IRandomAccessStream, (void **)&copy);
            }
        }
        slog("[act] account picture copied into this process: %llu bytes, 0x%08lX", (unsigned long long)got.QuadPart,
             (unsigned long)hr);
        if (mem) {
            mem->lpVtbl->Release(mem);
        }
        if (from) {
            from->lpVtbl->Release(from);
        }
    }
    hr = g_webaccountdata(t, account, copy ? copy : icon, state, out);
    if (copy) {
        copy->lpVtbl->Release(copy);
    }
    return hr;
}
static void webaccountdata_factory(IUnknown *f)
{
    static const GUID factory = {0x9E935434, 0xF197, 0x4D6A, {0xB6, 0x5E, 0xC6, 0xAD, 0x45, 0x0A, 0xA0, 0x10}};
    IUnknown *st = NULL;
    if (g_webaccountdata || FAILED(f->lpVtbl->QueryInterface(f, &factory, (void **)&st)) || !st) {
        return;
    }
    AcquireSRWLockExclusive(&g_win_patch);
    if (!g_webaccountdata) {
        void **vt = WXR_VTBL(st);
        g_webaccountdata = (PWebAccountData_)vt[8]; /* CreateWebAccountDataWithStream */
        win_write_slot(&vt[8], (void *)pane_account_with_stream);
    }
    ReleaseSRWLockExclusive(&g_win_patch);
    st->lpVtbl->Release(st);
}
/* the broker's side of oop_factory (wxroop.inc): a class a hosted service registered, its factory's iid interface
   marshaled into s for another process of this machine. S_FALSE: no hosted service serves cls. */
__declspec(dllexport) HRESULT WINAPI WxrServeFactory(const WCHAR *cls, const GUID *iid, IStream *s)
{
    typedef HRESULT(WINAPI * PDel)(void *);
    void *hs = NULL;
    IUnknown *f = NULL, *itf = NULL;
    HRESULT hr = hs_make(cls, &hs);
    if (FAILED(hr)) {
        return hr;
    }
    hr = regaf_get(hs, cls, (void **)&f);
    if (hr == S_OK && f) {
        hr = f->lpVtbl->QueryInterface(f, iid, (void **)&itf);
        if (SUCCEEDED(hr)) {
            ps_ensure();
            hr = CoMarshalInterface(s, iid, itf, MSHCTX_LOCAL, NULL, MSHLFLAGS_NORMAL);
            itf->lpVtbl->Release(itf);
        }
        f->lpVtbl->Release(f);
    } else if (SUCCEEDED(hr)) {
        hr = S_FALSE;
    }
    if (FAILED(hr)) {
        char gs[48];
        guid_str(iid, gs);
        slog("[act] serve %ls %s -> 0x%08lX", cls, gs, (unsigned long)hr);
    }
    {
        HMODULE m = GetModuleHandleA("combase.dll"); /* where hs_init found WindowsCreateString */
        PDel del;
        if (!m) {
            m = GetModuleHandleA("api-ms-win-core-winrt-string-l1-1-0.dll");
        }
        del = m ? (PDel)GetProcAddress(m, "WindowsDeleteString") : NULL;
        if (del && hs) {
            del(hs);
        }
    }
    return hr;
}
__declspec(dllexport) HRESULT WINAPI RoGetActivationFactory(void *hs, const GUID *iid, void **out)
{
    void *f = NULL;
    HRESULT hr;
    PRoGet h;
    APTTYPE at;
    APTTYPEQUALIFIER aq;
    if (!out) {
        return E_INVALIDARG;
    }
    *out = NULL;
    if (CoGetApartmentType(&at, &aq) == CO_E_NOTINITIALIZED) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[act] %ls: thread outside COM and no MTA -> CO_E_NOTINITIALIZED (as Windows)",
                 hs && hs_init() ? p_raw(hs, NULL) : L"?");
        }
        return CO_E_NOTINITIALIZED;
    }
    hr = get_factory(hs, &f);
    {
        static int trace = -1;
        if (trace < 0) {
            trace = GetEnvironmentVariableA("WXR_LOGACT", NULL, 0) ? 1 : 0;
        }
        if (trace) {
            char gs[48];
            guid_str(iid, gs);
            slog("[rgaf] %ls %s -> factory 0x%08lX", p_raw(hs, NULL), gs, (unsigned long)hr);
        }
    }
    if (SUCCEEDED(hr) && f) {
        void **vt = WXR_VTBL(f);
        HRESULT(WINAPI * qi)(void *, const GUID *, void **) = (void *)vt[0];
        ULONG(WINAPI * rel)(void *) = (void *)vt[2];
        hr = qi(f, iid, out);
        if (SUCCEEDED(hr) && *out && !lstrcmpW(p_raw(hs, NULL), L"Windows.UI.Xaml.Window")) {
            xaml_window_factory((IUnknown *)f);
        }
        if (SUCCEEDED(hr) && *out && !lstrcmpW(p_raw(hs, NULL), L"Windows.UI.ApplicationSettings.AccountsSettingsPane")) {
            accounts_pane_factory((IUnknown *)f);
        }
        if (SUCCEEDED(hr) && *out && !lstrcmpW(p_raw(hs, NULL), L"Windows.Internal.UI.ApplicationSettings.WebAccountData")) {
            webaccountdata_factory((IUnknown *)f);
        }
        rel(f);
        if (FAILED(hr)) {
            char gs[48];
            guid_str(iid, gs);
            slog("[act] %ls: factory QI %s -> 0x%08lX", p_raw(hs, NULL), gs, (unsigned long)hr);
        }

        return hr;
    }
    /* only Windows.* classes can live in the host; KxCom says S_OK for e.g. WinUI's CBSPackageDetector,
     which makes WinUI believe it is the inbox (CBS) copy */
    if (wcsncmp(p_raw(hs, NULL), L"Windows.", 8)) {
        slog("[act] %ls: not registered (no factory)", p_raw(hs, NULL));
        return REGDB_E_CLASSNOTREG;
    }
    if (oop_factory(hs, iid, out) == S_OK && *out) {
        return S_OK;
    }
    h = host_get();
    if (h) {
        hr = h(hs, iid, out);
        if (SUCCEEDED(hr) && !*out) {
            hr = REGDB_E_CLASSNOTREG;
        }
        {
            const WCHAR *c = p_raw ? p_raw(hs, NULL) : L"?";
            {
                char gs[48];
                guid_str(iid, gs);
                slog("[act] %ls -> HOST fallback 0x%08lX (iid %s)", c, (unsigned long)hr, gs);
            }
        }
        /* Win7's combase answers E_NOINTERFACE for WinRT classes it does not know; Windows says class-not-registered */
        if (hr == E_NOINTERFACE) {
            hr = REGDB_E_CLASSNOTREG;
        }
        return hr;
    }
    return REGDB_E_CLASSNOTREG;
}
/* CoIncrementMTAUsage: KxCom's returns before its thread has entered the MTA, so C++/WinRT's retry raced it and
   still got CO_E_NOTINITIALIZED. KxCom's call, then a wait until this thread sees the implicit MTA; the cookie stays
   KxCom's, so its CoDecrementMTAUsage still matches. */
__declspec(dllexport) HRESULT WINAPI CoIncrementMTAUsage(void **cookie)
{
    typedef HRESULT(WINAPI * F)(void **);
    static F f;
    HRESULT hr;
    APTTYPE at;
    APTTYPEQUALIFIER aq;
    int i;
    if (!f) {
        f = (F)GetProcAddress(LoadLibraryA("kxcom.dll"), "CoIncrementMTAUsage");
    }
    if (!f) {
        return E_NOTIMPL;
    }
    hr = f(cookie);
    if (FAILED(hr)) {
        return hr;
    }
    for (i = 0; i < 500 && CoGetApartmentType(&at, &aq) == CO_E_NOTINITIALIZED; i++) {
        Sleep(1);
    }
    if (i) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[com] CoIncrementMTAUsage: the MTA was ready after %d ms", i);
        }
    }
    return hr;
}
/* RoActivateInstanceAsUser (Windows 10): activates a class registered "ActivateAsUser" in the context of a Windows.System.User
   (WAM extensions: MicrosoftAccountWAMExtensionForUser). Every process here runs as the one signed-in user, so the class
   is activated as RoActivateInstance does. */
__declspec(dllexport) HRESULT WINAPI RoActivateInstanceAsUser(void *hs, void *user, void **inst)
{
    (void)user;
    slog("[act] RoActivateInstanceAsUser %ls: as the current user", p_raw(hs, NULL));
    return RoActivateInstance(hs, inst);
}
__declspec(dllexport) HRESULT WINAPI RoActivateInstance(void *hs, void **inst)
{
    void *f = NULL;
    HRESULT hr;
    if (!inst) {
        return E_INVALIDARG;
    }
    *inst = NULL;
    hr = get_factory(hs, &f);
    {
        static int trace = -1;
        if (trace < 0) {
            trace = GetEnvironmentVariableA("WXR_LOGACT", NULL, 0) ? 1 : 0;
        }
        if (trace) {
            slog("[rgaf] RoActivateInstance %ls -> factory 0x%08lX", p_raw(hs, NULL), (unsigned long)hr);
        }
    }
    if (SUCCEEDED(hr) && f) {
        void **vt = WXR_VTBL(f);
        HRESULT(WINAPI * act)(void *, void **) = (void *)vt[6];
        ULONG(WINAPI * rel)(void *) = (void *)vt[2];
        hr = act(f, inst);
        rel(f);
        if (SUCCEEDED(hr) && *inst && !lstrcmpW(p_raw(hs, NULL), L"Windows.UI.ViewManagement.UISettings")) {
            uisettings_patch(*inst);
        }
        return hr;
    }
    /* the host (KxCom) says S_OK for classes it does not have, with no instance (App Installer's XmlDocument came
       back NULL): success without an instance = class not registered; logged. */
    {
        static PRoAct h;
        if (!h) {
            HMODULE m = LoadLibraryA("api-ms-win-core-winrt-l1-1-0.dll");
            if (m) {
                h = (PRoAct)GetProcAddress(m, "RoActivateInstance");
            }
        }
        if (h) {
            hr = h(hs, inst);
            if (SUCCEEDED(hr) && !*inst) {
                hr = REGDB_E_CLASSNOTREG;
            }
            if (hr == E_NOINTERFACE) {
                hr = REGDB_E_CLASSNOTREG;
            }
            slog("[act] RoActivateInstance %ls -> HOST fallback 0x%08lX", p_raw(hs, NULL), (unsigned long)hr);
            return hr;
        }
    }
    return REGDB_E_CLASSNOTREG;
}
