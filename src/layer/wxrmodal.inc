/* wxrmodal.inc - the Windows 10 shell's modal experiences (Windows.Internal.Shell.ModalExperience), included by
   wxrbuiltin.inc. On Windows 10 a platform extension (the account pane's AccountsControlExperience) asks
   ModalExperienceManager (twinui.appcore.dll, a client of Explorer's immersive shell: twinui.dll's
   ModalWindowExperienceManager) to show an app as a modal window over the caller, with the caller's own activated
   event args object (a ViewOperationActivatedEventArgs): the shell starts the app and hands it that object, so the
   app and the caller talk through it. Here the broker stands in for that launch:
   - the manager (IModalWindowExperienceManager {FAACF24C}) marshals the caller's args object (IActivatedEventArgs) and
     sends "act" to the broker with a record of kind ACT_KIND_OBJECT: the contract as its verb, the OBJREF in hex as
     its item. The broker starts the app with that record as with any activation (broker\wxract.inc);
   - the app's layer unmarshals the object and activates the app with it (wxrshell.inc act_args): the app gets the
     caller's real object, its calls go back to the caller;
   - when the app's process ends, the caller's handler gets the event the shell raises when the window goes away
     (IModalExperienceEventArgs, EventType 3); Dismiss closes the app's windows.
   The window is the app's own top-level window: there is no modal frame over the caller, as on Windows 10. */
#define ACT_KIND_OBJECT 100 /* WXR's own record kind: a marshaled IActivatedEventArgs (wxrshell.inc, wxract.inc) */
static const GUID mx_iid_mgr = {0xFAACF24C, 0x7DE0, 0x4EA3, {0x9D, 0x2A, 0x0D, 0xCC, 0x74, 0x75, 0xE2, 0x19}},
                  mx_iid_evargs = {0x64EA1E5C, 0xE838, 0x43EB, {0xBD, 0xDE, 0x09, 0xBC, 0x5A, 0xEE, 0x78, 0xC0}},
                  mx_iid_static = {0x9BEE8350, 0x74A1, 0x45C1, {0xA9, 0x0B, 0xF2, 0x63, 0x58, 0x1B, 0x94, 0x5B}},
                  mx_iid_actargs = {0xCF651713, 0xCD08, 0x4FD8, {0xB6, 0x97, 0xA2, 0x81, 0xB6, 0x54, 0x4E, 0x2E}};
static int mx_is(const GUID *r, const GUID *own)
{
    return IsEqualGUID(r, &bi_iid_unk) || IsEqualGUID(r, &bi_iid_insp) || IsEqualGUID(r, &bi_iid_agile) ||
           IsEqualGUID(r, own);
}
static HRESULT WINAPI mx_notimpl(void *t)
{
    (void)t;
    log_callers("E_NOTIMPL from the modal experience manager (WXR)");
    return E_NOTIMPL;
}
/* IModalExperienceEventArgs: 8 get_EventType (3: the window went away, what ends the extension's operation); the
   other getters answer 0 */
static HRESULT WINAPI mx_ev_qi(void *t, const GUID *r, void **o)
{
    if (!o) {
        return E_POINTER;
    }
    *o = mx_is(r, &mx_iid_evargs) ? t : NULL;
    return *o ? S_OK : E_NOINTERFACE;
}
static HRESULT WINAPI mx_ev_zero(void *t, void *out)
{
    (void)t;
    if (out) {
        *(UINT64 *)out = 0;
    }
    return S_OK;
}
static HRESULT WINAPI mx_ev_type(void *t, int *type)
{
    (void)t;
    if (!type) {
        return E_POINTER;
    }
    *type = 3;
    return S_OK;
}
static const void *const vt_mx_ev[] = {mx_ev_qi,   bi_ev_ref,  bi_ev_ref,  bi_ev_iids, bi_ev_name, bi_ev_trust,
                                       mx_ev_zero, mx_ev_zero, mx_ev_type, mx_ev_zero, mx_ev_zero, mx_ev_zero};
static const void *const *const g_mx_ev = vt_mx_ev;

/* one shown experience: the app's process and the caller's handler (ITypedEventHandler<IModalWindowExperienceManager,
   IModalExperienceEventArgs>, agile: the extension's WRL callback has FtmBase) */
typedef struct {
    IUnknown *handler;
    HANDLE process;
    DWORD pid;
} MxShown;
static const void *const *const g_mx_mgr;
static DWORD WINAPI mx_wait(LPVOID x)
{
    typedef HRESULT(WINAPI * PInvoke)(void *, const void *, const void *);
    MxShown *m = (MxShown *)x;
    HRESULT hr;
    WaitForSingleObject(m->process, INFINITE);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = WXR_SLOT(m->handler, 3, PInvoke)(m->handler, &g_mx_mgr, &g_mx_ev);
    pkg_account_pane(0);
    slog("[modal] app pid %lu ended: the caller's handler told (0x%08lX)", (unsigned long)m->pid, (unsigned long)hr);
    m->handler->lpVtbl->Release(m->handler);
    CloseHandle(m->process);
    free(m);
    CoUninitialize();
    return 0;
}
/* the caller's args object, marshaled for another process of this machine, in hex; malloc'd */
static char *mx_marshal_args(IUnknown *args)
{
    IUnknown *a = NULL;
    IStream *s = NULL;
    HGLOBAL g = NULL;
    char *hex = NULL;
    HRESULT hr = args->lpVtbl->QueryInterface(args, &mx_iid_actargs, (void **)&a);
    if (SUCCEEDED(hr) && SUCCEEDED(hr = CreateStreamOnHGlobal(NULL, TRUE, &s))) {
        ps_ensure();
        hr = CoMarshalInterface(s, &mx_iid_actargs, a, MSHCTX_LOCAL, NULL, MSHLFLAGS_NORMAL);
        if (SUCCEEDED(hr) && SUCCEEDED(GetHGlobalFromStream(s, &g))) {
            ULARGE_INTEGER end;
            LARGE_INTEGER zero = {{0, 0}};
            BYTE *b = (BYTE *)GlobalLock(g);
            SIZE_T k, n = 0;
            if (SUCCEEDED(s->lpVtbl->Seek(s, zero, STREAM_SEEK_CUR, &end))) {
                n = (SIZE_T)end.QuadPart;
            }
            if (b && n && (hex = (char *)malloc(n * 2 + 1))) {
                for (k = 0; k < n; k++) {
                    sprintf(hex + k * 2, "%02x", b[k]);
                }
            }
            if (b) {
                GlobalUnlock(g);
            }
        }
        s->lpVtbl->Release(s);
    }
    if (a) {
        a->lpVtbl->Release(a);
    }
    if (!hex) {
        slog("[modal] the caller's args object could not be marshaled (0x%08lX)", (unsigned long)hr);
    }
    return hex;
}
/* IModalWindowExperienceManager (twinui.dll's slots): 6 ShowForLaunch, 7 ShowForContractByAppID, 8
   ShowForContractWithPlugin, 9 ChangeModalExperienceProperties, 10 UnregisterFromModalExperienceEvents, 11 Dismiss,
   12 GetExistingExperienceForOwnerWindow, 13 ShowExperience */
static HRESULT WINAPI mx_qi(void *t, const GUID *r, void **o)
{
    if (!o) {
        return E_POINTER;
    }
    *o = mx_is(r, &mx_iid_mgr) ? t : NULL;
    return *o ? S_OK : E_NOINTERFACE;
}
/* 7: (app id, contract, args, options, owner, handler, out experience id): the options (size, title bar) have no
   modal frame to apply to here */
static HRESULT WINAPI mx_show_by_appid(void *t, void *appid, void *contract, IUnknown *args, void *options,
                                       UINT32 owner, IUnknown *handler, UINT64 *id)
{
    const WCHAR *au = hs_raw(appid), *ct = hs_raw(contract);
    char *hex, *req, *rep = NULL;
    WCHAR pn[96];
    DWORD n = 0, pid = 0;
    int o;
    size_t cap;
    (void)t;
    (void)options;
    (void)owner;
    if (id) {
        *id = 0;
    }
    if (!args || !au || !*au) {
        return E_INVALIDARG;
    }
    if (!(hex = mx_marshal_args(args))) {
        return E_FAIL;
    }
    cap = strlen(hex) + 3 * (lstrlenW(au) + lstrlenW(ct ? ct : L"")) + 64;
    if (!(req = (char *)malloc(cap)) || !(rep = (char *)malloc(1024))) {
        free(hex);
        free(req);
        return E_OUTOFMEMORY;
    }
    /* act\t<AUMID>\t<kind>\t<verb>\t<args>\t<item> (broker\wxrbroker.inc) */
    o = _snprintf(req, cap, "act\t");
    o += WideCharToMultiByte(CP_UTF8, 0, au, -1, req + o, (int)(cap - o), NULL, NULL) - 1;
    o += _snprintf(req + o, cap - o, "\t%d\t", ACT_KIND_OBJECT);
    o += WideCharToMultiByte(CP_UTF8, 0, ct && *ct ? ct : L"Windows.Launch", -1, req + o, (int)(cap - o), NULL, NULL) - 1;
    _snprintf(req + o, cap - o, "\t\t%s", hex);
    req[cap - 1] = 0;
    free(hex);
    wxr_broker_pipe_w(g_wxr_root, pn, 96);
    if (!CallNamedPipeW(pn, req, (DWORD)strlen(req), rep, 1023, &n, 30000)) {
        n = 0;
        slog("[modal] %ls: broker not reachable (%lu)", au, GetLastError());
    }
    rep[n] = 0;
    free(req);
    if (strncmp(rep, "ok ", 3) || !(pid = strtoul(rep + 3, NULL, 10))) {
        slog("[modal] show %ls (%ls): broker: %s", au, ct ? ct : L"", n ? rep : "no reply");
        free(rep);
        return E_FAIL;
    }
    free(rep);
    slog("[modal] show %ls (%ls) with the caller's args object -> pid %lu", au, ct ? ct : L"", (unsigned long)pid);
    if (id) {
        *id = pid;
    }
    if (handler) {
        MxShown *m = (MxShown *)calloc(1, sizeof *m);
        HANDLE th;
        if (m && (m->process = OpenProcess(SYNCHRONIZE, FALSE, pid))) {
            m->pid = pid;
            m->handler = handler;
            handler->lpVtbl->AddRef(handler);
            if ((th = CreateThread(NULL, 0, mx_wait, m, 0, NULL))) {
                CloseHandle(th);
                return S_OK;
            }
            handler->lpVtbl->Release(handler);
            CloseHandle(m->process);
        }
        free(m);
        slog("[modal] pid %lu: not watched (the caller is not told when it ends)", (unsigned long)pid);
    }
    return S_OK;
}
/* 11 Dismiss(experience id): the app's top-level windows are closed, as the shell closes the modal window */
static BOOL CALLBACK mx_close_win(HWND h, LPARAM pid)
{
    DWORD p = 0;
    GetWindowThreadProcessId(h, &p);
    if (p == (DWORD)pid && IsWindowVisible(h)) {
        PostMessageW(h, WM_CLOSE, 0, 0);
    }
    return TRUE;
}
static HRESULT WINAPI mx_dismiss(void *t, UINT64 id)
{
    (void)t;
    slog("[modal] dismiss pid %lu", (unsigned long)id);
    pkg_account_pane(0);
    if (id) {
        EnumWindows(mx_close_win, (LPARAM)id);
    }
    return S_OK;
}
static HRESULT WINAPI mx_unregister(void *t, UINT64 id)
{
    (void)t;
    (void)id;
    return S_OK;
}
static const void *const vt_mx_mgr[] = {mx_qi,      bi_ev_ref,        bi_ev_ref,     bi_ev_iids,    bi_ev_name,
                                        bi_ev_trust, mx_notimpl,      mx_show_by_appid, mx_notimpl, mx_notimpl,
                                        mx_unregister, mx_dismiss,    mx_notimpl,    mx_notimpl};
static const void *const *const g_mx_mgr = vt_mx_mgr;
/* IModalExperienceManagerStatic {9BEE8350}: 6 (out IModalWindowExperienceManager): on Windows 10 the shell's (twinui.appcore
   asks CLSID_ImmersiveShell's service provider for it), here the stand-in above */
static HRESULT WINAPI mx_static_get(void *t, void **o)
{
    (void)t;
    if (!o) {
        return E_POINTER;
    }
    *o = (void *)&g_mx_mgr;
    slog("[modal] ModalExperienceManager: the broker stands in for the shell's modal launch");
    return S_OK;
}
