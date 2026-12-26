/* wxrexec.inc - the broker as the shell's activation handler (included by wxrsvc.c after wxrbroker.inc).
   Windows 10 registers a packaged app's file types and protocols as ProgIDs whose verb has no command line:
     <ProgID>\Shell\open                   PackageId, ActivatableClassId (= the app id), ContractId (Windows.File / Windows.Protocol)
     <ProgID>\Shell\open\command           DelegateExecute = {4ed3a719-...} "Association Launch Execute Command"
     <ProgID>\Application                  AppUserModelId, ApplicationName, ...
   Explorer (ShellExecute) creates the DelegateExecute object, passes the verb key as a property bag
   (IInitializeCommand) and the selection as an IShellItemArray (IObjectWithSelection), then calls
   IExecuteCommand::Execute. DelegateExecute exists since Windows 7, so WXR writes the same keys with this CLSID,
   served out of process by the broker (LocalServer32 = wxrsvc.exe --wxr <root>; COM appends -Embedding). The CLSID
   is the root's own (wxrclsid.inc); wxr sync registers it with the ProgIDs (wxrassoc.inc). */
#include <objbase.h>
#include <shobjidl.h>
#include <oleauto.h>
#include <propsys.h>
#include "../launcher/wxrclsid.inc"

typedef struct {
    IExecuteCommand ec;
    IObjectWithSelection sel;
    IInitializeCommand init;
    LONG ref;
    IShellItemArray *items;
    WCHAR verb[64], package[300], appid[200], contract[100];
} WxExec;

static void wx_log_w(const char *what, const WCHAR *w)
{
    char u[1200];
    WideCharToMultiByte(CP_UTF8, 0, w ? w : L"", -1, u, sizeof u, NULL, NULL);
    L("[exec] %s%s", what, u);
}
#define WX_FROM(p, m) ((WxExec *)((char *)(p) - offsetof(WxExec, m)))

static HRESULT wx_qi(WxExec *x, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IExecuteCommand)) {
        *out = &x->ec;
    } else if (IsEqualIID(riid, &IID_IObjectWithSelection)) {
        *out = &x->sel;
    } else if (IsEqualIID(riid, &IID_IInitializeCommand)) {
        *out = &x->init;
    } else {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&x->ref);
    return S_OK;
}
static ULONG wx_release(WxExec *x)
{
    LONG r = InterlockedDecrement(&x->ref);
    if (!r) {
        if (x->items) {
            x->items->lpVtbl->Release(x->items);
        }
        free(x);
    }
    return (ULONG)r;
}

/* ---- IExecuteCommand ---- */
static HRESULT STDMETHODCALLTYPE ec_qi(IExecuteCommand *t, REFIID r, void **o)
{
    return wx_qi(WX_FROM(t, ec), r, o);
}
static ULONG STDMETHODCALLTYPE ec_addref(IExecuteCommand *t)
{
    return (ULONG)InterlockedIncrement(&WX_FROM(t, ec)->ref);
}
static ULONG STDMETHODCALLTYPE ec_release(IExecuteCommand *t)
{
    return wx_release(WX_FROM(t, ec));
}
static HRESULT STDMETHODCALLTYPE ec_keystate(IExecuteCommand *t, DWORD k)
{
    (void)t;
    (void)k;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ec_params(IExecuteCommand *t, LPCWSTR p)
{
    (void)t;
    wx_log_w("parameters: ", p);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ec_position(IExecuteCommand *t, POINT p)
{
    (void)t;
    (void)p;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ec_show(IExecuteCommand *t, int s)
{
    (void)t;
    (void)s;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ec_noui(IExecuteCommand *t, BOOL b)
{
    (void)t;
    (void)b;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ec_dir(IExecuteCommand *t, LPCWSTR d)
{
    (void)t;
    (void)d;
    return S_OK;
}
/* PackageId (full name Name_Version_Arch_ResourceId_PublisherId) + ActivatableClassId -> AUMID Name_PublisherId!AppId */
static int wx_aumid(const WxExec *x, WCHAR *out, int cap)
{
    WCHAR n[300], *first, *last;
    lstrcpynW(n, x->package, 300);
    if (!x->appid[0] || !(first = wcschr(n, L'_')) || !(last = wcsrchr(n, L'_')) || first == last) {
        return 0;
    }
    *first = 0;
    _snwprintf(out, cap, L"%ls_%ls!%ls", n, last + 1, x->appid);
    out[cap - 1] = 0;
    return 1;
}
/* The path of an item opened from a library. Its handler (the library folder) refuses every question about the item in
   this process, which has Windows 10's property system beside Windows 7's. The item's last ID is a serialized property
   store that carries the file's own ID list as System.DelegateIDList: that is read here with Windows 7's propsys.dll. */
static LPWSTR wx_library_path(IShellItem *it)
{
    typedef HRESULT(WINAPI * PGetIdl)(IUnknown *, LPITEMIDLIST *);
    typedef BOOL(WINAPI * PGetPath)(LPCITEMIDLIST, LPWSTR);
    typedef HRESULT(WINAPI * PMemStore)(REFIID, void **);
    static const PROPERTYKEY delegate = {
            {0x28636AA6, 0x953D, 0x11D2, {0xB5, 0xD6, 0x00, 0xC0, 0x4F, 0xD9, 0x18, 0xD0}}, 32};
    static const GUID iid_store = {0x886D8EEB, 0x8CF2, 0x4446, {0x8D, 0x02, 0xCD, 0xBA, 0x1D, 0xBD, 0xCF, 0x99}};
    static const GUID iid_persist = {0xE318AD57, 0x0AA0, 0x450F, {0xAC, 0xA5, 0x6F, 0xAB, 0x71, 0x03, 0xD9, 0x17}};
    WCHAR dll[MAX_PATH];
    HMODULE sh = LoadLibraryW(L"shell32.dll"), ps;
    PGetIdl get_idl = sh ? (PGetIdl)GetProcAddress(sh, "SHGetIDListFromObject") : NULL;
    PGetPath get_path = sh ? (PGetPath)GetProcAddress(sh, "SHGetPathFromIDListW") : NULL;
    PMemStore mem_store;
    LPITEMIDLIST l = NULL;
    const BYTE *id, *last = NULL;
    BYTE *copy = NULL;
    IPropertyStore *store = NULL;
    IPersistSerializedPropStorage *persist = NULL;
    LPWSTR path = NULL;
    DWORD cb = 0, start, end;
    GetSystemDirectoryW(dll, MAX_PATH - 16);
    lstrcatW(dll, L"\\propsys.dll");
    ps = LoadLibraryW(dll);
    mem_store = ps ? (PMemStore)GetProcAddress(ps, "PSCreateMemoryPropertyStore") : NULL;
    if (!get_idl || !get_path || !mem_store || FAILED(get_idl((IUnknown *)it, &l))) {
        return NULL;
    }
    for (id = (const BYTE *)l; *(const WORD *)id; id += *(const WORD *)id) {
        last = id;
        cb = *(const WORD *)id;
    }
    /* the store: blocks of {DWORD size, "1SPS", ...}, ended by a zero size */
    for (start = 0; start + 8 <= cb && memcmp(last + start + 4, "1SPS", 4); start++) {
    }
    for (end = start; end + 4 <= cb && *(const DWORD *)(last + end) >= 8 && *(const DWORD *)(last + end) <= cb - end;) {
        end += *(const DWORD *)(last + end);
    }
    if (end > start && end + 4 <= cb && !*(const DWORD *)(last + end) &&
        (copy = (BYTE *)CoTaskMemAlloc(end + 4 - start))) {
        PROPVARIANT v;
        memcpy(copy, last + start, end + 4 - start);
        memset(&v, 0, sizeof v);
        if (SUCCEEDED(mem_store(&iid_store, (void **)&store)) &&
            SUCCEEDED(store->lpVtbl->QueryInterface(store, &iid_persist, (void **)&persist)) &&
            SUCCEEDED(persist->lpVtbl->SetPropertyStorage(persist, (PCUSERIALIZEDPROPSTORAGE)copy, end + 4 - start)) &&
            SUCCEEDED(store->lpVtbl->GetValue(store, &delegate, &v)) && v.vt == (VT_VECTOR | VT_UI1) &&
            (path = (LPWSTR)CoTaskMemAlloc(MAX_PATH * sizeof(WCHAR))) &&
            !get_path((LPCITEMIDLIST)v.caub.pElems, path)) {
            CoTaskMemFree(path);
            path = NULL;
        }
        PropVariantClear(&v);
    }
    if (persist) {
        persist->lpVtbl->Release(persist);
    }
    if (store) {
        store->lpVtbl->Release(store);
    }
    CoTaskMemFree(copy);
    CoTaskMemFree(l);
    L("[exec]     library item: %s", path ? "path from its delegate ID list" : "no delegate ID list");
    return path;
}
/* the items of a shell selection as strings: a file its path, a protocol (kind 4) its URI. Free with wx_free_items. */
static WCHAR **wx_items(IShellItemArray *a, int kind, int *count)
{
    WCHAR **items = NULL;
    DWORD n = 0, i;
    int ni = 0;
    *count = 0;
    if (a) {
        a->lpVtbl->GetCount(a, &n);
    }
    L("[exec]   %lu item(s)", (unsigned long)n);
    if (!n || !(items = (WCHAR **)calloc(n, sizeof *items))) {
        return NULL;
    }
    for (i = 0; i < n; i++) {
        IShellItem *it = NULL;
        LPWSTR name = NULL;
        HRESULT hr = a->lpVtbl->GetItemAt(a, i, &it);
        if (FAILED(hr)) {
            L("[exec]     item %lu: GetItemAt 0x%08lX", (unsigned long)i, (unsigned long)hr);
            continue;
        }
        if ((kind == 3 && (SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &name)) ||
                           (name = wx_library_path(it)))) ||
            SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_URL, &name))) {
            wx_log_w("    item: ", name);
            if ((items[ni] = _wcsdup(name))) {
                ni++;
            }
            CoTaskMemFree(name);
        } else {
            hr = it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &name);
            L("[exec]     item %lu has no path: 0x%08lX", (unsigned long)i, (unsigned long)hr);
        }
        it->lpVtbl->Release(it);
    }
    *count = ni;
    return items;
}
static void wx_free_items(WCHAR **items, int n)
{
    while (n > 0) {
        free(items[--n]);
    }
    free(items);
}
/* one activation through the broker; the process id from its "ok <pid>" reply */
static HRESULT wx_activate(const WCHAR *aumid, int kind, const WCHAR *verb, const WCHAR *args, int n,
                           WCHAR *const *items, DWORD *pid)
{
    char reply[1024];
    broker_activate_w(aumid, kind, verb, args, n, (const WCHAR *const *)items, reply, sizeof reply);
    L("[exec]   -> %s", reply);
    if (strncmp(reply, "ok", 2)) {
        return E_FAIL;
    }
    if (pid) {
        *pid = strtoul(reply + 2, NULL, 10);
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ec_execute(IExecuteCommand *t)
{
    WxExec *x = WX_FROM(t, ec);
    WCHAR aumid[600], **items;
    int ni = 0, kind = lstrcmpiW(x->contract, L"Windows.Protocol") ? 3 : 4;
    HRESULT hr;
    wx_log_w("Execute verb=", x->verb);
    wx_log_w("  PackageId=", x->package);
    wx_log_w("  ActivatableClassId=", x->appid);
    wx_log_w("  ContractId=", x->contract);
    if (!wx_aumid(x, aumid, 600)) {
        L("[exec] the verb names no package/app: nothing to activate");
        return E_INVALIDARG;
    }
    wx_log_w("  AUMID=", aumid);
    items = wx_items(x->items, kind, &ni);
    /* Explorer passed its foreground right to this server (CoAllowSetForegroundWindow): the broker hands it on */
    hr = wx_activate(aumid, kind, x->verb[0] ? x->verb : L"open", L"", ni, items, NULL);
    wx_free_items(items, ni);
    return hr;
}
static const IExecuteCommandVtbl wx_ec_vt = {ec_qi,       ec_addref, ec_release, ec_keystate, ec_params,
                                             ec_position, ec_show,   ec_noui,    ec_dir,      ec_execute};

/* ---- IObjectWithSelection ---- */
static HRESULT STDMETHODCALLTYPE sel_qi(IObjectWithSelection *t, REFIID r, void **o)
{
    return wx_qi(WX_FROM(t, sel), r, o);
}
static ULONG STDMETHODCALLTYPE sel_addref(IObjectWithSelection *t)
{
    return (ULONG)InterlockedIncrement(&WX_FROM(t, sel)->ref);
}
static ULONG STDMETHODCALLTYPE sel_release(IObjectWithSelection *t)
{
    return wx_release(WX_FROM(t, sel));
}
static HRESULT STDMETHODCALLTYPE sel_set(IObjectWithSelection *t, IShellItemArray *a)
{
    WxExec *x = WX_FROM(t, sel);
    if (a) {
        a->lpVtbl->AddRef(a);
    }
    if (x->items) {
        x->items->lpVtbl->Release(x->items);
    }
    x->items = a;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sel_get(IObjectWithSelection *t, REFIID r, void **o)
{
    WxExec *x = WX_FROM(t, sel);
    if (!x->items) {
        *o = NULL;
        return E_FAIL;
    }
    return x->items->lpVtbl->QueryInterface(x->items, r, o);
}
static const IObjectWithSelectionVtbl wx_sel_vt = {sel_qi, sel_addref, sel_release, sel_set, sel_get};

/* ---- IInitializeCommand: the verb's name and its registry key as a property bag ---- */
static HRESULT STDMETHODCALLTYPE in_qi(IInitializeCommand *t, REFIID r, void **o)
{
    return wx_qi(WX_FROM(t, init), r, o);
}
static ULONG STDMETHODCALLTYPE in_addref(IInitializeCommand *t)
{
    return (ULONG)InterlockedIncrement(&WX_FROM(t, init)->ref);
}
static ULONG STDMETHODCALLTYPE in_release(IInitializeCommand *t)
{
    return wx_release(WX_FROM(t, init));
}
static void wx_bag(IPropertyBag *b, const WCHAR *name, WCHAR *out, int cap)
{
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_BSTR;
    out[0] = 0;
    if (b && SUCCEEDED(b->lpVtbl->Read(b, name, &v, NULL)) && v.vt == VT_BSTR && v.bstrVal) {
        lstrcpynW(out, v.bstrVal, cap);
    }
    VariantClear(&v);
}
static HRESULT STDMETHODCALLTYPE in_init(IInitializeCommand *t, LPCWSTR verb, IPropertyBag *b)
{
    WxExec *x = WX_FROM(t, init);
    lstrcpynW(x->verb, verb ? verb : L"", 64);
    wx_bag(b, L"PackageId", x->package, 300);
    wx_bag(b, L"ActivatableClassId", x->appid, 200);
    wx_bag(b, L"ContractId", x->contract, 100);
    return S_OK;
}
static const IInitializeCommandVtbl wx_in_vt = {in_qi, in_addref, in_release, in_init};

/* ---- class factory ---- */
static HRESULT STDMETHODCALLTYPE cf_qi(IClassFactory *t, REFIID r, void **o)
{
    if (IsEqualIID(r, &IID_IUnknown) || IsEqualIID(r, &IID_IClassFactory)) {
        *o = t;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE cf_addref(IClassFactory *t)
{
    (void)t;
    return 2;
}
static ULONG STDMETHODCALLTYPE cf_release(IClassFactory *t)
{
    (void)t;
    return 1;
}
static HRESULT STDMETHODCALLTYPE cf_create(IClassFactory *t, IUnknown *outer, REFIID r, void **o)
{
    WxExec *x;
    HRESULT hr;
    (void)t;
    *o = NULL;
    if (outer) {
        return CLASS_E_NOAGGREGATION;
    }
    if (!(x = (WxExec *)calloc(1, sizeof *x))) {
        return E_OUTOFMEMORY;
    }
    x->ec.lpVtbl = &wx_ec_vt;
    x->sel.lpVtbl = &wx_sel_vt;
    x->init.lpVtbl = &wx_in_vt;
    x->ref = 1;
    hr = wx_qi(x, r, o);
    wx_release(x);
    L("[exec] handler created (0x%08lX)", (unsigned long)hr);
    return hr;
}
static HRESULT STDMETHODCALLTYPE cf_lock(IClassFactory *t, BOOL l)
{
    (void)t;
    (void)l;
    return S_OK;
}
static const IClassFactoryVtbl wx_cf_vt = {cf_qi, cf_addref, cf_release, cf_create, cf_lock};
static IClassFactory wx_cf = {&wx_cf_vt};

/* ---- ApplicationActivationManager {45BA127D}: what Windows 10's twinui.appcore serves (in a surrogate, as the
   interactive user) for programs that start a packaged app by AUMID, with files or with a URI. Here the broker serves
   it; wxr sync registers the class (LocalServer32 = this broker) and the interface's proxy (Layer\wxrps.dll). ---- */
static const GUID WX_CLSID_AAM = {0x45BA127D, 0x10A8, 0x46EA, {0x8A, 0xB7, 0x56, 0xEA, 0x90, 0x78, 0x94, 0x3C}};
static const GUID WX_IID_AAM = {0x2E941141, 0x7F97, 0x4756, {0xBA, 0x1D, 0x9D, 0xEC, 0xDE, 0x89, 0x4A, 0x3D}};
typedef struct WxAam {
    const struct WxAamVtbl *lpVtbl;
} WxAam;
typedef struct WxAamVtbl {
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(WxAam *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(WxAam *);
    ULONG(STDMETHODCALLTYPE *Release)(WxAam *);
    HRESULT(STDMETHODCALLTYPE *ActivateApplication)(WxAam *, LPCWSTR, LPCWSTR, int, DWORD *);
    HRESULT(STDMETHODCALLTYPE *ActivateForFile)(WxAam *, LPCWSTR, IShellItemArray *, LPCWSTR, DWORD *);
    HRESULT(STDMETHODCALLTYPE *ActivateForProtocol)(WxAam *, LPCWSTR, IShellItemArray *, DWORD *);
} WxAamVtbl;
/* one object for every caller: it keeps no state */
static HRESULT STDMETHODCALLTYPE aam_qi(WxAam *t, REFIID r, void **o)
{
    if (IsEqualIID(r, &IID_IUnknown) || IsEqualIID(r, &WX_IID_AAM)) {
        *o = t;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE aam_addref(WxAam *t)
{
    (void)t;
    return 2;
}
static ULONG STDMETHODCALLTYPE aam_release(WxAam *t)
{
    (void)t;
    return 1;
}
/* ACTIVATEOPTIONS (AO_DESIGNMODE, AO_NOERRORUI, AO_NOSPLASHSCREEN, AO_PRELAUNCH) change nothing here */
static HRESULT STDMETHODCALLTYPE aam_app(WxAam *t, LPCWSTR aumid, LPCWSTR args, int options, DWORD *pid)
{
    (void)t;
    if (pid) {
        *pid = 0;
    }
    if (!aumid || !pid) {
        return E_INVALIDARG;
    }
    wx_log_w("ActivateApplication ", aumid);
    L("[exec]   options 0x%x", options);
    return wx_activate(aumid, 0, L"", args ? args : L"", 0, NULL, pid);
}
static HRESULT aam_items(LPCWSTR aumid, IShellItemArray *a, int kind, LPCWSTR verb, DWORD *pid)
{
    WCHAR **items;
    int n = 0;
    HRESULT hr;
    if (pid) {
        *pid = 0;
    }
    if (!aumid || !a || !pid) {
        return E_INVALIDARG;
    }
    wx_log_w(kind == 3 ? "ActivateForFile " : "ActivateForProtocol ", aumid);
    items = wx_items(a, kind, &n);
    hr = n ? wx_activate(aumid, kind, verb && *verb ? verb : L"open", L"", n, items, pid) : E_INVALIDARG;
    wx_free_items(items, n);
    return hr;
}
static HRESULT STDMETHODCALLTYPE aam_file(WxAam *t, LPCWSTR aumid, IShellItemArray *a, LPCWSTR verb, DWORD *pid)
{
    (void)t;
    return aam_items(aumid, a, 3, verb, pid);
}
static HRESULT STDMETHODCALLTYPE aam_proto(WxAam *t, LPCWSTR aumid, IShellItemArray *a, DWORD *pid)
{
    (void)t;
    return aam_items(aumid, a, 4, NULL, pid);
}
static const WxAamVtbl wx_aam_vt = {aam_qi, aam_addref, aam_release, aam_app, aam_file, aam_proto};
static WxAam wx_aam = {&wx_aam_vt};
static HRESULT STDMETHODCALLTYPE aamf_create(IClassFactory *t, IUnknown *outer, REFIID r, void **o)
{
    (void)t;
    *o = NULL;
    if (outer) {
        return CLASS_E_NOAGGREGATION;
    }
    return aam_qi(&wx_aam, r, o);
}
static const IClassFactoryVtbl wx_aamf_vt = {cf_qi, cf_addref, cf_release, aamf_create, cf_lock};
static IClassFactory wx_aamf = {&wx_aamf_vt};

/* the class objects live on one MTA thread for the broker's lifetime */
static DWORD WINAPI wx_com_thread(LPVOID x)
{
    DWORD cookie = 0;
    HRESULT hr;
    WCHAR root[MAX_PATH];
    GUID clsid;
    (void)x;
    MultiByteToWideChar(CP_ACP, 0, g_broker_root, -1, root, MAX_PATH);
    wxr_handler_clsid(root, &clsid);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = CoRegisterClassObject(&clsid, (IUnknown *)&wx_cf, CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &cookie);
    L("[exec] shell activation handler registered (0x%08lX)", (unsigned long)hr);
    hr = CoRegisterClassObject(&WX_CLSID_AAM, (IUnknown *)&wx_aamf, CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &cookie);
    L("[exec] ApplicationActivationManager registered (0x%08lX)", (unsigned long)hr);
    Sleep(INFINITE);
    return 0;
}
static void wx_exec_start(void)
{
    CloseHandle(CreateThread(NULL, 0, wx_com_thread, NULL, 0, NULL));
}
