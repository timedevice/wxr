/* wxraudio.inc - audio: endpoint helpers, IAudioClient2/3, spatial audio, MMCSS task indexes, pipeline diagnostics.
   ---- Win10 audio endpoint helpers over Win7's MMDevAPI ---- ext-ms-win-audiocore-pal
   (GetDefaultEndpointForCategory & co.) and Win10 mmdevapi's private #23 mmdDevGetMMDeviceFromInterfaceId / #25
   mmdDevGetMMDeviceIdFromInterfaceId do not exist on Win7. Win10 passes device-interface paths around
   (\\?\SWD#MMDEVAPI#{0.0.0.00000000}.{guid}#{e6327cad-...}); the MMDevice endpoint id is the part after "MMDEVAPI#". */
static const GUID CLSID_MMDeviceEnumerator_ = {
        0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID IID_IMMDeviceEnumerator_ = {
        0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static void *mm_enum(void)
{
    typedef HRESULT(WINAPI * F)(REFCLSID, IUnknown *, DWORD, REFIID, void **);
    static F f;
    void *e = NULL;
    if (!f) {
        f = (F)GetProcAddress(LoadLibraryA("ole32.dll"), "CoCreateInstance");
    }
    if (f) {
        f(&CLSID_MMDeviceEnumerator_, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator_, &e);
    }
    return e;
}
static void mm_id_from_iface(const WCHAR *in, WCHAR *out, size_t cap)
{
    const WCHAR *p = in, *q;
    size_t n;
    for (q = in; q && *q; q++) {
        if (!_wcsnicmp(q, L"MMDEVAPI#", 9)) {
            p = q + 9;
            break;
        }
    }
    q = p == in ? p + wcslen(p) : wcschr(p, L'#');
    if (!q) {
        q = p + wcslen(p);
    }
    n = (size_t)(q - p);
    if (n >= cap) {
        n = cap - 1;
    }
    memcpy(out, p, n * 2);
    out[n] = 0;
}
__declspec(dllexport) HRESULT WINAPI mmdDevGetMMDeviceIdFromInterfaceId(LPCWSTR iface, LPWSTR *out)
{
    WCHAR id[512];
    size_t n;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!iface) {
        return E_INVALIDARG;
    }
    mm_id_from_iface(iface, id, 512);
    n = (wcslen(id) + 1) * 2;
    if (!(*out = (LPWSTR)CoTaskMemAlloc(n))) {
        return E_OUTOFMEMORY;
    }
    memcpy(*out, id, n);
    slog("[audio] mmdDevGetMMDeviceIdFromInterfaceId(%ls) -> %ls", iface, id);
    return S_OK;
}
/* IMMDeviceEnumerator (mmdeviceapi.h): 4 GetDefaultAudioEndpoint, 5 GetDevice; IMMDevice: 5 GetId */
WXR_INLINE HRESULT mmdev_enum_GetDefaultAudioEndpoint(void *e, int flow, int role, void **dev)
{
    return WXR_SLOT(e, 4, HRESULT(STDMETHODCALLTYPE *)(void *, int, int, void **))(e, flow, role, dev);
}
WXR_INLINE HRESULT mmdev_enum_GetDevice(void *e, LPCWSTR id, void **dev)
{
    return WXR_SLOT(e, 5, HRESULT(STDMETHODCALLTYPE *)(void *, LPCWSTR, void **))(e, id, dev);
}
WXR_INLINE HRESULT mmdev_GetId(void *dev, LPWSTR *id)
{
    return WXR_SLOT(dev, 5, HRESULT(STDMETHODCALLTYPE *)(void *, LPWSTR *))(dev, id);
}
__declspec(dllexport) HRESULT WINAPI mmdDevGetMMDeviceFromInterfaceId(LPCWSTR iface, void **dev)
{
    WCHAR id[512];
    void *e;
    HRESULT hr;
    if (!dev) {
        return E_POINTER;
    }
    *dev = NULL;
    if (!iface) {
        return E_INVALIDARG;
    }
    mm_id_from_iface(iface, id, 512);
    if (!(e = mm_enum())) {
        return E_FAIL;
    }
    /* IMMDeviceEnumerator::GetDevice */
    hr = mmdev_enum_GetDevice(e, id, dev);
    wxr_Release(e);
    slog("[audio] mmdDevGetMMDeviceFromInterfaceId(%ls) -> 0x%08lX", iface, (unsigned long)hr);
    return hr;
}
/* GetDefaultEndpointForCategory(AUDIO_STREAM_CATEGORY, EDataFlow, WCHAR *buf, SIZE_T *cch): the default endpoint as
   an interface path. Category Communications (3) -> eCommunications, everything else eMultimedia. */
__declspec(dllexport) HRESULT WINAPI GetDefaultEndpointForCategory(int cat, int flow, WCHAR *buf, SIZE_T *cch)
{
    void *e = mm_enum(), *d = NULL;
    LPWSTR id = NULL;
    WCHAR path[600];
    size_t n;
    HRESULT hr;
    if (!cch) {
        return E_POINTER;
    }
    if (!e) {
        return E_FAIL;
    }
    /* GetDefaultAudioEndpoint */
    hr = mmdev_enum_GetDefaultAudioEndpoint(e, flow, cat == 3 ? 2 : 1, &d);
    wxr_Release(e);
    /* IMMDevice::GetId */
    if (SUCCEEDED(hr)) {
        hr = mmdev_GetId(d, &id);
        wxr_Release(d);
    }
    if (FAILED(hr)) {
        slog("[audio] GetDefaultEndpointForCategory(%d, %d) -> 0x%08lX", cat, flow, (unsigned long)hr);
        return hr;
    }
    _snwprintf(path, 600, L"\\\\?\\SWD#MMDEVAPI#%ls#{e6327cad-dcec-4949-ae8a-991e976a79d2}", id);
    CoTaskMemFree(id);
    path[599] = 0;
    n = wcslen(path) + 1;
    if (!buf || *cch < n) {
        *cch = n;
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }
    memcpy(buf, path, n * 2);
    *cch = n;
    slog("[audio] GetDefaultEndpointForCategory(%d, %d) -> %ls", cat, flow, path);
    return S_OK;
}
__declspec(dllexport) BOOL WINAPI IsEndpointDeterminedByCategory(int cat)
{
    (void)cat;
    return FALSE;
}
__declspec(dllexport) HRESULT WINAPI RegisterForCategoryEndpointChangeNotification(int cat, void **cookie)
{
    (void)cat;
    if (cookie) {
        *cookie = (void *)(ULONG_PTR)1;
    }
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI UnregisterForCategoryEndpointChangeNotification(void *cookie)
{
    (void)cookie;
    return S_OK;
}
__declspec(dllexport) BOOL WINAPI IsAudioPlayerSupported(void)
{
    return TRUE;
}
/* patches one vtable slot (process-wide: every object of the class); *orig gets the previous entry */
static void vt_set(void **vt, int slot, void *fn, void **orig)
{
    DWORD old;
    if (VirtualProtect(&vt[slot], sizeof(void *), PAGE_READWRITE, &old)) {
        *orig = vt[slot];
        vt[slot] = fn;
        VirtualProtect(&vt[slot], sizeof(void *), old, &old);
    }
}
/* IAudioClient2/3 over Win7's IAudioClient. Win10 mfcore's audio renderer activates IAudioClient3, which Win7
   answers with E_NOINTERFACE (MF_E_NO_AUDIO_PLAYBACK_DEVICE). Win7's endpoint device vtable gets an Activate that
   wraps an IAudioClient for those two IIDs (this process only). IAudioClient: Initialize, GetBufferSize,
   GetStreamLatency, GetCurrentPadding, IsFormatSupported, GetMixFormat, GetDevicePeriod, Start, Stop, Reset,
   SetEventHandle, GetService; 2: IsOffloadCapable, SetClientProperties, GetBufferSizeLimits; 3:
   GetSharedModeEnginePeriod, GetCurrentSharedModeEnginePeriod, InitializeSharedAudioStream. */
static const GUID IID_IAudioClient_ = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID IID_IAudioClient2_ = {0x726778CD, 0xF60A, 0x4EDA, {0x82, 0xDE, 0xE4, 0x76, 0x10, 0xCD, 0x78, 0xAA}};
static const GUID IID_IAudioClient3_ = {0x7ED4EE07, 0x8E67, 0x4CD4, {0x8C, 0x1A, 0x2B, 0x7A, 0x59, 0x87, 0xAD, 0x42}};
typedef struct AC3 {
    const void *const *vt;
    LONG ref;
    IUnknown *in;
} AC3;
/* IAudioClient (audioclient.h) on the wrapped client: 3 Initialize, 8 GetMixFormat, 9 GetDevicePeriod */
WXR_INLINE HRESULT audioclient_Initialize(void *ac, int mode, DWORD flags, LONGLONG buffer, LONGLONG period,
                                          const void *format, const GUID *session)
{
    return WXR_SLOT(ac, 3,
                    HRESULT(STDMETHODCALLTYPE *)(void *, int, DWORD, LONGLONG, LONGLONG, const void *, const GUID *))(
            ac, mode, flags, buffer, period, format, session);
}
WXR_INLINE HRESULT audioclient_GetMixFormat(void *ac, void *format)
{
    return WXR_SLOT(ac, 8, HRESULT(STDMETHODCALLTYPE *)(void *, void *))(ac, format);
}
WXR_INLINE HRESULT audioclient_GetDevicePeriod(void *ac, LONGLONG *def, LONGLONG *min)
{
    return WXR_SLOT(ac, 9, HRESULT(STDMETHODCALLTYPE *)(void *, LONGLONG *, LONGLONG *))(ac, def, min);
}
static HRESULT STDMETHODCALLTYPE ac_qi(AC3 *a, REFIID iid, void **o)
{
    static const GUID iu = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    if (IsEqualGUID(iid, &iu) || IsEqualGUID(iid, &IID_IAudioClient_) || IsEqualGUID(iid, &IID_IAudioClient2_) ||
        IsEqualGUID(iid, &IID_IAudioClient3_)) {
        *o = a;
        InterlockedIncrement(&a->ref);
        return S_OK;
    }
    {
        HRESULT hr = a->in->lpVtbl->QueryInterface(a->in, iid, o);
        if (FAILED(hr)) {
            char g[48];
            guid_str(iid, g);
            slog("[audio] IAudioClient QI %s -> 0x%08lX", g, (unsigned long)hr);
        }
        return hr;
    }
}
static ULONG STDMETHODCALLTYPE ac_ar(AC3 *a)
{
    return (ULONG)InterlockedIncrement(&a->ref);
}
static ULONG STDMETHODCALLTYPE ac_rl(AC3 *a)
{
    LONG n = InterlockedDecrement(&a->ref);
    if (!n) {
        a->in->lpVtbl->Release(a->in);
        HeapFree(GetProcessHeap(), 0, a);
    }
    return (ULONG)n;
}
static HRESULT STDMETHODCALLTYPE ac_init(AC3 *a, int mode, DWORD flags, LONGLONG buf, LONGLONG per, const void *fmt,
                                         const GUID *sess)
{
    HRESULT hr;
    /* AUTOCONVERTPCM, SRC_DEFAULT_QUALITY: Win8+ */
    DWORD f7 = flags & ~(0x80000000u | 0x08000000u);
    /* RATEADJUST: Win7 hands out IAudioClockAdjustment only then (the renderer asks for it: E_INVALIDARG otherwise) */
    if (mode == 0) {
        f7 |= 0x00100000u;
    }
    hr = audioclient_Initialize(a->in, mode, f7, buf, per, fmt, sess);
    slog("[audio] IAudioClient::Initialize(mode %d, flags 0x%lx -> 0x%lx, buffer %lld, tag 0x%x ch %u rate %lu bits "
         "%u) -> 0x%08lX",
         mode, flags, f7, buf, fmt ? *(const WORD *)fmt : 0, fmt ? *(const WORD *)((const BYTE *)fmt + 2) : 0,
         fmt ? *(const DWORD *)((const BYTE *)fmt + 4) : 0, fmt ? *(const WORD *)((const BYTE *)fmt + 14) : 0,
         (unsigned long)hr);
    return hr;
}
#define AC_FWD(n, slot)                                                                                               \
    static HRESULT STDMETHODCALLTYPE ac_##n(AC3 *a, void *p1, void *p2, void *p3, void *p4)                           \
    {                                                                                                                 \
        HRESULT hr = WXR_SLOT(a->in, slot, HRESULT(STDMETHODCALLTYPE *)(void *, void *, void *, void *, void *))(     \
                a->in, p1, p2, p3, p4);                                                                               \
        if (FAILED(hr) || (slot == 7 && hr == S_FALSE)) {                                                             \
            static LONG k;                                                                                            \
            if (InterlockedIncrement(&k) <= 10) {                                                                     \
                slog("[audio] IAudioClient slot %d -> 0x%08lX", slot, (unsigned long)hr);                             \
                if (slot == 7 && p2) {                                                                                \
                    const BYTE *w = (const BYTE *)p2;                                                                 \
                    slog("[audio]   IsFormatSupported(mode %d, tag 0x%x ch %u rate %lu bits %u)", (int)(INT_PTR)p1,   \
                         *(const WORD *)w, *(const WORD *)(w + 2), *(const DWORD *)(w + 4), *(const WORD *)(w + 14)); \
                }                                                                                                     \
            }                                                                                                         \
        }                                                                                                             \
        return hr;                                                                                                    \
    }
AC_FWD(4, 4)
AC_FWD(5, 5)
AC_FWD(7, 7)
/* IsFormatSupported: in shared mode Win10 refuses anything but PCM / IEEE float (AUDCLNT_E_UNSUPPORTED_FORMAT),
   while Win7 answers a compressed tag such as FLAC with S_FALSE + a closest match. mfcore's renderer then kept FLAC
   as its format and capped the rate at 1x for non-PCM formats. */
static int ac_pcm_like(const BYTE *w)
{
    /* KSDATAFORMAT_SUBTYPE_* tail */
    static const BYTE ks[12] = {0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};
    WORD tag = *(const WORD *)w;
    if (tag == 1 || tag == 3) {
        return 1;
    }
    if (tag == 0xFFFE && *(const WORD *)(w + 16) >= 22) {
        const BYTE *sub = w + 24;
        DWORD d1 = *(const DWORD *)sub;
        return (d1 == 1 || d1 == 3) && !memcmp(sub + 4, ks, 12);
    }
    return 0;
}
static HRESULT STDMETHODCALLTYPE ac_7w(AC3 *a, void *p1, void *p2, void *p3, void *p4)
{
    if ((int)(INT_PTR)p1 == 0 && p2 && !ac_pcm_like((const BYTE *)p2)) {
        static LONG k;
        if (p3) {
            *(void **)p3 = NULL;
        }
        if (InterlockedIncrement(&k) <= 10) {
            slog("[audio] IsFormatSupported(shared, tag 0x%x) -> AUDCLNT_E_UNSUPPORTED_FORMAT (Win10 behaviour)",
                 *(const WORD *)p2);
        }
        return (HRESULT)0x88890008L;
    }
    return ac_7(a, p1, p2, p3, p4);
}
AC_FWD(6, 6)
AC_FWD(8, 8)
AC_FWD(9, 9)
AC_FWD(13, 13)
AC_FWD(14, 14)
#define AC_LOG(n, slot, nm)                                                                                       \
    static HRESULT STDMETHODCALLTYPE ac_##n(AC3 *a, void *p1, void *p2, void *p3, void *p4)                       \
    {                                                                                                             \
        HRESULT hr = WXR_SLOT(a->in, slot, HRESULT(STDMETHODCALLTYPE *)(void *, void *, void *, void *, void *))( \
                a->in, p1, p2, p3, p4);                                                                           \
        {                                                                                                         \
            static LONG k;                                                                                        \
            if (InterlockedIncrement(&k) <= 8)                                                                    \
                slog("[audio] IAudioClient::%s -> 0x%08lX", nm, (unsigned long)hr);                               \
        }                                                                                                         \
        return hr;                                                                                                \
    }
AC_LOG(10, 10, "Start")
AC_LOG(11b, 11, "Stop")
AC_LOG(12b, 12, "Reset")
static HRESULT STDMETHODCALLTYPE ac_offload(AC3 *a, int cat, BOOL *b)
{
    (void)a;
    slog("[audio] IAudioClient2::IsOffloadCapable(cat %d)", cat);
    if (b) {
        *b = FALSE;
    }
    return S_OK;
}
/* AudioClientProperties: cbSize, bIsOffload, eCategory, Options (Win8.1+) */
static HRESULT STDMETHODCALLTYPE ac_props(AC3 *a, const void *p)
{
    (void)a;
    if (p) {
        const DWORD *d = (const DWORD *)p;
        slog("[audio] IAudioClient2::SetClientProperties(cb %lu, offload %lu, cat %lu, opts 0x%lx)", d[0], d[1], d[2],
             d[0] >= 16 ? d[3] : 0);
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ac_limits(AC3 *a, const void *fmt, BOOL ev, LONGLONG *mn, LONGLONG *mx)
{
    LONGLONG def = 0, min = 0;
    HRESULT hr = audioclient_GetDevicePeriod(a->in, &def, &min);
    (void)fmt;
    (void)ev;
    if (SUCCEEDED(hr)) {
        if (mn) {
            *mn = min;
        }
        if (mx) {
            *mx = 20000000;
        }
    }
    /* GetDevicePeriod; max 2 s */
    return hr;
}
static UINT32 ac_frames(AC3 *a, const void *fmt, LONGLONG hns)
{
    DWORD rate = 48000;
    /* WAVEFORMATEX.nSamplesPerSec is the DWORD at offset 4 */
    BYTE *mix = NULL;
    if (fmt) {
        rate = *(const DWORD *)((const BYTE *)fmt + 4);
    } else if (SUCCEEDED(audioclient_GetMixFormat(a->in, &mix)) && mix) {
        rate = *(DWORD *)(mix + 4);
        CoTaskMemFree(mix);
    }
    return (UINT32)(hns * rate / 10000000);
}
static HRESULT STDMETHODCALLTYPE ac_engper(AC3 *a, const void *fmt, UINT32 *def, UINT32 *fund, UINT32 *min, UINT32 *max)
{
    LONGLONG d = 0, m = 0;
    UINT32 f;
    HRESULT hr = audioclient_GetDevicePeriod(a->in, &d, &m);
    slog("[audio] IAudioClient3::GetSharedModeEnginePeriod -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr)) {
        return hr;
    }
    f = ac_frames(a, fmt, d);
    if (def) {
        *def = f;
    }
    if (fund) {
        *fund = f;
    }
    if (min) {
        *min = f;
    }
    if (max) {
        *max = f;
    }
    /* Win7: one fixed engine period */
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ac_curper(AC3 *a, void **fmt, UINT32 *per)
{
    LONGLONG d = 0, m = 0;
    /* GetMixFormat */
    HRESULT hr = audioclient_GetMixFormat(a->in, fmt);
    slog("[audio] IAudioClient3::GetCurrentSharedModeEnginePeriod -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr)) {
        return hr;
    }
    audioclient_GetDevicePeriod(a->in, &d, &m);
    if (per) {
        *per = ac_frames(a, fmt ? *fmt : NULL, d);
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ac_initshared(AC3 *a, DWORD flags, UINT32 per, const void *fmt, const GUID *sess)
{
    slog("[audio] IAudioClient3::InitializeSharedAudioStream(flags 0x%lx, period %u)", flags, per);
    return ac_init(a, 0 /* AUDCLNT_SHAREMODE_SHARED */, flags, 0, 0, fmt, sess);
}
static const void *const g_ac_vt[21] = {(void *)ac_qi,        (void *)ac_ar,     (void *)ac_rl,     (void *)ac_init,
                                        (void *)ac_4,         (void *)ac_5,      (void *)ac_6,      (void *)ac_7w,
                                        (void *)ac_8,         (void *)ac_9,      (void *)ac_10,     (void *)ac_11b,
                                        (void *)ac_12b,       (void *)ac_13,     (void *)ac_14,     (void *)ac_offload,
                                        (void *)ac_props,     (void *)ac_limits, (void *)ac_engper, (void *)ac_curper,
                                        (void *)ac_initshared};
/* ISpatialAudioClient stand-in. Win10 mfcore's audio renderer activates ISpatialAudioClient next to IAudioClient
   when it rebuilds its device (e.g. on a rate change) and treats a failure as fatal. On Win10 that always succeeds;
   without Windows Sonic the client has no spatial stream. This one says exactly that: no formats, no objects, stream
   not available. */
static const GUID IID_ISpatialAudioClient_ = {
        0xBBF8E066, 0xAAAA, 0x49BE, {0x9A, 0x4D, 0xFD, 0x2A, 0x85, 0x8E, 0xA2, 0x7F}};
static const GUID IID_IAudioFormatEnumerator_ = {
        0xDCDAA858, 0x895A, 0x4A22, {0xA5, 0xEB, 0x67, 0xBD, 0xA5, 0x06, 0x09, 0x6D}};
#define SPTL_E_STREAM_NOT_AVAILABLE ((HRESULT)0x88890107L)
#define SPTL_E_UNSUPPORTED_FORMAT   ((HRESULT)0x88890008L) /* AUDCLNT_E_UNSUPPORTED_FORMAT */
typedef struct SpObj {
    const void *const *vt;
    LONG ref;
} SpObj;
static HRESULT STDMETHODCALLTYPE spa_qi_any(SpObj *s, REFIID iid, const GUID *own, void **o)
{
    static const GUID iu = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    if (!o) {
        return E_POINTER;
    }
    if (IsEqualGUID(iid, &iu) || IsEqualGUID(iid, own)) {
        *o = s;
        InterlockedIncrement(&s->ref);
        return S_OK;
    }
    {
        char g[48];
        guid_str(iid, g);
        slog("[audio] spatial stand-in QI %s refused", g);
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE spa_ar(SpObj *s)
{
    return (ULONG)InterlockedIncrement(&s->ref);
}
static ULONG STDMETHODCALLTYPE spa_rl(SpObj *s)
{
    LONG n = InterlockedDecrement(&s->ref);
    if (!n) {
        HeapFree(GetProcessHeap(), 0, s);
    }
    return (ULONG)n;
}
static HRESULT STDMETHODCALLTYPE spe_qi(SpObj *s, REFIID iid, void **o)
{
    return spa_qi_any(s, iid, &IID_IAudioFormatEnumerator_, o);
}
static HRESULT STDMETHODCALLTYPE spe_count(SpObj *s, UINT32 *n)
{
    (void)s;
    slog("[audio] spatial stand-in: formats GetCount -> 0");
    if (!n) {
        return E_POINTER;
    }
    *n = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE spe_get(SpObj *s, UINT32 i, void **f)
{
    (void)s;
    slog("[audio] spatial stand-in: GetFormat(%u) -> E_INVALIDARG", i);
    if (f) {
        *f = NULL;
    }
    return E_INVALIDARG;
}
static const void *const g_spe_vt[5] = {(void *)spe_qi, (void *)spa_ar, (void *)spa_rl, (void *)spe_count,
                                        (void *)spe_get};
static SpObj *spa_new(const void *const *vt)
{
    SpObj *s = (SpObj *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *s);
    if (s) {
        s->vt = vt;
        s->ref = 1;
    }
    return s;
}
static HRESULT STDMETHODCALLTYPE spc_qi(SpObj *s, REFIID iid, void **o)
{
    return spa_qi_any(s, iid, &IID_ISpatialAudioClient_, o);
}
static HRESULT STDMETHODCALLTYPE spc_pos(SpObj *s, int type, float *x, float *y, float *z)
{
    (void)s;
    slog("[audio] spatial stand-in: GetStaticObjectPosition(%d) -> not available", type);
    if (x) {
        *x = 0;
    }
    if (y) {
        *y = 0;
    }
    if (z) {
        *z = 0;
    }
    return SPTL_E_STREAM_NOT_AVAILABLE;
}
static HRESULT STDMETHODCALLTYPE spc_mask(SpObj *s, DWORD *m)
{
    (void)s;
    slog("[audio] spatial stand-in: GetNativeStaticObjectTypeMask -> 0");
    if (!m) {
        return E_POINTER;
    }
    *m = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE spc_maxdyn(SpObj *s, UINT32 *n)
{
    (void)s;
    slog("[audio] spatial stand-in: GetMaxDynamicObjectCount -> 0");
    if (!n) {
        return E_POINTER;
    }
    *n = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE spc_enum(SpObj *s, void **e)
{
    (void)s;
    slog("[audio] spatial stand-in: GetSupportedAudioObjectFormatEnumerator -> empty");
    if (!e) {
        return E_POINTER;
    }
    *e = spa_new(g_spe_vt);
    return *e ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE spc_maxfr(SpObj *s, const void *f, UINT32 *n)
{
    (void)s;
    (void)f;
    slog("[audio] spatial stand-in: GetMaxFrameCount -> unsupported");
    if (n) {
        *n = 0;
    }
    return SPTL_E_UNSUPPORTED_FORMAT;
}
static HRESULT STDMETHODCALLTYPE spc_fmtok(SpObj *s, const void *f)
{
    (void)s;
    (void)f;
    slog("[audio] spatial stand-in: IsAudioObjectFormatSupported -> unsupported");
    return SPTL_E_UNSUPPORTED_FORMAT;
}
static HRESULT STDMETHODCALLTYPE spc_avail(SpObj *s, REFIID id, const void *aux)
{
    char g[48];
    (void)s;
    (void)aux;
    guid_str(id, g);
    slog("[audio] spatial stand-in: IsSpatialAudioStreamAvailable(%s) -> not available", g);
    return SPTL_E_STREAM_NOT_AVAILABLE;
}
static HRESULT STDMETHODCALLTYPE spc_act(SpObj *s, const void *p, REFIID id, void **o)
{
    char g[48];
    (void)s;
    (void)p;
    guid_str(id, g);
    slog("[audio] spatial stand-in: ActivateSpatialAudioStream(%s) -> not available", g);
    if (o) {
        *o = NULL;
    }
    return SPTL_E_STREAM_NOT_AVAILABLE;
}
static const void *const g_spc_vt[11] = {(void *)spc_qi,    (void *)spa_ar,     (void *)spa_rl,   (void *)spc_pos,
                                         (void *)spc_mask,  (void *)spc_maxdyn, (void *)spc_enum, (void *)spc_maxfr,
                                         (void *)spc_fmtok, (void *)spc_avail,  (void *)spc_act};
typedef HRESULT(STDMETHODCALLTYPE *PMMACT)(void *, REFIID, DWORD, void *, void **);
static PMMACT g_mm_activate;
static HRESULT STDMETHODCALLTYPE mmdev_activate(void *dev, REFIID iid, DWORD ctx, void *params, void **out)
{
    HRESULT hr;
    IUnknown *ac = NULL;
    AC3 *w;
    if (!IsEqualGUID(iid, &IID_IAudioClient2_) && !IsEqualGUID(iid, &IID_IAudioClient3_)) {
        char g[48];
        hr = g_mm_activate(dev, iid, ctx, params, out);
        guid_str(iid, g);
        slog("[audio] IMMDevice::Activate(%s, ctx 0x%lx, params %p) -> 0x%08lX", g, ctx, params, (unsigned long)hr);
        if (hr == E_NOINTERFACE && out && IsEqualGUID(iid, &IID_ISpatialAudioClient_) &&
            (*out = spa_new(g_spc_vt)) != NULL) {
            slog("[audio]   -> ISpatialAudioClient stand-in (no spatial stream)");
            return S_OK;
        }
        return hr;
    }
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (FAILED(hr = g_mm_activate(dev, &IID_IAudioClient_, ctx, params, (void **)&ac))) {
        return hr;
    }
    if (!(w = (AC3 *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *w))) {
        ac->lpVtbl->Release(ac);
        return E_OUTOFMEMORY;
    }
    w->vt = g_ac_vt;
    w->ref = 1;
    w->in = ac;
    *out = w;
    slog("[audio] IMMDevice::Activate(IAudioClient%d) -> Win7 IAudioClient, wrapped",
         IsEqualGUID(iid, &IID_IAudioClient3_) ? 3 : 2);
    return S_OK;
}
/* Win10's endpoints also answer a private IMMDevice extension {C537EE8D-5574-454A-9354-AAA4E421D31E}; Win10
   Windows.Media.Devices (MediaDevice.GetDefaultAudioRenderId/CaptureId, and its device watcher) asks for it and calls
   slot 12 for the endpoint's device interface path (CoTaskMem string). Win7's have none: E_NOINTERFACE there made
   GetDefaultAudioRenderId fail, which is FMOD's "failed to get number of drivers" (Unity games, Minecraft). A tear-off:
   slots 3-6 are the endpoint's IMMDevice methods, 12 the path as Win10 builds it, the rest E_NOTIMPL. */
static const GUID IID_MMDevicePriv_ = {0xC537EE8D, 0x5574, 0x454A, {0x93, 0x54, 0xAA, 0xA4, 0xE4, 0x21, 0xD3, 0x1E}};
static const GUID IID_IMMEndpoint_ = {0x1BE09788, 0x6894, 0x4089, {0x85, 0x86, 0x9A, 0x2A, 0x6C, 0x26, 0x5A, 0xC5}};
typedef struct {
    const void *const *vt;
    volatile LONG ref;
    void *dev;
} MmPriv;
static HRESULT STDMETHODCALLTYPE mmp_qi(MmPriv *p, REFIID iid, void **o)
{
    if (o && (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_MMDevicePriv_))) {
        InterlockedIncrement(&p->ref);
        *o = p;
        return S_OK;
    }
    return wxr_QueryInterface(p->dev, iid, o);
}
static ULONG STDMETHODCALLTYPE mmp_ar(MmPriv *p)
{
    return (ULONG)InterlockedIncrement(&p->ref);
}
static ULONG STDMETHODCALLTYPE mmp_rl(MmPriv *p)
{
    LONG n = InterlockedDecrement(&p->ref);
    if (!n) {
        wxr_Release(p->dev);
        HeapFree(GetProcessHeap(), 0, p);
    }
    return (ULONG)n;
}
static HRESULT STDMETHODCALLTYPE mmp_activate(MmPriv *p, REFIID iid, DWORD ctx, void *params, void **out)
{
    return WXR_SLOT(p->dev, 3, PMMACT)(p->dev, iid, ctx, params, out);
}
static HRESULT STDMETHODCALLTYPE mmp_openps(MmPriv *p, DWORD mode, void **ps)
{
    return WXR_SLOT(p->dev, 4, HRESULT(STDMETHODCALLTYPE *)(void *, DWORD, void **))(p->dev, mode, ps);
}
static HRESULT STDMETHODCALLTYPE mmp_getid(MmPriv *p, LPWSTR *id)
{
    return mmdev_GetId(p->dev, id);
}
static HRESULT STDMETHODCALLTYPE mmp_getstate(MmPriv *p, DWORD *st)
{
    return WXR_SLOT(p->dev, 6, HRESULT(STDMETHODCALLTYPE *)(void *, DWORD *))(p->dev, st);
}
static HRESULT STDMETHODCALLTYPE mmp_path(MmPriv *p, LPWSTR *out)
{
    LPWSTR id = NULL;
    void *ep = NULL;
    int flow = 0;
    size_t n;
    HRESULT hr;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (FAILED(hr = mmdev_GetId(p->dev, &id)) || !id) {
        return FAILED(hr) ? hr : E_FAIL;
    }
    /* IMMEndpoint::GetDataFlow (3) */
    if (SUCCEEDED(wxr_QueryInterface(p->dev, &IID_IMMEndpoint_, &ep)) && ep) {
        WXR_SLOT(ep, 3, HRESULT(STDMETHODCALLTYPE *)(void *, int *))(ep, &flow);
        wxr_Release(ep);
    }
    n = wcslen(id) + 80;
    if ((*out = (LPWSTR)CoTaskMemAlloc(n * sizeof(WCHAR))) != NULL) {
        _snwprintf(*out, n, L"\\\\?\\SWD#MMDEVAPI#%ls#%ls", id,
                   flow == 1 ? L"{2eef81be-33fa-4800-9670-1cd474972c3f}" : L"{e6327cad-dcec-4949-ae8a-991e976a79d2}");
        (*out)[n - 1] = 0;
    }
    CoTaskMemFree(id);
    return *out ? S_OK : E_OUTOFMEMORY;
}
static HRESULT STDMETHODCALLTYPE mmp_notimpl(MmPriv *p)
{
    (void)p;
    return E_NOTIMPL;
}
static const void *const g_mmp_vt[20] = {
        (void *)mmp_qi,       (void *)mmp_ar,      (void *)mmp_rl,      (void *)mmp_activate, (void *)mmp_openps,
        (void *)mmp_getid,    (void *)mmp_getstate, (void *)mmp_notimpl, (void *)mmp_notimpl, (void *)mmp_notimpl,
        (void *)mmp_notimpl,  (void *)mmp_notimpl, (void *)mmp_path,    (void *)mmp_notimpl,  (void *)mmp_notimpl,
        (void *)mmp_notimpl,  (void *)mmp_notimpl, (void *)mmp_notimpl, (void *)mmp_notimpl,  (void *)mmp_notimpl};
typedef HRESULT(STDMETHODCALLTYPE *PMMQI)(void *, REFIID, void **);
static PMMQI g_mm_qi;
static HRESULT STDMETHODCALLTYPE mmdev_qi(void *dev, REFIID iid, void **out)
{
    HRESULT hr = g_mm_qi(dev, iid, out);
    MmPriv *p;
    if (hr != E_NOINTERFACE || !out || !IsEqualGUID(iid, &IID_MMDevicePriv_)) {
        return hr;
    }
    if (!(p = (MmPriv *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *p))) {
        return E_OUTOFMEMORY;
    }
    p->vt = g_mmp_vt;
    p->ref = 1;
    p->dev = dev;
    wxr_AddRef(dev);
    *out = p;
    return S_OK;
}
static void mmdev_patch(void)
{
    static LONG done;
    void *e, *d = NULL;
    void **vt;
    DWORD old;
    if (InterlockedExchange(&done, 1) || !(e = mm_enum())) {
        return;
    }
    /* default render endpoint: all of Win7's endpoints share its vtable */
    if (SUCCEEDED(mmdev_enum_GetDefaultAudioEndpoint(e, 0, 1, &d)) && d) {
        vt = WXR_VTBL(d);
        if (VirtualProtect(vt, 4 * sizeof(void *), PAGE_READWRITE, &old)) {
            g_mm_qi = (PMMQI)vt[0];
            vt[0] = (void *)mmdev_qi;
            g_mm_activate = (PMMACT)vt[3];
            vt[3] = (void *)mmdev_activate;
            VirtualProtect(vt, 4 * sizeof(void *), old, &old);
            slog("[audio] Win7 endpoint device vtable patched: IAudioClient2/3 wrapped, Win10 device-path extension");
        }
        wxr_Release(d);
    }
    wxr_Release(e);
}
/* an MMDeviceEnumerator was created (CoCreateInstance): Win10 code may ask its endpoints for Win10 interfaces */
static void mmdev_patch_(void)
{
    mmdev_patch();
}
/* ---- ActivateAudioInterfaceAsync (mmdevapi #17, Win8+) ----
   How UWP code (FMOD in Unity and in Minecraft) opens WASAPI. Win7's mmdevapi has no such export; the loader used to
   bind it to a stub that returned S_OK and never called back, so the app saw no audio device. Done here over Win7's
   IMMDevice::Activate (through mmdev_patch, which gives IAudioClient2/3), on an MTA worker thread, then the app's
   IActivateAudioInterfaceCompletionHandler::ActivateCompleted (slot 3) is called there, as Win10 does.
   The path is a device interface path (\\?\SWD#MMDEVAPI#{id}#{class}), an MMDevice id, or DEVINTERFACE_AUDIO_RENDER /
   _CAPTURE as a GUID string, which means the default device of that flow.
   IActivateAudioInterfaceAsyncOperation: 3 GetActivateResult(HRESULT *, IUnknown **). */
static const GUID IID_IActivateAudioOp_ = {0x72A22D78, 0xCDE4, 0x431D, {0xB8, 0xCC, 0x84, 0x3A, 0x71, 0x19, 0x9B, 0x6D}};
static const GUID IID_AaAgile_ = {0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}};
typedef struct {
    const void *const *vt;
    volatile LONG ref;
    WCHAR *path;
    GUID iid;
    PROPVARIANT params;
    int has_params;
    IUnknown *handler;
    volatile LONG done;
    HRESULT hr;
    IUnknown *result;
} AaOp;
static ULONG STDMETHODCALLTYPE aao_ar(AaOp *o)
{
    return (ULONG)InterlockedIncrement(&o->ref);
}
static ULONG STDMETHODCALLTYPE aao_rl(AaOp *o)
{
    LONG n = InterlockedDecrement(&o->ref);
    if (!n) {
        if (o->result) {
            o->result->lpVtbl->Release(o->result);
        }
        if (o->handler) {
            o->handler->lpVtbl->Release(o->handler);
        }
        if (o->has_params) {
            PropVariantClear(&o->params);
        }
        HeapFree(GetProcessHeap(), 0, o->path);
        HeapFree(GetProcessHeap(), 0, o);
    }
    return (ULONG)n;
}
static HRESULT STDMETHODCALLTYPE aao_qi(AaOp *o, REFIID iid, void **out)
{
    if (!out) {
        return E_POINTER;
    }
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IActivateAudioOp_) ||
        IsEqualGUID(iid, &IID_AaAgile_)) {
        aao_ar(o);
        *out = o;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE aao_result(AaOp *o, HRESULT *hr, IUnknown **itf)
{
    if (!hr || !itf) {
        return E_POINTER;
    }
    *itf = NULL;
    if (!o->done) {
        return (HRESULT)0x8000000EL; /* E_ILLEGAL_METHOD_CALL */
    }
    *hr = o->hr;
    if (SUCCEEDED(o->hr) && o->result) {
        o->result->lpVtbl->AddRef(o->result);
        *itf = o->result;
    }
    return S_OK;
}
static const void *const g_aao_vt[4] = {(void *)aao_qi, (void *)aao_ar, (void *)aao_rl, (void *)aao_result};
static DWORD WINAPI aao_run(void *p)
{
    AaOp *o = (AaOp *)p;
    HRESULT ci = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    void *e = NULL, *dev = NULL;
    HRESULT hr;
    char g[48];
    const WCHAR *path = o->path;
    mmdev_patch();
    if (!(e = mm_enum())) {
        hr = E_FAIL;
    } else if (!_wcsicmp(path, L"{E6327CAD-DCEC-4949-AE8A-991E976A79D2}")) {
        hr = mmdev_enum_GetDefaultAudioEndpoint(e, 0 /* eRender */, 0 /* eConsole */, &dev);
    } else if (!_wcsicmp(path, L"{2EEF81BE-33FA-4800-9670-1CD474972C3F}")) {
        hr = mmdev_enum_GetDefaultAudioEndpoint(e, 1 /* eCapture */, 0, &dev);
    } else {
        WCHAR id[512];
        mm_id_from_iface(path, id, 512);
        hr = mmdev_enum_GetDevice(e, id, &dev);
    }
    if (e) {
        wxr_Release(e);
    }
    if (SUCCEEDED(hr) && dev) {
        /* IMMDevice::Activate (slot 3) */
        hr = WXR_SLOT(dev, 3, HRESULT(STDMETHODCALLTYPE *)(void *, REFIID, DWORD, void *, void **))(
                dev, &o->iid, CLSCTX_ALL, o->has_params ? &o->params : NULL, (void **)&o->result);
        wxr_Release(dev);
    } else if (SUCCEEDED(hr)) {
        hr = E_FAIL;
    }
    o->hr = hr;
    guid_str(&o->iid, g);
    slog("[audio] ActivateAudioInterfaceAsync(%ls, %s) -> 0x%08lX", path, g, (unsigned long)hr);
    InterlockedExchange(&o->done, 1);
    /* IActivateAudioInterfaceCompletionHandler::ActivateCompleted */
    WXR_SLOT(o->handler, 3, HRESULT(STDMETHODCALLTYPE *)(void *, void *))(o->handler, o);
    aao_rl(o);
    if (SUCCEEDED(ci)) {
        CoUninitialize();
    }
    return 0;
}
__declspec(dllexport) HRESULT WINAPI ActivateAudioInterfaceAsync(LPCWSTR path, REFIID iid, PROPVARIANT *params,
                                                                 IUnknown *handler, void **op)
{
    AaOp *o;
    size_t n;
    if (!op) {
        return E_POINTER;
    }
    *op = NULL;
    if (!path || !iid || !handler) {
        return E_INVALIDARG;
    }
    if (!(o = (AaOp *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *o))) {
        return E_OUTOFMEMORY;
    }
    n = (wcslen(path) + 1) * sizeof(WCHAR);
    if (!(o->path = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, n))) {
        HeapFree(GetProcessHeap(), 0, o);
        return E_OUTOFMEMORY;
    }
    memcpy(o->path, path, n);
    o->vt = g_aao_vt;
    o->ref = 2; /* the caller's and the worker's */
    o->iid = *iid;
    if (params && SUCCEEDED(PropVariantCopy(&o->params, params))) {
        o->has_params = 1;
    }
    handler->lpVtbl->AddRef(handler);
    o->handler = handler;
    if (!QueueUserWorkItem(aao_run, o, WT_EXECUTEDEFAULT)) {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        aao_rl(o);
        aao_rl(o);
        return hr;
    }
    *op = o;
    return S_OK;
}
/* AvCreateTaskIndex (avrt, Win8+): rtworkq's MMCSS work queues ((task name, 0, &index) -> handle checked for NULL
   only). A token handle and index 0; the threads still register with Win7's AvSetMmThreadCharacteristicsW. The task
   handle is an auto-reset event: rtworkq's MMCSS workers idle in AvTaskIndexYield(handle, index, timeout ms) and are
   woken by AvTaskIndexYieldCancel(handle) when work arrives. */
__declspec(dllexport) HANDLE WINAPI AvCreateTaskIndex(LPCWSTR task, DWORD reserved, LPDWORD index)
{
    HANDLE e = CreateEventW(NULL, FALSE, FALSE, NULL);
    (void)reserved;
    if (index) {
        *index = 0;
    }
    slog("[audio] AvCreateTaskIndex(%ls) -> %p", task ? task : L"(null)", e);
    return e;
}
/* On Win10 the audio engine wakes the task index every engine period, and the audio renderer's pump runs on those
   wakes. Win7's engine knows no task indexes: a 10 ms period is emulated. */
__declspec(dllexport) BOOL WINAPI AvTaskIndexYield(HANDLE h, DWORD index, DWORD timeout)
{
    DWORD w = 10 < timeout ? 10 : timeout;
    (void)index;
    if (h) {
        WaitForSingleObject(h, w);
    }
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI AvTaskIndexYieldCancel(HANDLE h)
{
    if (h) {
        SetEvent(h);
    }
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI AvSetMultimediaMode(HANDLE h, BOOL on)
{
    (void)h;
    (void)on;
    return TRUE;
}
/* STATUS_SUCCESS: a priority hint */
__declspec(dllexport) LONG WINAPI TpSetPoolThreadBasePriority(void *pool, ULONG prio)
{
    (void)pool;
    (void)prio;
    return 0;
}
