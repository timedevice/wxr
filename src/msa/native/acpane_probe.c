/* acpane_probe.c - plays the caller of Windows' own account pane: a plain Win32 window asks the real
   Windows.AccountsControl.dll (its AccountsSettingsPane factory, through IAccountsSettingsPaneInterop, the desktop-app
   entry point) to show "add account". That runs ViewOperationBase::ShowHelper, which builds the
   ViewOperationActivatedEventArgs and asks the platform extension / modal experience to open the
   Microsoft.AccountsControl app. Run under the layer so the image's DLLs are used:
     wxrrun --root C:\WXR <full path>\acpane_probe.exe [manage]
   The layer log (<root>\Layer\wxrsys.log) shows how far the chain gets.
   Build: gcc -O2 -o acpane_probe.exe acpane_probe.c -lole32 -luser32 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <stdio.h>

typedef HRESULT(WINAPI *PCreateString)(const WCHAR *, UINT32, void **);
typedef HRESULT(WINAPI *PRoInit)(int);
typedef HRESULT(WINAPI *PGetFactory)(void *, void **);

static const GUID IID_IAccountsSettingsPaneInterop = {
        0xD3EE12AD, 0x3865, 0x4362, {0x97, 0x46, 0xB7, 0x5A, 0x68, 0x2D, 0xF0, 0xE6}};
static const GUID IID_IAsyncAction = {0x5A648006, 0x843A, 0x4DA9, {0x86, 0x5B, 0x9D, 0x26, 0xE5, 0xDF, 0xAD, 0x7B}};
static const GUID IID_IAsyncInfo = {0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

/* IInspectable (6 slots) + GetForWindow, ShowManageAccountsForWindowAsync, ShowAddAccountForWindowAsync */
typedef struct {
    struct {
        HRESULT(WINAPI *QueryInterface)(void *, REFIID, void **);
        ULONG(WINAPI *AddRef)(void *);
        ULONG(WINAPI *Release)(void *);
        void *GetIids, *GetRuntimeClassName, *GetTrustLevel;
        HRESULT(WINAPI *GetForWindow)(void *, HWND, REFIID, void **);
        HRESULT(WINAPI *ShowManageAccountsForWindowAsync)(void *, HWND, REFIID, void **);
        HRESULT(WINAPI *ShowAddAccountForWindowAsync)(void *, HWND, REFIID, void **);
    } * vt;
} Interop;
/* IAsyncInfo: IInspectable + get_Id, get_Status, get_ErrorCode, Cancel, Close */
typedef struct {
    struct {
        HRESULT(WINAPI *QueryInterface)(void *, REFIID, void **);
        ULONG(WINAPI *AddRef)(void *);
        ULONG(WINAPI *Release)(void *);
        void *GetIids, *GetRuntimeClassName, *GetTrustLevel;
        HRESULT(WINAPI *get_Id)(void *, UINT32 *);
        HRESULT(WINAPI *get_Status)(void *, int *);
        HRESULT(WINAPI *get_ErrorCode)(void *, HRESULT *);
    } * vt;
} AsyncInfo;

static FILE *g_out;
static void say(const char *f, ...)
{
    va_list a;
    va_start(a, f);
    vfprintf(g_out, f, a);
    va_end(a);
    fputc('\n', g_out);
    fflush(g_out);
}

/* ---- "token" mode: what a desktop app does to sign in with WAM. The Microsoft account provider
   (FindAccountProviderWithAuthorityAsync("https://login.microsoft.com", "consumers")), a WebTokenRequest for it, and
   IWebAuthenticationCoreManagerInterop::RequestTokenForWindowAsync, which has the token broker run the provider's
   sign-in UI. Plain vtable calls: slot n of an object is ((void ***)o)[0][n]. */
typedef HRESULT(WINAPI *PGetAF)(void *, REFIID, void **);
#define SLOT(o, n) (((void ***)(o))[0][n])
typedef HRESULT(WINAPI *Fn0)(void *);
typedef HRESULT(WINAPI *Fn1)(void *, void *);
typedef HRESULT(WINAPI *Fn2)(void *, void *, void *);
typedef HRESULT(WINAPI *Fn3)(void *, void *, void *, void *);
typedef HRESULT(WINAPI *Fn4)(void *, void *, void *, void *, void *);
static const GUID IID_WACMStatics = {0x6ACA7C92, 0xA581, 0x4479, {0x9C, 0x10, 0x75, 0x2E, 0xFF, 0x44, 0xFD, 0x34}};
static const GUID IID_WACMInterop = {0xF4B8E804, 0x811E, 0x4436, {0xB6, 0x9C, 0x44, 0xCB, 0x67, 0xB7, 0x20, 0x84}};
static const GUID IID_WTRFactory = {0x6CF2141C, 0x0FF0, 0x4C67, {0xB8, 0x4F, 0x99, 0xDD, 0xBE, 0x4A, 0x72, 0xC9}};
/* IAsyncOperation<WebTokenRequestResult> */
static const GUID IID_OpWTRR = {0x0A815852, 0x7C44, 0x5674, {0xB3, 0xD2, 0xFA, 0x2E, 0x4C, 0x1E, 0x46, 0xC9}};
static PCreateString g_create;
static void *hstr(const WCHAR *s)
{
    void *h = NULL;
    g_create(s, (UINT32)wcslen(s), &h);
    return h;
}
/* pumps until the async operation leaves Started; its status, and the operation's GetResults (slot 8) into *res */
static int wait_op(void *op, void **res, const char *what)
{
    AsyncInfo *info = NULL;
    int st = 0;
    HRESULT ec = 0, hr;
    DWORD t0 = GetTickCount();
    ((IUnknown *)op)->lpVtbl->QueryInterface((IUnknown *)op, &IID_IAsyncInfo, (void **)&info);
    while (info && GetTickCount() - t0 < 300000) {
        MSG m;
        info->vt->get_Status(info, &st);
        if (st) {
            break;
        }
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_ALLINPUT);
    }
    if (info) {
        info->vt->get_ErrorCode(info, &ec);
    }
    hr = res ? ((Fn1)SLOT(op, 8))(op, res) : S_OK;
    say("[%5lu ms] %s: status %d (1 completed, 2 canceled, 3 error) error 0x%08lX, GetResults 0x%08lX",
        GetTickCount() - t0, what, st, (unsigned long)ec, (unsigned long)hr);
    return st;
}
static int token_mode(HWND w)
{
    HMODULE wrt = GetModuleHandleA("api-ms-win-core-winrt-l1-1-0.dll");
    PGetAF getaf = (PGetAF)GetProcAddress(wrt, "RoGetActivationFactory");
    void *stat = NULL, *interop = NULL, *wtrf = NULL, *op = NULL, *prov = NULL, *req = NULL, *res = NULL;
    HRESULT hr;
    hr = getaf(hstr(L"Windows.Security.Authentication.Web.Core.WebAuthenticationCoreManager"), &IID_WACMStatics, &stat);
    say("WebAuthenticationCoreManager statics -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr)) {
        return 1;
    }
    /* IWebAuthenticationCoreManagerStatics: 6 GetTokenSilentlyAsync, 7 ..WithWebAccount, 8 RequestTokenAsync,
       9 ..WithWebAccount, 10 FindAccountAsync, 11 FindAccountProviderAsync, 12 ..WithAuthorityAsync */
    hr = ((Fn3)SLOT(stat, 12))(stat, hstr(L"https://login.microsoft.com"), hstr(L"consumers"), &op);
    say("FindAccountProviderWithAuthorityAsync -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr) || wait_op(op, &prov, "find provider") != 1 || !prov) {
        return 1;
    }
    typedef const WCHAR *(WINAPI * PRaw)(void *, UINT32 *);
    PRaw raw = (PRaw)GetProcAddress(GetModuleHandleA("api-ms-win-core-winrt-string-l1-1-0.dll"), "WindowsGetStringRawBuffer");
    {
        void *id = NULL, *dn = NULL;
        /* IWebAccountProvider: 6 get_Id, 7 get_DisplayName, 8 get_IconUri */
        ((Fn1)SLOT(prov, 6))(prov, &id);
        ((Fn1)SLOT(prov, 7))(prov, &dn);
        say("provider %ls (%ls)", id ? raw(id, NULL) : L"?", dn ? raw(dn, NULL) : L"?");
    }
    hr = getaf(hstr(L"Windows.Security.Authentication.Web.Core.WebTokenRequest"), &IID_WTRFactory, &wtrf);
    /* IWebTokenRequestFactory: 6 Create(provider, scope, clientId) */
    if (SUCCEEDED(hr)) {
        WCHAR sc[256] = L"service::www.microsoft.com::MBI_SSL", cl[128] = L"d6d5a677-0872-4ab0-9442-bb792fce85c5"; /* the Store's client id and scope; ACPANE_SCOPE / ACPANE_CLIENT override the request */
        GetEnvironmentVariableW(L"ACPANE_SCOPE", sc, 256);
        GetEnvironmentVariableW(L"ACPANE_CLIENT", cl, 128);
        hr = ((Fn4)SLOT(wtrf, 6))(wtrf, prov, hstr(sc), hstr(cl), &req);
    }
    say("WebTokenRequest -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr)) {
        return 1;
    }
    hr = getaf(hstr(L"Windows.Security.Authentication.Web.Core.WebAuthenticationCoreManager"), &IID_WACMInterop,
               &interop);
    say("IWebAuthenticationCoreManagerInterop -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr)) {
        return 1;
    }
    op = NULL;
    /* IWebAuthenticationCoreManagerInterop: 6 RequestTokenForWindowAsync(hwnd, request, riid, op) */
    hr = ((Fn4)SLOT(interop, 6))(interop, w, req, (void *)&IID_OpWTRR, &op);
    say("RequestTokenForWindowAsync -> 0x%08lX", (unsigned long)hr);
    if (FAILED(hr) || !op) {
        return 1;
    }
    wait_op(op, &res, "request token");
    if (res) {
        int status = -1;
        void *err = NULL;
        /* IWebTokenRequestResult: 6 get_ResponseData, 7 get_ResponseStatus, 8 get_ResponseError */
        ((Fn1)SLOT(res, 7))(res, &status);
        ((Fn1)SLOT(res, 8))(res, &err);
        say("ResponseStatus %d (0 success, 1 user canceled, 2 account switch, 3 interaction required, 4 account "
            "provider not available, 5 provider error)",
            status);
        if (err) {
            UINT32 code = 0;
            /* IWebProviderError: 6 get_ErrorCode, 7 get_ErrorMessage */
            ((Fn1)SLOT(err, 6))(err, &code);
            void *msg = NULL;
            ((Fn1)SLOT(err, 7))(err, &msg);
            say("provider error 0x%08lX: %ls", (unsigned long)code, msg && raw ? raw(msg, NULL) : L"");
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    WCHAR sys[MAX_PATH], dll[MAX_PATH], outp[MAX_PATH], *s;
    HMODULE ws, wrt, ac;
    PCreateString create;
    PRoInit roinit;
    PGetFactory gaf;
    void *hs = NULL;
    Interop *ip = NULL;
    AsyncInfo *op = NULL, *info = NULL;
    HWND w;
    HRESULT hr;
    int manage = argc > 1 && !strcmp(argv[1], "manage"), i;

    GetModuleFileNameW(NULL, outp, MAX_PATH);
    if ((s = wcsrchr(outp, L'.'))) {
        lstrcpyW(s, L".out");
    }
    g_out = _wfopen(outp, L"w");
    if (!g_out) {
        g_out = stdout;
    }
    ws = LoadLibraryA("api-ms-win-core-winrt-string-l1-1-0.dll");
    wrt = LoadLibraryA("api-ms-win-core-winrt-l1-1-0.dll");
    create = ws ? (PCreateString)GetProcAddress(ws, "WindowsCreateString") : NULL;
    roinit = wrt ? (PRoInit)GetProcAddress(wrt, "RoInitialize") : NULL;
    if (!create || !roinit) {
        say("no WinRT string/init functions (run under the layer: wxrrun --root C:\\WXR <this exe>)");
        return 1;
    }
    say("RoInitialize(STA) -> 0x%08lX", (unsigned long)roinit(0));
    { /* ACPANE_WAIT=<seconds>: time to attach a debugger before the pane is asked for */
        char w[16];
        if (GetEnvironmentVariableA("ACPANE_WAIT", w, sizeof w)) {
            say("waiting %s s (pid %lu)", w, GetCurrentProcessId());
            Sleep(atoi(w) * 1000);
        }
    }

    /* the real AccountsSettingsPane, not wxrstub's stand-in: straight from the image's Windows.AccountsControl.dll */
    GetEnvironmentVariableW(L"WXR_ROOT", sys, MAX_PATH);
    _snwprintf(dll, MAX_PATH, L"%ls\\Windows\\System32\\Windows.AccountsControl.dll", sys[0] ? sys : L"C:\\WXR");
    ac = LoadLibraryW(dll);
    say("LoadLibrary %ls -> %p (error %lu)", dll, (void *)ac, ac ? 0 : GetLastError());
    gaf = ac ? (PGetFactory)GetProcAddress(ac, "DllGetActivationFactory") : NULL;
    if (!gaf) {
        return 1;
    }
    create(L"Windows.UI.ApplicationSettings.AccountsSettingsPane", 51, &hs);
    {
        IUnknown *f = NULL;
        hr = gaf(hs, (void **)&f);
        say("DllGetActivationFactory(AccountsSettingsPane) -> 0x%08lX", (unsigned long)hr);
        if (FAILED(hr) || !f) {
            return 1;
        }
        hr = f->lpVtbl->QueryInterface(f, &IID_IAccountsSettingsPaneInterop, (void **)&ip);
        say("QI IAccountsSettingsPaneInterop -> 0x%08lX", (unsigned long)hr);
        f->lpVtbl->Release(f);
        if (FAILED(hr)) {
            return 1;
        }
    }

    w = CreateWindowExW(0, L"STATIC", L"acpane_probe (the account pane's owner)", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100,
                        100, 480, 200, NULL, NULL, NULL, NULL);
    say("owner window %p", (void *)w);
    if (argc > 1 && !strcmp(argv[1], "token")) {
        g_create = create;
        token_mode(w);
        say("done");
        return 0;
    }
    hr = manage ? ip->vt->ShowManageAccountsForWindowAsync(ip, w, &IID_IAsyncAction, (void **)&op)
                : ip->vt->ShowAddAccountForWindowAsync(ip, w, &IID_IAsyncAction, (void **)&op);
    say("Show%sForWindowAsync -> 0x%08lX op=%p", manage ? "ManageAccounts" : "AddAccount", (unsigned long)hr, (void *)op);
    if (op) {
        op->vt->QueryInterface(op, &IID_IAsyncInfo, (void **)&info);
    }

    /* pump for up to 3 minutes, reporting the operation's state when it changes */
    {
        int last = -1;
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 180000) {
            MSG m;
            while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            if (info) {
                int st = -1;
                info->vt->get_Status(info, &st);
                if (st != last) {
                    HRESULT ec = 0;
                    info->vt->get_ErrorCode(info, &ec);
                    say("[%5lu ms] operation status %d (0 started, 1 completed, 2 canceled, 3 error) error 0x%08lX",
                        GetTickCount() - t0, st, (unsigned long)ec);
                    last = st;
                    if (st > 0) {
                        break;
                    }
                }
            }
            MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_ALLINPUT);
        }
    }
    { /* ACPANE_CLSID={...}: after the pane, can Win7's ole32 itself create that class (IMarshal)? Checks a class an
         unmarshal needs, e.g. UserMarshal {99B29D3B-368A-4BE6-B675-805A69114497} */
        char cs[64];
        if (GetEnvironmentVariableA("ACPANE_CLSID", cs, sizeof cs)) {
            typedef HRESULT(WINAPI * PCCI)(REFCLSID, IUnknown *, DWORD, REFIID, void **);
            static const GUID iid_marshal = {0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
            PCCI cci = (PCCI)GetProcAddress(GetModuleHandleA("ole32.dll"), "CoCreateInstance");
            WCHAR w[64];
            CLSID c;
            void *p = NULL;
            MultiByteToWideChar(CP_ACP, 0, cs, -1, w, 64);
            if (cci && SUCCEEDED(CLSIDFromString(w, &c))) {
                HRESULT h = cci(&c, NULL, CLSCTX_INPROC_SERVER, &iid_marshal, &p);
                say("ole32 CoCreateInstance(%s, IMarshal) -> 0x%08lX %p", cs, (unsigned long)h, p);
            }
        }
    }
    say("done");
    (void)i;
    return 0;
}
