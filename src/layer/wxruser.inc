/* wxruser.inc - user32 private / band APIs: a CoreWindow becomes an ordinary top-level window. */
/* dcomp's answer to "is this pixel of the window the app's drag area?" (dcomp_render.c); NULL until a window has one */
static int(WINAPI *g_drag_hit)(HWND, int, int);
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
        if (f) {
            g_drag_hit = (int(WINAPI *)(HWND, int, int))GetProcAddress(mods[i], "WxrDcomp_DragHitTest");
        }
    }
    if (f) {
        slog("[win] WxrDcomp_SetTargetWindow(%p)", (void *)h);
        f(h);
    } else {
        slog("[win] dcomp target hook not found");
    }
}
/* CreateFileMappingW / OpenFileMappingW (forced): a named section in Global\ needs SeCreateGlobalPrivilege. On Win10
   a service creates those first and apps only open them; here the app's own create fails (GDK: xgameruntime's
   Global\GameWnf_Memory). Fallback: create it in Local\ (shared by the session); opens of Global\X that find nothing
   try Local\X. */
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
/* RegOpenKeyExW (forced): machine-wide keys Win10 installers would write (HKLM, admin) are provided per user: a
   missing HKLM\<path> is opened as HKCU\Software\WXR\Machine\<path> when that exists. Only "not found" lookups are
   redirected, so a real HKLM key always wins (Bedrock finds GameInputRedist.dll this way). */
LONG WINAPI WxrRegOpenKeyExW(HKEY root, LPCWSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    LONG r;
    WCHAR p[512];
    /* wlidsvc builds the user agent it sends to login.live.com from HKLM\...\Internet Settings\5.0\User Agent\Post Platform:
       Windows 7's list (.NET CLR 2.0, SLCC2, Media Center PC 6.0, InfoPath.3, Tablet PC 2.0) next to "Windows NT 10.0"
       is a client that never existed. In the broker process that one key is answered from the overlay (Windows 10's
       list) when the overlay has it, even though the real key exists. */
    if (root == HKEY_LOCAL_MACHINE && sub && wcsstr(sub, L"\\5.0\\User Agent") && lstrlenW(sub) < 400) {
        static int broker = -1;
        if (broker < 0) {
            WCHAR n[MAX_PATH];
            size_t l;
            GetModuleFileNameW(NULL, n, MAX_PATH);
            l = wcslen(n);
            broker = l >= 10 && !_wcsicmp(n + l - 10, L"wxrsvc.exe");
        }
        if (broker) {
            lstrcpyW(p, L"Software\\WXR\\Machine\\");
            lstrcatW(p, sub);
            if (RegOpenKeyExW(HKEY_CURRENT_USER, p, 0, sam & ~(KEY_WOW64_32KEY | KEY_WOW64_64KEY), out) == ERROR_SUCCESS) {
                return ERROR_SUCCESS;
            }
        }
    }
    r = RegOpenKeyExW(root, sub, opt, sam, out);
    /* Windows 10 services (hosted by the broker, wxroop.inc) run as SYSTEM there and open HKLM keys for writing
       too (usermgr.dll: Winlogon with KEY_CREATE_SUB_KEY). As this user the open is denied: opened read-only
       instead, so reads work and the writes fail on their own. */
    if (r == ERROR_ACCESS_DENIED && root == HKEY_LOCAL_MACHINE && (sam & ~(KEY_READ | KEY_WOW64_32KEY | KEY_WOW64_64KEY)) &&
        RegOpenKeyExW(root, sub, opt, KEY_READ | (sam & (KEY_WOW64_32KEY | KEY_WOW64_64KEY)), out) == ERROR_SUCCESS) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 20) {
            slog("[reg] HKLM\\%ls: write access 0x%lx denied, opened read-only", sub ? sub : L"", (unsigned long)sam);
        }
        return ERROR_SUCCESS;
    }
    if (r == ERROR_ACCESS_DENIED) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 20) {
            slog("[reg] %s\\%ls: access 0x%lx denied", root == HKEY_LOCAL_MACHINE ? "HKLM" : "key", sub ? sub : L"",
                 (unsigned long)sam);
        }
    }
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
/* RegOpenKeyW (the old API, forced): the same overlay (the token broker reads its extension list with it) */
LONG WINAPI WxrRegOpenKeyW(HKEY root, LPCWSTR sub, PHKEY out)
{
    return WxrRegOpenKeyExW(root, sub, 0, MAXIMUM_ALLOWED, out);
}
/* RegCreateKeyExW (forced): the same overlay for keys Windows 10 services create under HKLM as SYSTEM (usermgr.dll's
   user store Software\Microsoft\UserManager\Users). As this user the create is denied: the key is created (or
   opened) as HKCU\Software\WXR\Machine\<path> instead, without the service's security descriptor (written for
   SYSTEM, it would lock this user out). WxrRegOpenKeyExW finds it there afterwards. */
LONG WINAPI WxrRegCreateKeyExW(HKEY root, LPCWSTR sub, DWORD res, LPWSTR cls, DWORD opt, REGSAM sam,
                               const SECURITY_ATTRIBUTES *sa, PHKEY out, LPDWORD disp)
{
    LONG r;
    WCHAR p[512];
    /* a package notification queue (wxrpkgnotify.inc) is always in the overlay: an elevated app would create, and watch, an
       empty one in the real HKLM */
    if (root == HKEY_LOCAL_MACHINE && sub && !_wcsnicmp(sub, DEPLOY_KEY, sizeof DEPLOY_KEY / sizeof(WCHAR) - 1)) {
        r = ERROR_ACCESS_DENIED;
    } else {
        r = RegCreateKeyExW(root, sub, res, cls, opt, sam, (SECURITY_ATTRIBUTES *)sa, out, disp);
    }
    if (r != ERROR_ACCESS_DENIED || root != HKEY_LOCAL_MACHINE || !sub || !*sub || lstrlenW(sub) > 470) {
        return r;
    }
    lstrcpyW(p, L"Software\\WXR\\Machine\\");
    lstrcatW(p, sub);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, p, 0, cls, opt, sam & ~(KEY_WOW64_32KEY | KEY_WOW64_64KEY), NULL, out,
                        disp) != ERROR_SUCCESS) {
        return r;
    }
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 20) {
            slog("[reg] create HKLM\\%ls denied -> HKCU\\%ls (WXR machine overlay)", sub, p);
        }
    }
    return ERROR_SUCCESS;
}

/* CreateWindowExW (forced): Win7 fails WS_EX_NOREDIRECTIONBITMAP (Win8+) with ERROR_INVALID_PARAMETER; WinUI 3
   creates its input-site and content windows with it. */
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
    /* layered child windows are Win8+ too (WinUI 3's transparent overlay for caption hit-testing). Without
       WS_EX_LAYERED it is an ordinary child window: known gap, it is not see-through. */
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
/* SetLayeredWindowAttributes (forced): child windows that lost WS_EX_LAYERED above (WinUI 3's caption-controls
   window fail-fasts when this fails). Accepted without effect for non-layered children. */
__declspec(dllexport) BOOL WINAPI WxrSetLayeredWindowAttributes(HWND h, COLORREF key, BYTE alpha, DWORD flags)
{
    if (!(GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_LAYERED) && (GetWindowLongW(h, GWL_STYLE) & WS_CHILD)) {
        return TRUE;
    }
    return SetLayeredWindowAttributes(h, key, alpha, flags);
}
static HWND g_corewnd;
static HWND g_lastwnd_created;

/* shcore's current-window tracker is host-side on Win10 and tells XAML when the CoreWindow changes. Win7 has none,
   so the callbacks are kept and the event is replayed when our CoreWindow is created. ABI from 10.0.19041.3636:
   RegisterWindowMonitorChangeListener(HWND, IWindowMonitorChangeListener *, UINT64 *),
   RegisterCurrentWindowChangeListener(ICurrentWindowChangeListener *, UINT64 *),
   UnregisterWindowMonitorChangeListener(HWND, UINT64), UnregisterCurrentWindowChangeListener(UINT64),
   GetCurrentWindow(HWND *). CurrentWindowChanged / WindowMoved is slot 3 of both listeners. */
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
        wxr_AddRef(o);
    }
}
static void wxr_listener_release(void *o)
{
    if (o) {
        wxr_Release(o);
    }
}
static HRESULT wxr_listener_current_changed(void *o)
{
    if (!o) {
        return E_INVALIDARG;
    }
    return WXR_SLOT(o, 3, HRESULT(STDMETHODCALLTYPE *)(void *))(o);
}
static HRESULT wxr_listener_window_moved(void *o, HWND h)
{
    if (!o) {
        return E_INVALIDARG;
    }
    return WXR_SLOT(o, 3, HRESULT(STDMETHODCALLTYPE *)(void *, HWND))(o, h);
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
    wxr_log_pointer_module("WindowMonitorListener slot 3", listener ? WXR_VTBL(listener)[3] : NULL);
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
/* PowerSettingRegisterNotification (Win8+), DEVICE_NOTIFY_CALLBACK (2): recipient = {callback(context, type,
   setting), context}. WinUI 3's dwmcorei registers for the display state and fails its engine start without it.
   Reported once, "on" (1), from a worker thread, as Windows reports the current value; no later changes. */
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
/* DwmSetWindowAttribute (forced): Win7's DWM knows attributes 1..14 and fails the rest with E_INVALIDARG. Newer ones
   are appearance requests (17 host backdrop brush, 19/20 dark mode, 33 corners, 34-36 colours) and are accepted and
   ignored, except 38 and 20: a system backdrop (Mica 2, acrylic 3, tabbed 4) becomes Aero glass over the whole
   client area, and the window carries "wxr.sysbackdrop" (type + 1) and "wxr.darkmode" (2 dark, 1 light) for dcomp,
   which draws a Mica-coloured tint under the content. */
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
/* SetWindowCompositionAttribute (forced): Win7's user32 lacks attribute 19 WCA_ACCENT_POLICY, which WinUI 3's
   Theming_TryEnableHostBackdropBrush uses on older builds and turns a FALSE into E_FAIL. Accent requests are
   accepted without effect. */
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
/* Windowing_DllGetActivationFactory(HSTRING cls, IActivationFactory **out): the OS's own windowing classes (Windows
   11). WinUI 3's Windowing asks it first and uses its own copy when the OS has none, so it must fail cleanly. */
__declspec(dllexport) HRESULT WINAPI Windowing_DllGetActivationFactory(void *cls, void **out)
{
    (void)cls;
    if (out) {
        *out = NULL;
    }
    return REGDB_E_CLASSNOTREG;
}
/* win32u NtCreateCompositionInputSink(desc, HANDLE *out): on Win10 DWM routes the HWND's input through it. Here
   input reaches the app through wxrinput's hooks, so a closable handle of our own is enough (like dcomp's #1019). */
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
