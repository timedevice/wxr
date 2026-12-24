/* wxrsuspend.inc - closing an app the way Windows 10 does: suspend it, then end the process. Included by wxrsys.c.
   Windows 10 never destroys the main view's window when it is closed: the Process State Manager suspends the app
   (CoreApplication.Suspending, where apps save, with deferrals) and then ends the process. Destroying the window
   instead loses what apps save there, and XAML raises Unloaded for the whole tree after Window.Current is gone, which
   Paint 3D does not survive.
   twinapi.appcore has the client half (PsmRegisterAppStateChangeNotification). Its registration asks the PSM service
   over RPC for two named objects, waits on the first, runs the suspend handlers when that is released and reports back
   over RPC once they and their deferrals are done. The service's half is here: the interface's calls are answered in
   the process. */
/* the PSM service's client interface */
static const GUID g_psmrpc = {0x8782D3B9, 0xEBBD, 0x4644, {0xA3, 0xD8, 0xE8, 0x72, 0x53, 0x81, 0x91, 0x9B}};
static HANDLE g_psm_suspend;    /* semaphore <app id>_QS_<pid>: released = suspend now */
static HANDLE g_psm_resume;     /* event <app id>_CE_<pid>: the app's threads wait on it while suspended */
static LONG g_psm_closing;      /* the suspend under way is the one before the end */
#define PSM_SUSPEND_LIMIT 10000 /* ms an app may take, as on Windows 10 */

static int psm_is(const void *ifspec)
{
    /* RPC_CLIENT_INTERFACE: ULONG length, then the interface's id */
    return ifspec && IsEqualGUID((const GUID *)((const BYTE *)ifspec + 4), &g_psmrpc);
}
/* Windows 7 knows RPC_SECURITY_QOS up to version 4 and refuses 5, which only adds the server's security descriptor */
static LONG WINAPI psm_RpcBindingCreateW(void *template_, const void *security, void *options, void **binding)
{
    typedef LONG(WINAPI * F)(void *, const void *, void *, void **);
    static F f;
    BYTE sec[40], qos[64];
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "RpcBindingCreateW");
    }
    /* RPC_BINDING_HANDLE_SECURITY_V1: SecurityQos at 32, its first field the version */
    if (security && *(ULONG *const *)((const BYTE *)security + 32) &&
        **(ULONG *const *)((const BYTE *)security + 32) == 5) {
        memcpy(sec, security, sizeof sec);
        memcpy(qos, *(void *const *)(sec + 32), sizeof qos);
        *(ULONG *)qos = 4;
        *(void **)(sec + 32) = qos;
        security = sec;
    }
    return f(template_, security, options, binding);
}
static LONG WINAPI psm_RpcBindingBind(void *async, void *binding, void *ifspec)
{
    typedef LONG(WINAPI * F)(void *, void *, void *);
    static F f;
    if (psm_is(ifspec)) {
        return 0; /* nothing to connect to: the calls below do not use the binding */
    }
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "RpcBindingBind");
    }
    return f(async, binding, ifspec);
}
static NTSTATUS psm_connect(void **context, BYTE *suspended)
{
    WCHAR name[128];
    if (!g_psm_suspend) {
        _snwprintf(name, 128, L"%ls_QS_%08x", g_appid, (unsigned)GetCurrentProcessId());
        g_psm_suspend = CreateSemaphoreW(NULL, 0, MAXLONG, name);
        _snwprintf(name, 128, L"%ls_CE_%08x", g_appid, (unsigned)GetCurrentProcessId());
        g_psm_resume = CreateEventW(NULL, TRUE, FALSE, name);
    }
    slog("[suspend] app state notifications for %ls (semaphore %p, event %p)", g_appid, (void *)g_psm_suspend,
         (void *)g_psm_resume);
    if (!g_psm_suspend || !g_psm_resume) {
        return (NTSTATUS)0xC0000001; /* STATUS_UNSUCCESSFUL */
    }
    *context = &g_psm_suspend;
    *suspended = 0;
    return STATUS_SUCCESS;
}
static LONG_PTR WINAPIV psm_NdrClientCall3(void *proxy, ULONG proc, void *ret, void *a1, void *a2, void *a3, void *a4,
                                           void *a5, void *a6, void *a7, void *a8, void *a9, void *a10, void *a11,
                                           void *a12)
{
    typedef LONG_PTR(WINAPIV * F)(void *, ULONG, void *, ...);
    static F f;
    /* MIDL_STUBLESS_PROXY_INFO.pStubDesc -> MIDL_STUB_DESC.RpcInterfaceInformation */
    if (proxy && psm_is(**(void ***)proxy)) {
        if (proc == 0) { /* connect(binding, context *, BYTE *already suspended) */
            return psm_connect((void **)a2, (BYTE *)a3);
        }
        if (proc == 1 && g_psm_closing) { /* the suspend handlers are done */
            slog("[suspend] the app has suspended: its process ends");
            TerminateProcess(GetCurrentProcess(), 0);
        }
        return STATUS_SUCCESS;
    }
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "NdrClientCall3");
    }
    return f(proxy, proc, ret, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12);
}
/* twinapi.appcore's static imports (wxr_bind): the function to bind instead of p */
static FARPROC psm_import(const WCHAR *path, const char *fn, FARPROC p)
{
    const WCHAR *n = wcsrchr(path, L'\\');
    if (lstrcmpiW(n ? n + 1 : path, L"twinapi.appcore.dll")) {
        return p;
    }
    return !strcmp(fn, "RpcBindingCreateW") ? (FARPROC)psm_RpcBindingCreateW
           : !strcmp(fn, "RpcBindingBind")  ? (FARPROC)psm_RpcBindingBind
           : !strcmp(fn, "NdrClientCall3")  ? (FARPROC)psm_NdrClientCall3
                                            : p;
}
static DWORD WINAPI psm_limit(void *unused)
{
    (void)unused;
    Sleep(PSM_SUSPEND_LIMIT);
    slog("[suspend] the app took more than %u ms to suspend: its process ends", PSM_SUSPEND_LIMIT);
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}
/* the app is being closed: TRUE = it suspends and its process ends, the window must stay */
static BOOL psm_close(void)
{
    HANDLE limit;
    if (!g_psm_suspend) {
        return FALSE;
    }
    if (InterlockedExchange(&g_psm_closing, 1)) {
        return TRUE;
    }
    limit = CreateThread(NULL, 0, psm_limit, NULL, 0, NULL);
    if (!limit) {
        InterlockedExchange(&g_psm_closing, 0);
        return FALSE;
    }
    CloseHandle(limit);
    slog("[suspend] closing: the app suspends first");
    ReleaseSemaphore(g_psm_suspend, 1, NULL);
    return TRUE;
}
