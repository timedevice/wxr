/* wxruser.inc - user32 private / band APIs: a CoreWindow becomes an ordinary top-level window. Included by wxrsys.c. */
/* ---- user32 private / band APIs: CoreWindow becomes an ordinary top-level window ---- */
static void notify_dcomp_window(HWND h)
{
    HMODULE mods[512];
    DWORD need = 0, i;
    typedef void(WINAPI * PSet)(HWND);
    PSet f = NULL;
    {
        typedef BOOL(WINAPI * PEnum)(HANDLE, HMODULE *, DWORD, DWORD *);
        PEnum en = (PEnum)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32EnumProcessModules");
        if (!en || !en(GetCurrentProcess(), mods, sizeof mods, &need)) {
            return;
        }
    }
    for (i = 0; i < need / sizeof(HMODULE) && !f; i++) {
        f = (PSet)GetProcAddress(mods[i], "WxrDcomp_SetTargetWindow");
    }
    if (f) {
        slog("[win] WxrDcomp_SetTargetWindow(%p)", (void *)h);
        f(h);
    } else {
        slog("[win] dcomp target hook not found");
    }
}
/* CreateFileMappingW / OpenFileMappingW (forced, exported through wxrsys.def): a NAMED section in Global\ needs
   SeCreateGlobalPrivilege (services/admins). On Win10 a service creates those first and apps only open them; on WXR that
   service does not run, so the app's own create fails with ERROR_ACCESS_DENIED (GDK: xgameruntime gamewnf\sharedmem.cpp
   creates Global\GameWnf_Memory[_<guid>] when GamingServices has not, -> InitializeApiImplEx2 E_ACCESSDENIED).
   Fallback: create it in Local\ (shared by every process of the session); opens of Global\X that find nothing try Local\X. */
static const WCHAR *fm_local(const WCHAR *n, WCHAR *buf, int cap)
{
    if (!n || _wcsnicmp(n, L"Global\\", 7) || lstrlenW(n) + 1 > cap) {
        return NULL;
    }
    lstrcpyW(buf, L"Local\\");
    lstrcatW(buf, n + 7);
    return buf;
}
HANDLE WINAPI WxrCreateFileMappingW(HANDLE f, SECURITY_ATTRIBUTES *sa, DWORD prot, DWORD hi, DWORD lo,
                                    const WCHAR *name)
{
    HANDLE h = CreateFileMappingW(f, sa, prot, hi, lo, name);
    WCHAR b[MAX_PATH];
    const WCHAR *l;
    DWORD e;
    if (h || GetLastError() != ERROR_ACCESS_DENIED || !(l = fm_local(name, b, MAX_PATH))) {
        return h;
    }
    h = CreateFileMappingW(f, sa, prot, hi, lo, l);
    e = GetLastError();
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 10) {
            slog("[sec] CreateFileMappingW(%ls): Global\\ denied -> %ls %s (%lu)", name, l, h ? "ok" : "FAILED",
                 (unsigned long)e);
        }
    }
    SetLastError(e);
    return h;
}
HANDLE WINAPI WxrOpenFileMappingW(DWORD acc, BOOL inh, const WCHAR *name)
{
    HANDLE h = OpenFileMappingW(acc, inh, name);
    WCHAR b[MAX_PATH];
    const WCHAR *l;
    DWORD e;
    if (h || GetLastError() != ERROR_FILE_NOT_FOUND || !(l = fm_local(name, b, MAX_PATH))) {
        return h;
    }
    h = OpenFileMappingW(acc, inh, l);
    e = GetLastError();
    if (h) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 10) {
            slog("[sec] OpenFileMappingW(%ls) -> %ls", name, l);
        }
    }
    SetLastError(h ? 0 : e);
    return h;
}
/* RegOpenKeyExW (forced for WXR modules): machine-wide keys Win10 installers would write (HKLM, admin) that WXR provides per user
   instead: an HKLM\<path> that does not exist is opened as HKCU\Software\WXR\Machine\<path> when that exists. Only lookups that failed
   with "not found" are redirected, so a real HKLM key always wins. Bedrock reads HKLM\SOFTWARE\Microsoft\GameInput RedistDir (set by
   GameInputRedist.msi on Win10) to find GameInputRedist.dll. */
LONG WINAPI WxrRegOpenKeyExW(HKEY root, LPCWSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    LONG r = RegOpenKeyExW(root, sub, opt, sam, out);
    WCHAR p[512];
    if (r != ERROR_FILE_NOT_FOUND || root != HKEY_LOCAL_MACHINE || !sub || !*sub || lstrlenW(sub) > 470) {
        return r;
    }
    lstrcpyW(p, L"Software\\WXR\\Machine\\");
    lstrcatW(p, sub);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, p, 0, sam & ~(KEY_WOW64_32KEY | KEY_WOW64_64KEY), out) != ERROR_SUCCESS) {
        return r;
    }
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 20) {
            slog("[reg] HKLM\\%ls -> HKCU\\%ls (WXR machine overlay)", sub, p);
        }
    }
    return ERROR_SUCCESS;
}

/* CreateWindowExW (forced, exported as "CreateWindowExW" through wxrsys.def): Win7 fails WS_EX_NOREDIRECTIONBITMAP (Win8+) with
   ERROR_INVALID_PARAMETER. WinUI 3 creates its input-site and content windows with it (Microsoft.UI.Input InputSiteHwndWinRT::CreateHwnd). */
static void in_install(const char *who);
HWND WINAPI WxrCreateWindowExW(DWORD ex, const WCHAR *cls, const WCHAR *name, DWORD style, int x, int y, int w, int h,
                               HWND parent, HMENU menu, HINSTANCE inst, void *param)
{
    if (ex & 0x00200000u) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 10) {
            slog("[win] CreateWindowExW(class %S): WS_EX_NOREDIRECTIONBITMAP dropped (Win8+)",
                 ((ULONG_PTR)cls > 0xffff && cls) ? cls : L"<atom>");
        }
        ex &= ~0x00200000u;
    }
    /* layered CHILD windows are Win8+ too (WinUI 3 InputNonClientPointerSourceWinRT::CreateTransparentChildWindow: a transparent
     overlay for caption hit-testing). Without WS_EX_LAYERED it is an ordinary child window: KNOWN GAP - it is not see-through. */
    if ((ex & WS_EX_LAYERED) && (style & WS_CHILD)) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 10) {
            slog("[win] CreateWindowExW(class %S): WS_EX_LAYERED dropped on a child window (Win8+)",
                 ((ULONG_PTR)cls > 0xffff && cls) ? cls : L"<atom>");
        }
        ex &= ~(DWORD)WS_EX_LAYERED;
    }
    /* WinUI 3 pointer input (wxrinput.inc) */
    if ((ULONG_PTR)cls > 0xffff && cls && !lstrcmpW(cls, L"InputSiteWindowClass")) {
        in_install("InputSite");
    }
    return CreateWindowExW(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
}
/* SetLayeredWindowAttributes (forced): the child windows that lost WS_EX_LAYERED above (Win7) - WinUI 3's caption-controls window
   (Windowing.Core CTitleBar::CreateCaptionControlsWindow fail-fasts when this fails). Accepted without effect for non-layered children. */
__declspec(dllexport) BOOL WINAPI WxrSetLayeredWindowAttributes(HWND h, COLORREF key, BYTE alpha, DWORD flags)
{
    if (!(GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_LAYERED) && (GetWindowLongW(h, GWL_STYLE) & WS_CHILD)) {
        return TRUE;
    }
    return SetLayeredWindowAttributes(h, key, alpha, flags);
}
static HWND g_corewnd;
static HWND g_lastwnd_created;

/* shcore's current-window tracker is host-side on Win10: it watches top-level windows and
   tells XAML when the CoreWindow changes. Win7 has no such tracker, so the API-set shims
   need to retain the callbacks and replay the event when our CoreWindow is created.

   The ABI below is from the 10.0.19041.3636 kernelbase/shcore implementation:
     RegisterWindowMonitorChangeListener(HWND, IWindowMonitorChangeListener *, UINT64 *);
     RegisterCurrentWindowChangeListener(ICurrentWindowChangeListener *, UINT64 *);
     UnregisterWindowMonitorChangeListener(HWND, UINT64);
     UnregisterCurrentWindowChangeListener(UINT64);
     GetCurrentWindow(HWND *);
   Both listener interfaces are COM-like and CurrentWindowChanged/WindowMoved is slot 3
   (IUnknown takes slots 0..2). */
typedef struct WxrWindowListener_ {
    void *obj;
    HWND hwnd;
    UINT64 cookie;
} WxrWindowListener;
static WxrWindowListener g_current_window_listeners[8];
static WxrWindowListener g_window_monitor_listeners[8];
static volatile LONG g_window_listener_cookie = 0x57585200;
static volatile LONG g_window_listener_ready;
static HWND g_window_listener_pending;

static void wxr_log_pointer_module(const char *label, void *p)
{
    HMODULE hm = NULL;
    WCHAR path[MAX_PATH] = L"";
    if (p &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)p, &hm) &&
        hm) {
        GetModuleFileNameW(hm, path, MAX_PATH);
    }
    slog("[win] %s=%p module=%ls rva=0x%llx", label, p, path[0] ? path : L"<unknown>",
         (unsigned long long)(p && hm ? (BYTE *)p - (BYTE *)hm : 0));
}
static void wxr_listener_addref(void *o)
{
    if (o) {
        ((ULONG(STDMETHODCALLTYPE *)(void *))(*(void ***)o)[1])(o);
    }
}
static void wxr_listener_release(void *o)
{
    if (o) {
        ((ULONG(STDMETHODCALLTYPE *)(void *))(*(void ***)o)[2])(o);
    }
}
static HRESULT wxr_listener_current_changed(void *o)
{
    if (!o) {
        return E_INVALIDARG;
    }
    return ((HRESULT(STDMETHODCALLTYPE *)(void *))(*(void ***)o)[3])(o);
}
static HRESULT wxr_listener_window_moved(void *o, HWND h)
{
    if (!o) {
        return E_INVALIDARG;
    }
    return ((HRESULT(STDMETHODCALLTYPE *)(void *, HWND))(*(void ***)o)[3])(o, h);
}
static int wxr_listener_slot(WxrWindowListener *slots, int n, void *o)
{
    int i, free_ = -1;
    for (i = 0; i < n; i++) {
        if (slots[i].obj == o) {
            return i;
        }
        if (!slots[i].obj && free_ < 0) {
            free_ = i;
        }
    }
    return free_;
}
static void wxr_pending_current_window(HWND h)
{
    if (h) {
        InterlockedExchangePointer((void *volatile *)&g_window_listener_pending, h);
    }
}
/* Run from CoMsgWaitInProcessEvents, after CreateWindowInBandEx has returned and XAML is
   ready to handle a window tracker callback. */
static void wxr_listener_poll(void)
{
    HWND h;
    int i;
    if (!InterlockedExchange(&g_window_listener_ready, 0)) {
        return;
    }
    h = (HWND)InterlockedExchangePointer((void *volatile *)&g_window_listener_pending, NULL);
    if (h && !IsWindow(h)) {
        h = g_corewnd && IsWindow(g_corewnd) ? g_corewnd : NULL;
    }
    if (!h) {
        return;
    }
    for (i = 0; i < (int)(sizeof g_window_monitor_listeners / sizeof g_window_monitor_listeners[0]); i++) {
        void *o = g_window_monitor_listeners[i].obj;
        if (!o) {
            continue;
        }
        wxr_listener_addref(o);
        {
            HRESULT hr = wxr_listener_window_moved(o, h);
            slog("[win] WindowMonitorChangeListener(%p, hwnd=%p) -> 0x%08lX", o, (void *)h, (unsigned long)hr);
        }
        wxr_listener_release(o);
    }
    for (i = 0; i < (int)(sizeof g_current_window_listeners / sizeof g_current_window_listeners[0]); i++) {
        void *o = g_current_window_listeners[i].obj;
        if (!o) {
            continue;
        }
        wxr_listener_addref(o);
        {
            HRESULT hr = wxr_listener_current_changed(o);
            slog("[win] CurrentWindowChangeListener(%p, hwnd=%p) -> 0x%08lX", o, (void *)h, (unsigned long)hr);
        }
        wxr_listener_release(o);
    }
}
__declspec(dllexport) HRESULT WINAPI UpdateScalingInfoCache(void)
{
    slog("[dpi] UpdateScalingInfoCache");
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI RegisterWindowMonitorChangeListener(HWND hwnd, void *listener, UINT64 *cookie)
{
    int i;
    if (!cookie) {
        return E_POINTER;
    }
    *cookie = 0;
    if (!listener) {
        return E_INVALIDARG;
    }
    i = wxr_listener_slot(g_window_monitor_listeners,
                          (int)(sizeof g_window_monitor_listeners / sizeof g_window_monitor_listeners[0]), listener);
    if (i < 0) {
        return E_OUTOFMEMORY;
    }
    if (!g_window_monitor_listeners[i].obj) {
        wxr_listener_addref(listener);
        g_window_monitor_listeners[i].obj = listener;
    }
    g_window_monitor_listeners[i].hwnd = hwnd;
    g_window_monitor_listeners[i].cookie = (UINT64)(ULONG)InterlockedIncrement(&g_window_listener_cookie);
    *cookie = g_window_monitor_listeners[i].cookie;
    slog("[win] RegisterWindowMonitorChangeListener(hwnd=%p listener=%p vt=%p) -> cookie=%llu", (void *)hwnd, listener,
         listener ? *(void **)listener : NULL, (unsigned long long)*cookie);
    wxr_log_pointer_module("WindowMonitorListener vtable", listener ? *(void **)listener : NULL);
    wxr_log_pointer_module("WindowMonitorListener slot 3", listener ? ((void **)*(void ***)listener)[3] : NULL);
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI UnregisterWindowMonitorChangeListener(HWND hwnd, UINT64 cookie)
{
    int i;
    for (i = 0; i < (int)(sizeof g_window_monitor_listeners / sizeof g_window_monitor_listeners[0]); i++) {
        WxrWindowListener *s = &g_window_monitor_listeners[i];
        if (s->cookie != cookie) {
            continue;
        }
        slog("[win] UnregisterWindowMonitorChangeListener(hwnd=%p listener=%p cookie=%llu)", (void *)hwnd, s->obj,
             (unsigned long long)cookie);
        wxr_listener_release(s->obj);
        memset(s, 0, sizeof *s);
        return S_OK;
    }
    slog("[win] UnregisterWindowMonitorChangeListener(hwnd=%p cookie=%llu): unknown cookie", (void *)hwnd,
         (unsigned long long)cookie);
    return E_INVALIDARG;
}
__declspec(dllexport) HRESULT WINAPI RegisterCurrentWindowChangeListener(void *listener, UINT64 *cookie)
{
    int i;
    if (!cookie) {
        return E_POINTER;
    }
    *cookie = 0;
    if (!listener) {
        return E_INVALIDARG;
    }
    i = wxr_listener_slot(g_current_window_listeners,
                          (int)(sizeof g_current_window_listeners / sizeof g_current_window_listeners[0]), listener);
    if (i < 0) {
        return E_OUTOFMEMORY;
    }
    if (!g_current_window_listeners[i].obj) {
        wxr_listener_addref(listener);
        g_current_window_listeners[i].obj = listener;
    }
    g_current_window_listeners[i].cookie = (UINT64)(ULONG)InterlockedIncrement(&g_window_listener_cookie);
    *cookie = g_current_window_listeners[i].cookie;
    slog("[win] RegisterCurrentWindowChangeListener(listener=%p vt=%p) -> cookie=%llu", listener,
         listener ? *(void **)listener : NULL, (unsigned long long)*cookie);
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI UnregisterCurrentWindowChangeListener(UINT64 cookie)
{
    int i;
    for (i = 0; i < (int)(sizeof g_current_window_listeners / sizeof g_current_window_listeners[0]); i++) {
        WxrWindowListener *s = &g_current_window_listeners[i];
        if (s->cookie != cookie) {
            continue;
        }
        slog("[win] UnregisterCurrentWindowChangeListener(listener=%p cookie=%llu)", s->obj,
             (unsigned long long)cookie);
        wxr_listener_release(s->obj);
        memset(s, 0, sizeof *s);
        return S_OK;
    }
    slog("[win] UnregisterCurrentWindowChangeListener(cookie=%llu): unknown cookie", (unsigned long long)cookie);
    return E_INVALIDARG;
}
__declspec(dllexport) HRESULT WINAPI GetCurrentWindow(HWND *out)
{
    HWND h;
    if (!out) {
        return E_POINTER;
    }
    h = g_corewnd && IsWindow(g_corewnd) ? g_corewnd : NULL;
    if (!h && g_lastwnd_created && IsWindow(g_lastwnd_created)) {
        h = g_lastwnd_created;
    }
    *out = h;
    slog("[win] GetCurrentWindow -> %p", (void *)h);
    return S_OK;
}
__declspec(dllexport) HWND WINAPI CreateWindowInBandEx(DWORD ex, const WCHAR *cls, const WCHAR *name, DWORD style,
                                                       int x, int y, int w, int h, HWND parent, HMENU menu,
                                                       HINSTANCE inst, void *param, DWORD band, DWORD flags)
{
    HWND r;
    DWORD ex0 = ex;
    /* WS_EX_NOREDIRECTIONBITMAP is Win8+ */
    ex &= ~0x00200000u;
    r = CreateWindowExW(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (r) {
        g_lastwnd_created = r;
        wxr_pending_current_window(r);
        InterlockedExchange(&g_window_listener_ready, 1);
    }
    slog("[win] CreateWindowInBandEx(ex=%lx class=%S band=%lu flags=%lx style=%lx %d,%d %dx%d parent=%p) -> %p err=%lu",
         ex0, ((ULONG_PTR)cls > 0xffff && cls) ? cls : L"<atom>", band, flags, style, x, y, w, h, (void *)parent,
         (void *)r, r ? 0 : GetLastError());
    return r;
}
#include "wxrinput.inc" /* mouse -> WM_POINTER + GetPointerInfo & co. */
__declspec(dllexport) BOOL WINAPI SetCoreWindow(HWND h, void *p)
{
    (void)p;
    g_corewnd = h;
    slog("[win] SetCoreWindow(%p)", (void *)h);
    notify_dcomp_window(h);
    wxr_pending_current_window(h);
    InterlockedExchange(&g_window_listener_ready, 1);
    if (h && GetWindowThreadProcessId(h, NULL) == GetCurrentThreadId()) {
        in_install("SetCoreWindow");
    }
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI GetProcessUIContextInformation(HANDLE hp, DWORD *ctx)
{
    (void)hp;
    if (!ctx) {
        return FALSE;
    }
    ctx[0] = 0;
    ctx[1] = 0;
    slog("[win] GetProcessUIContextInformation");
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI IsShellFrameWindow(HWND h)
{
    (void)h;
    return FALSE;
}
__declspec(dllexport) BOOL WINAPI IsShellManagedWindow(HWND h)
{
    (void)h;
    return FALSE;
}
__declspec(dllexport) BOOL WINAPI IsCurrentProcessGdiScaledX(void)
{
    return FALSE;
}
/* PowerSettingRegisterNotification (Win8+, powrprof / api-ms-win-power-setting-l1-1-0), DEVICE_NOTIFY_CALLBACK (2): recipient =
   {callback(context, type, setting), context}. WinUI 3's lifted compositor (dwmcorei CComposition::RegisterMonitorPowerNotification)
   registers for the monitor/console display state and fails its engine start without it. Windows reports the current value right
   after registering: here once, "on" (1), from a worker thread. No later changes are reported. */
static void guid_str(const GUID *g, char *o);
typedef ULONG(CALLBACK *PPOWERCB_)(PVOID ctx, ULONG type, PVOID setting);
typedef struct {
    PPOWERCB_ cb;
    PVOID ctx;
    GUID g;
} PowReg_;
static DWORD WINAPI pow_initial(LPVOID p)
{
    PowReg_ *r = (PowReg_ *)p;
    struct {
        GUID g;
        DWORD len;
        DWORD data;
    } s;
    s.g = r->g;
    s.len = sizeof(DWORD);
    s.data = 1;
    r->cb(r->ctx, 0x8013 /* PBT_POWERSETTINGCHANGE */, &s);
    return 0;
}
__declspec(dllexport) DWORD WINAPI PowerSettingRegisterNotification(const GUID *g, DWORD flags, HANDLE recipient,
                                                                    void **reg)
{
    PowReg_ *r;
    char gs[48];
    if (!g || !reg) {
        return ERROR_INVALID_PARAMETER;
    }
    *reg = NULL;
    guid_str(g, gs);
    if (flags != 2 || !recipient) {
        slog("[power] PowerSettingRegisterNotification(%s, flags %lu): only callbacks are supported", gs, flags);
        return ERROR_INVALID_PARAMETER;
    }
    r = (PowReg_ *)HeapAlloc(GetProcessHeap(), 0, sizeof *r);
    if (!r) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    r->cb = *(PPOWERCB_ *)recipient;
    r->ctx = ((PVOID *)recipient)[1];
    r->g = *g;
    slog("[power] PowerSettingRegisterNotification(%s) -> %p (reports 'on' once)", gs, (void *)r);
    if (r->cb) {
        QueueUserWorkItem(pow_initial, r, WT_EXECUTEDEFAULT);
    }
    *reg = r;
    return ERROR_SUCCESS;
}
/* DwmSetWindowAttribute (forced): Win7's DWM knows attributes 1..14 and fails the rest with E_INVALIDARG. Win8+/Win11 ones are
   appearance requests (17 USE_HOSTBACKDROPBRUSH - WinUI 3's Theming_TryEnableHostBackdropBrush, whose failure broke the Gallery's
   Window.SystemBackdrop assignment; 19/20 dark mode; 33 corner preference; 34-36 border/caption/text colour; 38 system backdrop):
   accepted and ignored, except 38 and 20: a system backdrop (Mica 2, acrylic 3, tabbed 4: Win11's DWM draws it behind the window, and
   pages such as Notepad's Settings are transparent over it) becomes Aero glass over the whole client area, and the window carries
   "wxr.sysbackdrop" (type + 1) and "wxr.darkmode" (2 dark, 1 light) for dcomp, which draws a Mica-coloured tint under the content. */
__declspec(dllexport) HRESULT WINAPI DwmSetWindowAttribute(HWND h, DWORD attr, const void *v, DWORD cb)
{
    typedef HRESULT(WINAPI * F)(HWND, DWORD, const void *, DWORD);
    static F f;
    if (attr == 20 && v && cb >= 4) {
        SetPropW(h, L"wxr.darkmode", (HANDLE)(ULONG_PTR)(*(const DWORD *)v ? 2 : 1));
    }
    if (attr == 38 && v && cb >= 4) {
        DWORD t = *(const DWORD *)v;
        typedef struct {
            int l, r, t, b;
        } M_;
        typedef HRESULT(WINAPI * X)(HWND, const M_ *);
        static X x;
        M_ m = {-1, -1, -1, -1};
        SetPropW(h, L"wxr.sysbackdrop", (HANDLE)(ULONG_PTR)(t + 1));
        /* dcomp's cached margins: the -1 below replaces them, dcomp sets them again on its next frame */
        RemovePropW(h, L"wxr.glassmargins");
        if (!x) {
            HMODULE dm = LoadLibraryW(L"dwmapi.dll");
            x = dm ? (X)GetProcAddress(dm, "DwmExtendFrameIntoClientArea") : NULL;
        }
        if (t >= 2 && t <= 4 && x) {
            HRESULT hr = x(h, &m);
            slog("[dwm] system backdrop %lu on %p: Aero glass over the client area (0x%08lX)", t, (void *)h,
                 (unsigned long)hr);
        }
        InvalidateRect(h, NULL, FALSE);
        return S_OK;
    }
    if (attr >= 15) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 10) {
            slog("[dwm] DwmSetWindowAttribute(%p, %lu) ignored (newer than Win7)", (void *)h, attr);
        }
        return S_OK;
    }
    if (!f) {
        HMODULE m = LoadLibraryW(L"dwmapi.dll");
        f = m ? (F)GetProcAddress(m, "DwmSetWindowAttribute") : NULL;
    }
    if (!f) {
        return E_NOTIMPL;
    }
    return f(h, attr, v, cb);
}
/* SetWindowCompositionAttribute (forced): Win7's user32 has it but not attribute 19 WCA_ACCENT_POLICY. WinUI 3's FrameworkUdk
   Theming_TryEnableHostBackdropBrush uses it below build 19041-ish (ACCENT_ENABLE_HOSTBACKDROP = 5) and turns FALSE into E_FAIL,
   which failed the Gallery's Window.SystemBackdrop. Accent requests are accepted without effect (backdrop = solid fallback). */
typedef struct {
    DWORD attr;
    PVOID data;
    SIZE_T size;
} WCADATA_;
__declspec(dllexport) BOOL WINAPI SetWindowCompositionAttribute(HWND h, WCADATA_ *d)
{
    typedef BOOL(WINAPI * F)(HWND, WCADATA_ *);
    static F f;
    BOOL r;
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("user32.dll"), "SetWindowCompositionAttribute");
    }
    r = f ? f(h, d) : FALSE;
    if (!r && d && d->attr == 19) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 5) {
            slog("[dwm] SetWindowCompositionAttribute(%p, ACCENT_POLICY %lu) accepted, no effect on Win7", (void *)h,
                 d->data ? *(DWORD *)d->data : 0);
        }
        return TRUE;
    }
    return r;
}
/* ext-ms-win-windowing-internal-l1-1-0 Windowing_DllGetActivationFactory(HSTRING cls, IActivationFactory **out): the OS's own windowing
   classes (Windows 11). WinUI 3's Microsoft.UI.Windowing(.Core) asks it first (AppWindowTitleBar) and uses its own copy when the OS has
   none. The generic thunk answered 0 = S_OK with *out untouched -> AV in AppWindow::GetTitleBar. */
__declspec(dllexport) HRESULT WINAPI Windowing_DllGetActivationFactory(void *cls, void **out)
{
    (void)cls;
    if (out) {
        *out = NULL;
    }
    return REGDB_E_CLASSNOTREG;
}
/* win32u NtCreateCompositionInputSink(desc, HANDLE *out) (WinUI 3 InputStateManager SystemInputSinkHelpers::CreateInputSinkForHwnd,
   looked up at run time): on Win10 DWM routes input for the HWND through it. Here input reaches the app through wxrinput's hooks, so
   - like dcomp's #1019 - a closable handle of our own is enough. */
__declspec(dllexport) NTSTATUS NTAPI NtCreateCompositionInputSink(void *desc, HANDLE *out)
{
    (void)desc;
    if (!out) {
        return (NTSTATUS)0xC000000D;
    }
    *out = CreateEventW(NULL, TRUE, FALSE, NULL);
    slog("[input] NtCreateCompositionInputSink -> %p (inert)", *out);
    return *out ? 0 : (NTSTATUS)0xC0000017;
}
/* r leaks: the initial report may still be queued */
__declspec(dllexport) DWORD WINAPI PowerSettingUnregisterNotification(void *reg)
{
    (void)reg;
    return ERROR_SUCCESS;
}
__declspec(dllexport) BOOL WINAPI EnableMouseInPointerForThread(void)
{
    in_install("EnableMouseInPointerForThread");
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI NtUserDisableImmersiveOwner(HWND h)
{
    (void)h;
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI NtUserSetBrokeredForeground(HWND h)
{
    (void)h;
    return TRUE;
}
