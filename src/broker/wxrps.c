/* wxrps.c - DllGetClassObject / DllCanUnloadNow of the proxy/stub DLL (Layer\wxrps.dll) for the interfaces in
   wxrps.idl: the dlldata that MIDL would write (as Own...), and the factory that hands out proxies and stubs. */
#define ENTRY_PREFIX Own
#include <rpcproxy.h>
EXTERN_PROXY_FILE(wxrps)
/* the DLL's CLSID: IApplicationActivationManager's IID, as wxr sync registers it (widl sorts the stub list by name,
   so GET_DLL_CLSID, its first entry, is not that) */
EXTERN_C const IID IID_IWxrApplicationActivationManager;
#define WXRPS_CLSID (&IID_IWxrApplicationActivationManager)
PROXYFILE_LIST_START
REFERENCE_PROXY_FILE(wxrps), PROXYFILE_LIST_END DLLDATA_ROUTINES(aProxyFileList, WXRPS_CLSID)

/* Win7's ole32 finds a proxy/stub DLL only through the registry (HKCR\CLSID\{ps}\InprocServer32): a class object
   registered in the process is not looked at, and a Win10 proxy DLL loaded by ole32 itself is not bound by the layer
   (its stub faulted). So the layer maps the interfaces of the services the broker hosts to this DLL's CLSID (wxr sync
   registers it; ps_map_oop), and this factory serves its own interfaces and asks the layer for the others:
   WxrPSFactory(iid) gives the Win10 proxy DLL's factory (OneCoreCommonProxyStub.dll), loaded by the layer. */
typedef HRESULT(WINAPI *PWxrPSFactory_)(REFIID, IPSFactoryBuffer **);
static HRESULT hub_other(REFIID iid, IPSFactoryBuffer **f)
{
    static PWxrPSFactory_ get;
    *f = NULL;
    if (!get) {
        HMODULE m = GetModuleHandleA("wxrsys.dll");
        get = m ? (PWxrPSFactory_)GetProcAddress(m, "WxrPSFactory") : NULL;
    }
    return get ? get(iid, f) : E_NOINTERFACE;
}
static IPSFactoryBuffer *hub_own(void)
{
    static IPSFactoryBuffer *own;
    if (!own) {
        OwnDllGetClassObject(WXRPS_CLSID, &IID_IPSFactoryBuffer, (void **)&own);
    }
    return own;
}
static HRESULT STDMETHODCALLTYPE hub_qi(IPSFactoryBuffer *t, REFIID iid, void **o)
{
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IPSFactoryBuffer)) {
        *o = t;
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE hub_addref(IPSFactoryBuffer *t)
{
    (void)t;
    return 2;
}
static ULONG STDMETHODCALLTYPE hub_release(IPSFactoryBuffer *t)
{
    (void)t;
    return 1;
}
static HRESULT STDMETHODCALLTYPE hub_proxy(IPSFactoryBuffer *t, IUnknown *outer, REFIID iid, IRpcProxyBuffer **pb,
                                           void **ppv)
{
    IPSFactoryBuffer *own = hub_own(), *f;
    HRESULT hr = own ? own->lpVtbl->CreateProxy(own, outer, iid, pb, ppv) : E_NOINTERFACE;
    (void)t;
    if (FAILED(hr) && SUCCEEDED(hub_other(iid, &f)) && f) {
        hr = f->lpVtbl->CreateProxy(f, outer, iid, pb, ppv);
        f->lpVtbl->Release(f);
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE hub_stub(IPSFactoryBuffer *t, REFIID iid, IUnknown *server, IRpcStubBuffer **sb)
{
    IPSFactoryBuffer *own = hub_own(), *f;
    HRESULT hr = own ? own->lpVtbl->CreateStub(own, iid, server, sb) : E_NOINTERFACE;
    (void)t;
    if (FAILED(hr) && SUCCEEDED(hub_other(iid, &f)) && f) {
        hr = f->lpVtbl->CreateStub(f, iid, server, sb);
        f->lpVtbl->Release(f);
    }
    return hr;
}
static IPSFactoryBufferVtbl hub_vtbl = {hub_qi, hub_addref, hub_release, hub_proxy, hub_stub};
static IPSFactoryBuffer hub = {&hub_vtbl};
HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void **ppv)
{
    if (!IsEqualGUID(clsid, WXRPS_CLSID)) {
        return OwnDllGetClassObject(clsid, iid, ppv);
    }
    return hub_qi(&hub, iid, ppv);
}
/* the layer's proxies may be in use any time: stays loaded */
HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}

/* HSTRING across a process (IInspectable::GetRuntimeClassName): on Windows 10 combase marshals it; here this DLL's
   proxy and stub do, both sides alike: 4-byte aligned, the length in WCHARs, then the WCHARs. The strings are made
   with the process's own WindowsCreateString (VxKex). */
typedef void *WxrHStr;
typedef HRESULT(WINAPI *PCreate_)(const WCHAR *, UINT32, WxrHStr *);
typedef const WCHAR *(WINAPI *PRaw_)(WxrHStr, UINT32 *);
typedef HRESULT(WINAPI *PDelete_)(WxrHStr);
static PCreate_ s_create;
static PRaw_ s_raw;
static PDelete_ s_delete;
static int hstr_init(void)
{
    if (!s_raw) {
        HMODULE m = LoadLibraryA("api-ms-win-core-winrt-string-l1-1-0.dll");
        if (m) {
            s_create = (PCreate_)GetProcAddress(m, "WindowsCreateString");
            s_delete = (PDelete_)GetProcAddress(m, "WindowsDeleteString");
            s_raw = (PRaw_)GetProcAddress(m, "WindowsGetStringRawBuffer");
        }
    }
    return s_create && s_delete && s_raw;
}
#define WXR_ALIGN4(x) (((x) + 3) & ~(ULONG_PTR)3)
static const WCHAR *hstr_get(WxrHStr s, UINT32 *n)
{
    const WCHAR *w = s && hstr_init() ? s_raw(s, n) : NULL;
    if (!w) {
        *n = 0;
    }
    return w;
}
ULONG __RPC_USER HSTRING_UserSize(ULONG *flags, ULONG start, WxrHStr *s)
{
    UINT32 n = 0;
    (void)flags;
    hstr_get(*s, &n);
    return (ULONG)WXR_ALIGN4(start) + 4 + n * 2;
}
unsigned char *__RPC_USER HSTRING_UserMarshal(ULONG *flags, unsigned char *buf, WxrHStr *s)
{
    UINT32 n = 0;
    const WCHAR *w = hstr_get(*s, &n);
    (void)flags;
    buf = (unsigned char *)WXR_ALIGN4((ULONG_PTR)buf);
    *(ULONG *)buf = n;
    if (n) {
        memcpy(buf + 4, w, n * 2);
    }
    return buf + 4 + n * 2;
}
unsigned char *__RPC_USER HSTRING_UserUnmarshal(ULONG *flags, unsigned char *buf, WxrHStr *s)
{
    ULONG n;
    (void)flags;
    buf = (unsigned char *)WXR_ALIGN4((ULONG_PTR)buf);
    n = *(ULONG *)buf;
    *s = NULL;
    if (n && hstr_init()) {
        s_create((const WCHAR *)(buf + 4), n, s);
    }
    return buf + 4 + n * 2;
}
void __RPC_USER HSTRING_UserFree(ULONG *flags, WxrHStr *s)
{
    (void)flags;
    if (*s && hstr_init()) {
        s_delete(*s);
    }
    *s = NULL;
}
