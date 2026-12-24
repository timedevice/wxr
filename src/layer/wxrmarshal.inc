/* wxrmarshal.inc - marshaling: Win10 proxy/stubs registered in-process, storage items passed by value, tracing. Included by wxrsys.c. */
/* ---- marshaling trace (WinRT interfaces cross apartments inside Application.Start) ---- */
#define OLE_FWD(name) (f ? f : (f = (void *)GetProcAddress(ole32_mod(), name)))
/* Proxy/stubs for Win10-private interfaces: Win10 registers them under HKCR\Interface\{iid}\ProxyStubClsid32, Win7
   has no entry (REGDB_E_IIDNOTREG). Registered in-process instead: CoRegisterPSClsid + the PSFactoryBuffer class
   object from the Win10 proxy DLL (g_comcls), once per apartment, before any marshal or unmarshal. */
static const struct {
    GUID iid;
    GUID ps;
} g_w10ps[] = {
        /* IStorageQueryItemArray -> OneCoreUAPCommonProxyStub.dll */
        {{0xAC736759, 0x22C6, 0x4DBA, {0xB0, 0x9E, 0x04, 0xFD, 0x18, 0x89, 0x34, 0x8F}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}},
};
static void ps_map_oop(void);
static void ps_ensure(void)
{
    static DWORD tls = TLS_OUT_OF_INDEXES;
    static LONG mta_done;
    typedef HRESULT(WINAPI * GAT)(APTTYPE *, APTTYPEQUALIFIER *);
    typedef HRESULT(WINAPI * RCO)(REFCLSID, IUnknown *, DWORD, DWORD, DWORD *);
    typedef HRESULT(WINAPI * RPS)(REFIID, REFCLSID);
    static GAT gat;
    static RCO rco;
    static RPS rps;
    APTTYPE t;
    APTTYPEQUALIFIER q;
    unsigned i;

    if (tls == TLS_OUT_OF_INDEXES) {
        DWORD n = TlsAlloc();
        if (InterlockedCompareExchange((LONG *)&tls, (LONG)n, (LONG)TLS_OUT_OF_INDEXES) != (LONG)TLS_OUT_OF_INDEXES) {
            TlsFree(n);
        }
    }
    if (TlsGetValue(tls)) {
        return;
    }
    TlsSetValue(tls, (void *)1);
    if (!gat) {
        gat = (GAT)GetProcAddress(ole32_mod(), "CoGetApartmentType");
        rco = (RCO)GetProcAddress(ole32_mod(), "CoRegisterClassObject");
        rps = (RPS)GetProcAddress(ole32_mod(), "CoRegisterPSClsid");
    }
    if (!gat || !rco || !rps || FAILED(gat(&t, &q))) {
        TlsSetValue(tls, NULL);
        return;
    }
    /* MTA / NA: one registration serves them */
    if (t != APTTYPE_STA && t != APTTYPE_MAINSTA && InterlockedExchange(&mta_done, 1)) {
        return;
    }
    for (i = 0; i < sizeof g_w10ps / sizeof g_w10ps[0]; i++) {
        static const GUID iunk = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
        IUnknown *cf = NULL;
        DWORD cookie = 0;
        HRESULT h1, h2 = E_FAIL, h3;
        h1 = com_inproc(&g_w10ps[i].ps, NULL, &iunk, (void **)&cf, 1);
        if (SUCCEEDED(h1) && cf) {
            h2 = rco(&g_w10ps[i].ps, cf, CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &cookie);
            cf->lpVtbl->Release(cf);
        }
        h3 = rps(&g_w10ps[i].iid, &g_w10ps[i].ps);
        {
            char a[48];
            guid_str(&g_w10ps[i].iid, a);
            slog("[marshal] Win10 proxy/stub for %s (apt %d): class 0x%08lX, register 0x%08lX, PSClsid 0x%08lX", a,
                 (int)t, (unsigned long)h1, (unsigned long)h2, (unsigned long)h3);
        }
    }
    ps_map_oop();
}
/* Proxy/stubs for the interfaces of the services the broker hosts (wxroop.inc). Win7's ole32 finds a proxy DLL only
   through the registry, and one it loads itself is not bound by the layer; so every such interface is mapped to
   Layer\wxrps.dll (registered by wxr sync), whose factory serves IInspectable and IActivationFactory itself and asks
   WxrPSFactory for the rest: the Win10 proxy DLL's factory, loaded here when an interface is first marshaled.
   Mapped in every apartment (ps_ensure). */
static const GUID g_wxrps_clsid = {0x2E941141, 0x7F97, 0x4756, {0xBA, 0x1D, 0x9D, 0xEC, 0xDE, 0x89, 0x4A, 0x3D}};
static const struct {
    GUID iid;
    GUID ps; /* the Win10 proxy DLL's PSFactoryBuffer (g_comcls); GUID_NULL: wxrps.dll's own */
    int all; /* every interface of that proxy DLL is a service's (ps_learn) */
} g_oopps[] = {
        /* IAsyncInfo: wxrps.dll's own */
        {{0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, {0}, 0},
        /* IInspectable and IActivationFactory (every WinRT proxy delegates to them) */
        {{0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}}, {0}, 0},
        {{0x00000035, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}}, {0}, 0},
        /* ITokenBrokerInternalStatics -> OneCoreCommonProxyStub.dll: all of its ~310 interfaces, since the service's methods
           hand back WinRT async operations and collections (IAsyncOperation<IVectorView<WebAccount>>...) proxied there */
        {{0x07650A66, 0x66EA, 0x489D, {0xAA, 0x90, 0x0D, 0xAB, 0xC7, 0x5F, 0x35, 0x67}},
         {0xA6FF50C0, 0x56C0, 0x71CA, {0x57, 0x32, 0xBE, 0xD3, 0x03, 0xA5, 0x96, 0x28}}, 1},
        /* IWamProviderRegistrationStatics (the same service and proxy DLL): what an app's WebAuthenticationCoreManager
           asks first, to find an account provider */
        {{0xE60E20A2, 0x87A0, 0x4B34, {0x85, 0x02, 0xEE, 0x3B, 0x8F, 0xB4, 0xEC, 0x16}},
         {0xA6FF50C0, 0x56C0, 0x71CA, {0x57, 0x32, 0xBE, 0xD3, 0x03, 0xA5, 0x96, 0x28}}, 1},
        /* IImmersiveAccountsSettings -> Windows.AccountsControl.dll (its own proxy). The pane registers itself as the
           window's service and its worker thread gets it back as a cross-apartment proxy, then asks it for
           IAccountsSettingsPaneInternal {6355CDFB}: a remote QI, which needs that interface's proxy too (all of them) */
        {{0x82CFE484, 0x6292, 0x4C11, {0x82, 0x60, 0xB3, 0x68, 0x17, 0x03, 0x1C, 0x9B}},
         {0x82800303, 0x1F33, 0x402D, {0xB8, 0x32, 0x05, 0x2E, 0x23, 0xE9, 0xB7, 0xF9}}, 1},
        /* the shell's modal launch (wxrmodal.inc): the caller's args object goes to the app, whose activation asks it for
           the activated event args interfaces (-> OneCoreUAPCommonProxyStub.dll, which proxies ~3600 interfaces: only these
           are mapped); AccountsControlHost asks it for IViewOperationActivatedEventArgs {BCD979D9} (->
           Windows.AccountsControl.dll, all of its interfaces, which the args hand out). IActivatedEventArgs, ...WithUser,
           IInitializeActivatedEventArgs, IActivatedEventArgsInternal, ILaunchActivatedEventArgs(2),
           IApplicationViewActivatedEventArgs, IPrelaunchActivatedEventArgs, IViewSwitcherProvider, ISplashScreen */
        {{0xCF651713, 0xCD08, 0x4FD8, {0xB6, 0x97, 0xA2, 0x81, 0xB6, 0x54, 0x4E, 0x2E}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0x1CF09B9E, 0x9962, 0x4936, {0x80, 0xFF, 0xAF, 0xC8, 0xE8, 0xAE, 0x5C, 0x8C}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0x99FC44E3, 0xCE9A, 0x4284, {0xBF, 0x04, 0x76, 0x33, 0x1D, 0x1B, 0x17, 0x88}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0xEB97821F, 0xF2B3, 0x4129, {0xA7, 0x36, 0x1C, 0xBA, 0xDD, 0xA8, 0x65, 0xE8}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0xFBC93E26, 0xA14A, 0x4B4F, {0x82, 0xB0, 0x33, 0xBE, 0xD9, 0x20, 0xAF, 0x52}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0x0FD37EBC, 0x9DC9, 0x46B5, {0x9A, 0xCE, 0xBD, 0x95, 0xD4, 0x56, 0x53, 0x45}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0x930CEF4B, 0xB829, 0x40FC, {0x88, 0xF4, 0x85, 0x13, 0xE8, 0xA6, 0x47, 0x38}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0x0C44717B, 0x19F7, 0x48D6, {0xB0, 0x46, 0xCF, 0x22, 0x82, 0x6E, 0xAA, 0x74}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0x33F288A6, 0x5C2C, 0x4D27, {0xBA, 0xC7, 0x75, 0x36, 0x08, 0x8F, 0x12, 0x19}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0xCA4D975C, 0xD4D6, 0x43F0, {0x97, 0xC0, 0x08, 0x33, 0xC6, 0x39, 0x1C, 0x24}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        /* IWebAccountProviderOperation (and the token/report operations the provider's executor calls): OneCoreCommonProxyStub.dll, as the token broker's */
        {{0x6D5D2426, 0x10B1, 0x419A, {0xA4, 0x4E, 0xF9, 0xC5, 0x16, 0x15, 0x74, 0xE6}},
         {0xA6FF50C0, 0x56C0, 0x71CA, {0x57, 0x32, 0xBE, 0xD3, 0x03, 0xA5, 0x96, 0x28}}, 1},
        /* IWebAccountProviderActivatedEventArgs: the sign-in window (src\msa\ui) asks the caller's args object for the operation */
        {{0x72B71774, 0x98EA, 0x4CCF, {0x97, 0x52, 0x46, 0xD9, 0x05, 0x10, 0x04, 0xF1}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        {{0xBCD979D9, 0x49DE, 0x4E1F, {0x86, 0x03, 0xF1, 0xFB, 0x99, 0x6F, 0x05, 0xC4}},
         {0x82800303, 0x1F33, 0x402D, {0xB8, 0x32, 0x05, 0x2E, 0x23, 0xE9, 0xB7, 0xF9}}, 1},
        /* ISignInStateManager (Windows.System.Internal.UserManager, the UserManager service) -> usermgrproxy.dll, which
           proxies the service's 60-odd interfaces (Windows.System.IUser...): all of them, from the DLL's own list */
        {{0x100EB64B, 0xB24C, 0x4C38, {0x89, 0x64, 0x72, 0x0D, 0x92, 0x6D, 0x05, 0xA4}},
         {0x1BAC8681, 0x2965, 0x4FFC, {0x92, 0xD1, 0x17, 0x0C, 0xA4, 0x09, 0x9E, 0x01}}, 1},
        /* IBuffer (all of WinTypes.dll's proxies: the async operations, collections and streams the provider passes), IByteSeeker/Reader/Writer, IClosable */
        {{0x905A0FE0, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0x905A0FE1, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0x905A0FE2, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0x905A0FE6, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0x30D5A829, 0x7FA4, 0x4026, {0x83, 0xBB, 0xD7, 0x5B, 0xAE, 0x4E, 0xA9, 0x9E}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 0},
        /* IAsyncAction: a worker thread uses an object of the UI thread and gets the operation back through a proxy
           (Paint 3D's save: BitmapEncoder.FlushAsync) */
        {{0x5A648006, 0x843A, 0x4DA9, {0x86, 0x5B, 0x9D, 0x26, 0xE5, 0xDF, 0xAD, 0x7B}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        /* a map of strings: IMapView, IMap, IIterable, IIterator, IKeyValuePair<String, String>. The account provider's lookup
           sends one to the token broker (a request's properties) before any buffer has crossed, so before the rest of WinTypes.dll is learned */
        {{0xAC7F26F2, 0xFEB7, 0x5B2A, {0x8A, 0xC4, 0x34, 0x5B, 0xC6, 0x2C, 0xAE, 0xDE}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0xF6D1F700, 0x49C2, 0x52AE, {0x81, 0x54, 0x82, 0x6F, 0x99, 0x08, 0x77, 0x3C}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0xE9BDAAF0, 0xCBF6, 0x5C72, {0xBE, 0x90, 0x29, 0xCB, 0xF3, 0xA1, 0x31, 0x9B}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0x05EB86F1, 0x7140, 0x5517, {0xB8, 0x8D, 0xCB, 0xAE, 0xBE, 0x57, 0xE6, 0xB1}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        {{0x60310303, 0x49C5, 0x52E6, {0xAB, 0xC6, 0xA9, 0xB3, 0x6E, 0xCC, 0xC7, 0x16}},
         {0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}}, 1},
        /* IRandomAccessStreamReference: the serialized token response the provider's task writes back (OneCoreUAP...) */
        {{0x33EE3134, 0x1DD6, 0x4E3A, {0x80, 0x67, 0xD1, 0xC1, 0x62, 0xE8, 0x64, 0x2B}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        /* what TokenBroker hands back to a background provider IContractBrokerBaseTrustAccessibleServer (marshaled by the broker): OneCoreUAPCommonProxyStub.dll */
        {{0x98FBA1B6, 0x2909, 0x418D, {0x9E, 0xCF, 0xC2, 0x16, 0x00, 0xFA, 0x78, 0x22}},
         {0x95E15D0A, 0x66E6, 0x93D9, {0xC5, 0x3C, 0x76, 0xE6, 0x21, 0x9D, 0x33, 0x41}}, 0},
        /* the UserManager class's factory interface that WebAccountProviderTriggerDetails and others ask for first (same DLL) */
        {{0x252E7F79, 0xACFA, 0x4EA2, {0x9A, 0x7E, 0xFA, 0x27, 0xA8, 0xA4, 0xD3, 0xD9}},
         {0x1BAC8681, 0x2965, 0x4FFC, {0x92, 0xD1, 0x17, 0x0C, 0xA4, 0x09, 0x9E, 0x01}}, 1},
        /* IUserManagerStatics6: the factory Web.Core asks for after a sign-in (SetAccountPictureInDataStore); unchecked there,
           so a failed activation crashed the caller */
        {{0xE3EF19AE, 0x1599, 0x4FC8, {0xBE, 0xB1, 0x66, 0x16, 0xF6, 0x2A, 0xD0, 0x7A}},
         {0x1BAC8681, 0x2965, 0x4FFC, {0x92, 0xD1, 0x17, 0x0C, 0xA4, 0x09, 0x9E, 0x01}}, 1},
};
/* The interfaces of a proxy DLL marked "all", learned from the DLL itself when its factory is first loaded: a MIDL
   PSFactoryBuffer (CStdPSFactoryBuffer: vtable, refcount, then the ProxyFileInfo list) lists every interface it proxies,
   which is what its DllRegisterServer writes under Interface\{iid}. Each is then mapped to wxrps.dll like the table's,
   here and in every apartment mapped later. */
/* MIDL's ProxyFileInfo and CInterfaceStubVtbl (rpcproxy.h), the fields read here */
typedef struct {
    const void *pProxyVtblList;
    const void *const *pStubVtblList; /* CInterfaceStubVtbl *[] */
    const void *pNamesArray;
    const void *pDelegatedIIDs;
    const void *pIIDLookupRtn;
    unsigned short TableSize;
} PsFileInfo_;
typedef struct {
    const IID *piid; /* CInterfaceStubHeader.piid */
} PsStubVtbl_;static struct {
    GUID iid;
    const GUID *ps;
} g_psdyn[4096]; /* OneCoreCommonProxyStub (~313) + OneCoreUAPCommonProxyStub (~781) + the others */
static volatile LONG g_psdyn_n, g_psdyn_lock;
/* Unmarshal classes of those proxy DLLs: objects that marshal themselves (IMarshal) name a class the receiving side
   creates in-process, and Win7's ole32 looks for it only among registered class objects and in the registry. Registered
   as class objects once the DLL's interfaces are learned, in that apartment and in every one mapped later. */
static const struct {
    GUID ps, cls;
} g_psumc[] = {
        /* usermgrproxy.dll: UserMarshal (Windows.System.User) */
        {{0x1BAC8681, 0x2965, 0x4FFC, {0x92, 0xD1, 0x17, 0x0C, 0xA4, 0x09, 0x9E, 0x01}},
         {0x99B29D3B, 0x368A, 0x4BE6, {0xB6, 0x75, 0x80, 0x5A, 0x69, 0x11, 0x44, 0x97}}},
        /* WinTypes.dll: CBufferProxy, an IBuffer handed to a stream of another process (it crosses by value) */
        {{0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}},
         {0xF6C29334, 0x47DC, 0x4397, {0x91, 0x50, 0xF5, 0x49, 0xCF, 0x1D, 0x48, 0x61}}},
        /* WinTypes.dll: boxed values (PropertyValue) and ValueSet, which cross by value too */
        {{0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}},
         {0x41FD88F7, 0xF295, 0x4D39, {0x91, 0xAC, 0xA8, 0x5F, 0x31, 0x49, 0xA0, 0x5B}}},
        {{0x11659A23, 0x5884, 0x4D1B, {0x9C, 0xF6, 0x67, 0xD6, 0xF4, 0xF9, 0x0B, 0x36}},
         {0xF1C46D71, 0xB791, 0x4110, {0x8D, 0x5C, 0x71, 0x08, 0xF2, 0x2C, 0x10, 0x10}}},
};
static void ps_register_umc(void)
{
    typedef HRESULT(WINAPI * RCO)(REFCLSID, IUnknown *, DWORD, DWORD, LPDWORD);
    static const GUID iunk = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    RCO rco = (RCO)GetProcAddress(ole32_mod(), "CoRegisterClassObject");
    unsigned i;
    LONG k;
    for (i = 0; rco && i < sizeof g_psumc / sizeof g_psumc[0]; i++) {
        IUnknown *cf = NULL;
        DWORD cookie = 0;
        HRESULT h;
        for (k = 0; k < g_psdyn_n && !IsEqualGUID(g_psdyn[k].ps, &g_psumc[i].ps); k++) {
        }
        if (k == g_psdyn_n) {
            continue; /* that DLL's interfaces are not used in this process */
        }
        h = com_inproc(&g_psumc[i].cls, NULL, &iunk, (void **)&cf, 1);
        if (SUCCEEDED(h) && cf) {
            h = rco(&g_psumc[i].cls, cf, CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &cookie);
            cf->lpVtbl->Release(cf);
        }
        {
            char a[48];
            guid_str(&g_psumc[i].cls, a);
            slog("[marshal] unmarshal class %s registered: 0x%08lX", a, (unsigned long)h);
        }
    }
}
static int ps_in_module(HMODULE m, const void *p)
{
    HMODULE o = NULL;
    return p && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)p, &o) &&
           o == m;
}
static void ps_learn(IPSFactoryBuffer *f, const GUID *ps, HMODULE m)
{
    typedef HRESULT(WINAPI * RPS)(REFIID, REFCLSID);
    RPS rps = (RPS)GetProcAddress(ole32_mod(), "CoRegisterPSClsid");
    const PsFileInfo_ *const *files = ((const PsFileInfo_ *const **)f)[2];
    int i, j, added = 0;
    LONG k;
    if (!ps_in_module(m, files)) {
        return;
    }
    while (InterlockedExchange(&g_psdyn_lock, 1)) {
        Sleep(0);
    }
    /* the list ends with NULL; the bound only guards against a bad list (OneCoreUAPCommonProxyStub.dll has ~350 files) */
    for (i = 0; i < 4096 && files[i] && ps_in_module(m, files[i]); i++) {
        const PsStubVtbl_ *const *stubs = (const PsStubVtbl_ *const *)files[i]->pStubVtblList;
        for (j = 0; ps_in_module(m, stubs) && j < files[i]->TableSize && stubs[j] && ps_in_module(m, stubs[j]); j++) {
            const IID *iid = stubs[j]->piid;
            if (!ps_in_module(m, iid)) {
                continue;
            }
            for (k = 0; k < g_psdyn_n && !IsEqualGUID(&g_psdyn[k].iid, iid); k++) {
            }
            if (k < g_psdyn_n) {
                continue;
            }
            if (g_psdyn_n >= (LONG)(sizeof g_psdyn / sizeof g_psdyn[0])) {
                static volatile LONG full;
                if (!InterlockedExchange(&full, 1)) {
                    slog("[marshal] proxy table full (%u): interfaces left unmapped", (unsigned)g_psdyn_n);
                }
                continue;
            }
            g_psdyn[g_psdyn_n].iid = *iid;
            g_psdyn[g_psdyn_n].ps = ps;
            InterlockedIncrement(&g_psdyn_n);
            if (rps) {
                rps(iid, &g_wxrps_clsid);
            }
            added++;
        }
    }
    InterlockedExchange(&g_psdyn_lock, 0);
    if (added) {
        ps_register_umc();
        char a[48];
        guid_str(ps, a);
        slog("[marshal] %d interfaces of proxy %s mapped to wxrps.dll (from the DLL's own list)", added, a);
    }
}/* run by ps_ensure, once per apartment: costs a table entry per interface, nothing is loaded until one is marshaled */
static void ps_map_oop(void)
{
    typedef HRESULT(WINAPI * RPS)(REFIID, REFCLSID);
    RPS rps = (RPS)GetProcAddress(ole32_mod(), "CoRegisterPSClsid");
    unsigned i;
    for (i = 0; rps && i < sizeof g_oopps / sizeof g_oopps[0]; i++) {
        HRESULT h = rps(&g_oopps[i].iid, &g_wxrps_clsid);
        if (FAILED(h)) {
            char a[48];
            guid_str(&g_oopps[i].iid, a);
            slog("[marshal] service proxy/stub for %s: CoRegisterPSClsid 0x%08lX", a, (unsigned long)h);
        }
    }
    for (i = 0; rps && i < (unsigned)g_psdyn_n; i++) {
        rps(&g_psdyn[i].iid, &g_wxrps_clsid);
    }
    if (g_psdyn_n) {
        ps_register_umc();
    }
}
/* Win10's proxies say NDR 6.3 or 10.0 (MIDL_STUB_DESC.Version 0x60003 / 0xA0000: what they were built for at least);
   Win7's rpcrt4 takes up to 0x60002 and refuses the call with RPC_X_WRONG_STUB_VERSION. The stub descriptors of a Win10 proxy DLL
   are set to 0x60002 once, when the layer binds the DLL (wxr_bind) or first hands out its factory; a format Win7's NDR engine does not know would
   still fail that call. Found by shape in the DLL's data: Version at +0x4C, MIDLVersion 8.x at +0x58, pFormatTypes
   (+0x40) inside the DLL. */
static void ndr_sysh_install(void);
static void ndr_compat(HMODULE m)
{
    static HMODULE done[64];
    static LONG ndone;
    BYTE *b = (BYTE *)m;
    IMAGE_NT_HEADERS *nt;
    IMAGE_SECTION_HEADER *sec;
    ULONG_PTR lo = (ULONG_PTR)m, hi;
    int i, n = 0;
    LONG k;
    for (k = 0; k < ndone && k < 64; k++) {
        if (done[k] == m) {
            return;
        }
    }
    k = InterlockedIncrement(&ndone) - 1;
    if (k < 64) {
        done[k] = m;
    }
    nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    hi = lo + nt->OptionalHeader.SizeOfImage;
    sec = IMAGE_FIRST_SECTION(nt);
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        BYTE *p = b + sec[i].VirtualAddress, *e = p + sec[i].Misc.VirtualSize;
        if (sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            continue;
        }
        for (; p + 0x60 <= e; p += 8) {
            ULONG *ver = (ULONG *)(p + 0x4C);
            ULONG_PTR fmt = *(ULONG_PTR *)(p + 0x40);
            DWORD old;
            if (*ver <= 0x60002 || *ver > 0xA0000 || (*(ULONG *)(p + 0x58) & 0xFFF00000) != 0x08000000 || fmt < lo ||
                fmt >= hi) {
                continue;
            }
            if (VirtualProtect(ver, 4, PAGE_READWRITE, &old)) {
                *ver = 0x60002;
                VirtualProtect(ver, 4, old, &old);
                n++;
            }
        }
    }
    if (n) {
        /* a Win10 RPC client or server in this process: it may pass handles ([system_handle]) */
        ndr_sysh_install();
    }
    if (n) {
        char nm[MAX_PATH] = "?";
        GetModuleFileNameA(m, nm, MAX_PATH);
        slog("[marshal] %s: %d stub descriptor(s) set to NDR 0x60002 for Win7's rpcrt4", nm, n);
    }
}
/* ---- [system_handle] for Win7's NDR64 engine ----
   Windows 8 added kernel handles as RPC parameters (MIDL [system_handle], NDR64 format FC64_SYSTEM_HANDLE 0x3C:
   {0x3C, handle type, 2 reserved, ULONG desired access}); Win8's rpcrt4 moves them over ALPC. Win7's rpcrt4 has
   no routine for 0x3C and calls a null table entry (usermgrcli.dll's UMgrQueryUserContext passes the caller's token
   to the UserManager service). The layer fills entry 0x3C of the five top-level NDR64 tables (size, marshal,
   unmarshal, free, memory size) in this process's rpcrt4. Both ends of such a call run the layer, so the wire form
   is the layer's own: 8-aligned {ULONG pid, ULONG 0, ULONG64 handle}.
     client -> server ([in]): the client's pid and handle; the server duplicates it from the client (same user) with
                              the format's access, and closes its copy when the call's parameters are freed.
     server -> client ([out]): the server duplicates it into the client (I_RpcBindingInqLocalClientPID) and sends
                              pid 0 = "already yours"; its own copy is closed when the parameters are freed.
   The tables are not exported. They are found by shape: arrays of 256 entries in rpcrt4's data, each null or
   pointing into its code, whose null pattern is that of Win7's NDR64 format set (the free tables and the conformance
   table differ at 0x71/0x72, the others are alike), in rpcrt4's order: conformance, free, embedded free, unmarshal, embedded unmarshal, marshal, embedded
   marshal, size, memory size, embedded memory size, embedded size. Anything else: nothing is patched (logged). */
static const char g_ndr64_free_mask[] = "0111111110011000111100000000000011111000000000001111111100000000"
                                        "1111111100000000110000000000000011111100000000001110010000000000"
                                        "0000000000000000000000000000000011101";
static const char g_ndr64_mask[] = "0111111110011000111100000000000011111000000000001111111100000000"
                                   "1111111100000000110000000000000011111100000000001000010000000000"
                                   "0000000000000000000000000000000011101";
#define SYSH_WIRE 16
static void sysh_raise(unsigned long code)
{
    typedef void(RPC_ENTRY * PRaise)(RPC_STATUS);
    static PRaise f;
    if (!f) {
        f = (PRaise)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "RpcRaiseException");
    }
    if (f) {
        f((RPC_STATUS)code);
    }
    RaiseException(code, EXCEPTION_NONCONTINUABLE, 0, NULL);
}
static void sysh_log(const char *what, ULONG pid, ULONG64 v, const BYTE *fmt)
{
    static volatile LONG nl;
    if (InterlockedIncrement(&nl) <= 16) {
        slog("[rpc] system_handle %s: pid %lu handle 0x%llx (type %u, access 0x%lx)", what, (unsigned long)pid,
             (unsigned long long)v, fmt[1], (unsigned long)*(const ULONG *)(fmt + 4));
    }
}
static void STDMETHODCALLTYPE sysh_size(PMIDL_STUB_MESSAGE m, BYTE *mem, const BYTE *fmt)
{
    (void)mem;
    (void)fmt;
    m->BufferLength = ((m->BufferLength + 7) & ~7u) + SYSH_WIRE;
}
static void STDMETHODCALLTYPE sysh_memsize(PMIDL_STUB_MESSAGE m, const BYTE *fmt)
{
    BYTE *p = (BYTE *)(((ULONG_PTR)m->Buffer + 7) & ~(ULONG_PTR)7);
    (void)fmt;
    if (p + SYSH_WIRE > m->BufferEnd || p < m->Buffer) {
        sysh_raise(RPC_X_BAD_STUB_DATA);
    }
    m->Buffer = p + SYSH_WIRE;
    m->MemorySize = ((m->MemorySize + 7) & ~7u) + 8;
}
static void STDMETHODCALLTYPE sysh_marshal(PMIDL_STUB_MESSAGE m, BYTE *mem, const BYTE *fmt)
{
    typedef RPC_STATUS(RPC_ENTRY * PInqPid)(RPC_BINDING_HANDLE, unsigned long *);
    static PInqPid inq;
    BYTE *p = (BYTE *)(((ULONG_PTR)m->Buffer + 7) & ~(ULONG_PTR)7);
    HANDLE h = mem ? *(HANDLE *)mem : NULL;
    ULONG pid = GetCurrentProcessId();
    ULONG64 v = (ULONG64)(ULONG_PTR)h;
    memset(m->Buffer, 0, (size_t)(p - m->Buffer));
    if (!m->IsClient && h) {
        /* [out]: handed to the client now, the server's copy is closed by sysh_free */
        unsigned long cp = 0;
        HANDLE c, d = NULL;
        if (!inq) {
            inq = (PInqPid)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "I_RpcBindingInqLocalClientPID");
        }
        if (inq && inq(m->RpcMsg->Handle, &cp) == RPC_S_OK && (c = OpenProcess(PROCESS_DUP_HANDLE, FALSE, cp))) {
            if (DuplicateHandle(GetCurrentProcess(), h, c, &d, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
                pid = 0;
                v = (ULONG64)(ULONG_PTR)d;
            }
            CloseHandle(c);
        }
    }
    if (!h) {
        pid = 0;
    }
    ((ULONG *)p)[0] = pid;
    ((ULONG *)p)[1] = 0;
    *(ULONG64 *)(p + 8) = v;
    m->Buffer = p + SYSH_WIRE;
    sysh_log(m->IsClient ? "sent" : "returned", pid, v, fmt);
}
static void STDMETHODCALLTYPE sysh_unmarshal(PMIDL_STUB_MESSAGE m, BYTE **pmem, const BYTE *fmt, BOOLEAN alloc)
{
    BYTE *p = (BYTE *)(((ULONG_PTR)m->Buffer + 7) & ~(ULONG_PTR)7);
    ULONG pid, acc = *(const ULONG *)(fmt + 4);
    ULONG64 v;
    HANDLE h = NULL;
    (void)alloc;
    if (p + SYSH_WIRE > m->BufferEnd || p < m->Buffer) {
        sysh_raise(RPC_X_BAD_STUB_DATA);
    }
    pid = ((ULONG *)p)[0];
    v = *(ULONG64 *)(p + 8);
    m->Buffer = p + SYSH_WIRE;
    if (v && !pid) {
        h = (HANDLE)(ULONG_PTR)v;
    } else if (v) {
        HANDLE src = pid == GetCurrentProcessId() ? GetCurrentProcess() : OpenProcess(PROCESS_DUP_HANDLE, FALSE, pid);
        if (!src || !DuplicateHandle(src, (HANDLE)(ULONG_PTR)v, GetCurrentProcess(), &h, acc, FALSE,
                                     acc ? 0 : DUPLICATE_SAME_ACCESS)) {
            DWORD e = GetLastError();
            slog("[rpc] system_handle from pid %lu: duplicate failed (%lu)", (unsigned long)pid, (unsigned long)e);
            if (src && src != GetCurrentProcess()) {
                CloseHandle(src);
            }
            sysh_raise(e ? e : RPC_X_BAD_STUB_DATA);
        }
        if (src != GetCurrentProcess()) {
            CloseHandle(src);
        }
    }
    if (!*pmem) {
        *pmem = (BYTE *)m->pfnAllocate(sizeof(HANDLE));
        if (!*pmem) {
            if (h) {
                CloseHandle(h);
            }
            sysh_raise(RPC_S_OUT_OF_MEMORY);
        }
    }
    *(HANDLE *)*pmem = h;
    sysh_log(m->IsClient ? "received" : "taken", pid, (ULONG64)(ULONG_PTR)h, fmt);
}
static void STDMETHODCALLTYPE sysh_free(PMIDL_STUB_MESSAGE m, BYTE *mem, const BYTE *fmt)
{
    (void)fmt;
    if (!m->IsClient && mem && *(HANDLE *)mem) {
        CloseHandle(*(HANDLE *)mem);
        *(HANDLE *)mem = NULL;
    }
}
static int ndr64_table_is(void **t, const char *mask, ULONG_PTR lo, ULONG_PTR hi)
{
    int i;
    for (i = 0; i < 256; i++) {
        int want = i < (int)sizeof g_ndr64_mask - 1 && mask[i] == '1';
        if (want ? ((ULONG_PTR)t[i] < lo || (ULONG_PTR)t[i] >= hi) : t[i] != NULL) {
            return 0;
        }
    }
    return 1;
}
static void ndr_sysh_install(void)
{
    static LONG once;
    HMODULE r = GetModuleHandleA("rpcrt4.dll");
    BYTE *b = (BYTE *)r;
    IMAGE_NT_HEADERS *nt;
    IMAGE_SECTION_HEADER *sec;
    ULONG_PTR lo = 0, hi = 0;
    void **found[11];
    int kind[11], n = 0, i, ok;
    if (!r || InterlockedExchange(&once, 1)) {
        return;
    }
    nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    sec = IMAGE_FIRST_SECTION(nt);
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            if (!lo || (ULONG_PTR)(b + sec[i].VirtualAddress) < lo) {
                lo = (ULONG_PTR)(b + sec[i].VirtualAddress);
            }
            if ((ULONG_PTR)(b + sec[i].VirtualAddress + sec[i].Misc.VirtualSize) > hi) {
                hi = (ULONG_PTR)(b + sec[i].VirtualAddress + sec[i].Misc.VirtualSize);
            }
        }
    }
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        BYTE *p = b + sec[i].VirtualAddress, *e = p + sec[i].Misc.VirtualSize;
        if (sec[i].Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE)) {
            continue;
        }
        for (; p + 256 * 8 <= e; p += 8) {
            int k = ndr64_table_is((void **)p, g_ndr64_mask, lo, hi)        ? 0
                    : ndr64_table_is((void **)p, g_ndr64_free_mask, lo, hi) ? 1
                                                                            : -1;
            if (k < 0) {
                continue;
            }
            if (n < 11) {
                found[n] = (void **)p;
                kind[n] = k;
            }
            n++;
            p += 256 * 8 - 8;
        }
    }
    /* conformance, free, embedded free (the free pattern), then the 8 others */
    ok = n == 11;
    for (i = 0; ok && i < 11; i++) {
        ok = kind[i] == (i < 3);
    }
    if (!ok) {
        slog("[rpc] system_handle: rpcrt4's NDR64 tables not recognized (%d found): not added", n);
        return;
    }
    {
        /* found[]: 1 free, 3 unmarshal, 5 marshal, 7 size, 8 memory size */
        static const int at[5] = {1, 3, 5, 7, 8};
        void *fn[5] = {(void *)sysh_free, (void *)sysh_unmarshal, (void *)sysh_marshal, (void *)sysh_size,
                       (void *)sysh_memsize};
        for (i = 0; i < 5; i++) {
            void **slot = &found[at[i]][0x3C];
            DWORD old;
            if (*slot == NULL && VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old)) {
                *slot = fn[i];
                VirtualProtect(slot, sizeof(void *), old, &old);
            }
        }
    }
    slog("[rpc] system_handle (NDR64 0x3C) added to rpcrt4's tables at +0x%llx..+0x%llx",
         (unsigned long long)((BYTE *)found[0] - b), (unsigned long long)((BYTE *)found[10] - b));
}
/* wxrps.dll's factory, for an interface it does not have itself: the Win10 proxy DLL's PSFactoryBuffer */
__declspec(dllexport) HRESULT WINAPI WxrPSFactory(REFIID iid, IPSFactoryBuffer **out)
{
    static const GUID ipsf = {0xD5F569D0, 0x593B, 0x101A, {0xB5, 0x69, 0x08, 0x00, 0x2B, 0x2D, 0xBF, 0x7A}};
    static const GUID none = {0};
    unsigned i;
    HRESULT hr = E_NOINTERFACE;
    *out = NULL;
    const GUID *ps = NULL;
    int all = 0;
    LONG k;
    for (i = 0; i < sizeof g_oopps / sizeof g_oopps[0]; i++) {
        if (IsEqualGUID(iid, &g_oopps[i].iid) && !IsEqualGUID(&g_oopps[i].ps, &none)) {
            ps = &g_oopps[i].ps;
            all = g_oopps[i].all;
            break;
        }
    }
    for (k = 0; !ps && k < g_psdyn_n; k++) {
        if (IsEqualGUID(iid, &g_psdyn[k].iid)) {
            ps = g_psdyn[k].ps;
        }
    }
    if (ps) {
        hr = com_inproc(ps, NULL, &ipsf, (void **)out, 1);
        if (SUCCEEDED(hr) && *out) {
            HMODULE m = NULL;
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)*out /* gPFactory: the proxy DLL's own data */, &m) &&
                m) {
                ndr_compat(m);
                if (all) {
                    ps_learn(*out, ps, m);
                }
            }
        }
    }
    {
        char a[48];
        guid_str(iid, a);
        slog("[marshal] proxy/stub for %s: 0x%08lX", a, (unsigned long)hr);
    }
    return hr;
}/* The broker (wxroop.inc) binds the DLL of a class an object may name for its unmarshaling (g_comcls), so that Win7's ole32,
   which creates it from the registry, gets the bound copy */
__declspec(dllexport) HRESULT WINAPI WxrBindClass(REFCLSID clsid)
{
    static const GUID iunk = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    IUnknown *cf = NULL;
    HRESULT hr = com_inproc(clsid, NULL, &iunk, (void **)&cf, 1);
    char a[48];
    if (SUCCEEDED(hr) && cf) {
        cf->lpVtbl->Release(cf);
    }
    guid_str(clsid, a);
    slog("[marshal] class %s bound: 0x%08lX", a, (unsigned long)hr);
    return hr;
}
/* Storage items by value. Win10's CStorageFile/CStorageFolder are apartment-bound and marshal through a handler that
   rebuilds the item in the receiving apartment. Here they marshal through the FTM, so the other thread got the
   original object and its calls failed with RPC_E_WRONG_THREAD. So at marshal time the item's path is recorded by
   object identity, and where the shortcut unmarshals, a fresh item for that path is made on the receiving thread
   (CreateStorageItemFromPath_FullTrustCaller, synchronous). */
static struct {
    void *ident;
    WCHAR *path;
} g_sip[128];
static int g_sip_next;
static SRWLOCK g_sip_lk = SRWLOCK_INIT;
static const GUID SIP_IID_IStorageItem = {0x4207A996, 0xCA2F, 0x42F7, {0xBD, 0xE8, 0x8B, 0x10, 0x45, 0x7A, 0x7F, 0x30}};
static FARPROC sip_fn(const char *n)
{
    HMODULE m = GetModuleHandleA("wxrsys.dll");
    FARPROC f = m ? GetProcAddress(m, n) : NULL;
    if (!f && (m = GetModuleHandleA("combase.dll"))) {
        f = GetProcAddress(m, n);
    }
    return f;
}
static void *sip_ident(IUnknown *u)
{
    static const GUID iu = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    IUnknown *i = NULL;
    if (FAILED(u->lpVtbl->QueryInterface(u, &iu, (void **)&i)) || !i) {
        return NULL;
    }
    i->lpVtbl->Release(i);
    return i;
}
static void sip_record(IUnknown *unk)
{ /* owning thread: the item's path, if it is a windows.storage item */
    void **vt = WXR_VTBL(unk);
    HMODULE mod = NULL;
    WCHAR mn[MAX_PATH] = L"";
    void *it = NULL, *hs = NULL, *id;
    int k;

    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)vt[0], &mod) ||
        !GetModuleFileNameW(mod, mn, MAX_PATH) || !wcsstr(mn, L"indows.storage.dll")) {
        return;
    }
    if (FAILED(unk->lpVtbl->QueryInterface(unk, &SIP_IID_IStorageItem, &it)) || !it) {
        return;
    }
    if (SUCCEEDED(winrt_storageitem_get_Path(it, &hs)) && hs) {
        typedef const WCHAR *(WINAPI * PRAW)(void *, UINT32 *);
        typedef HRESULT(WINAPI * PDEL)(void *);
        PRAW raw = (PRAW)sip_fn("WindowsGetStringRawBuffer");
        PDEL del = (PDEL)sip_fn("WindowsDeleteString");
        const WCHAR *p = raw ? raw(hs, NULL) : NULL;
        if (p && *p && (id = sip_ident(unk)) != NULL) {
            WCHAR *d = (WCHAR *)malloc((lstrlenW(p) + 1) * sizeof(WCHAR));
            if (d) {
                lstrcpyW(d, p);
                AcquireSRWLockExclusive(&g_sip_lk);
                for (k = 0; k < 128 && g_sip[k].ident != id; k++)
                    ;
                if (k == 128) {
                    k = g_sip_next;
                    g_sip_next = (g_sip_next + 1) % 128;
                }
                free(g_sip[k].path);
                g_sip[k].ident = id;
                g_sip[k].path = d;
                ReleaseSRWLockExclusive(&g_sip_lk);
            }
        }
        if (del) {
            del(hs);
        }
    }
    wxr_Release(it);
}
/* receiving thread: replace the original object by a fresh item for its path */
static void sip_rebuild(REFIID iid, void **ppv)
{
    typedef HRESULT(WINAPI * PCSI)(const WCHAR *, int, REFIID, void **);
    static PCSI csi;
    static int tried;
    void *id, *n = NULL;
    WCHAR p[MAX_PATH * 2] = L"";
    int k;
    HRESULT hr;
    if (!ppv || !*ppv || !(id = sip_ident((IUnknown *)*ppv))) {
        return;
    }
    AcquireSRWLockShared(&g_sip_lk);
    for (k = 0; k < 128; k++) {
        if (g_sip[k].ident == id && g_sip[k].path) {
            lstrcpynW(p, g_sip[k].path, MAX_PATH * 2);
            break;
        }
    }
    ReleaseSRWLockShared(&g_sip_lk);
    if (!p[0]) {
        return;
    }
    if (!tried) {
        HMODULE ws = GetModuleHandleW(L"windows.storage.dll");
        csi = ws ? (PCSI)GetProcAddress(ws, "CreateStorageItemFromPath_FullTrustCaller") : NULL;
        tried = 1;
    }
    if (!csi) {
        return;
    }
    hr = csi(p, 0, iid, &n);
    {
        static LONG c;
        if (InterlockedIncrement(&c) <= 40 || FAILED(hr)) {
            slog("[marshal]   storage item %ls rebuilt on thread %lu -> 0x%08lX", p, GetCurrentThreadId(),
                 (unsigned long)hr);
        }
    }
    if (SUCCEEDED(hr) && n) {
        wxr_Release(*ppv);
        *ppv = n;
    }
}
__declspec(dllexport) HRESULT WINAPI CoMarshalInterface(LPSTREAM strm, REFIID iid, IUnknown *unk, DWORD dctx,
                                                        void *dptr, DWORD flags)
{
    typedef HRESULT(WINAPI * F)(LPSTREAM, REFIID, IUnknown *, DWORD, void *, DWORD);
    static F f;
    HRESULT hr;
    char a[48];
    OLE_FWD("CoMarshalInterface");
    ps_ensure();
    hr = f(strm, iid, unk, dctx, dptr, flags);
    guid_str(iid, a);
    slog("[marshal] CoMarshalInterface(iid=%s, dctx=%lu, flags=%lx) -> 0x%08lX", a, dctx, flags, (unsigned long)hr);
    if (SUCCEEDED(hr) && unk) {
        sip_record(unk);
    }
    /* who marshals custom: its unmarshal class */
    {
        static const GUID iim = {0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
        IMarshal *m = NULL;
        GUID cls;
        char c[48], g[48];
        if (unk && SUCCEEDED(unk->lpVtbl->QueryInterface(unk, &iim, (void **)&m)) && m) {
            if (SUCCEEDED(m->lpVtbl->GetUnmarshalClass(m, iid, unk, dctx, dptr, flags, &cls))) {
                void **vt = WXR_VTBL(unk);
                HMODULE mod = NULL;
                WCHAR mn[MAX_PATH] = L"?";
                guid_str(&cls, c);
                guid_str(iid, g);
                if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       (LPCWSTR)vt[0], &mod)) {
                    GetModuleFileNameW(mod, mn, MAX_PATH);
                }
                slog("[marshal]   object vtable %ls+0x%Ix: IMarshal unmarshal class %s",
                     wcsrchr(mn, L'\\') ? wcsrchr(mn, L'\\') + 1 : mn, (ULONG_PTR)vt - (ULONG_PTR)mod, c);
            }
            m->lpVtbl->Release(m);
        }
    }
    return hr;
}
__declspec(dllexport) HRESULT WINAPI CoUnmarshalInterface(LPSTREAM strm, REFIID iid, void **ppv)
{
    typedef HRESULT(WINAPI * F)(LPSTREAM, REFIID, void **);
    static F f;
    HRESULT hr;
    char a[48];
    OLE_FWD("CoUnmarshalInterface");
    LARGE_INTEGER z;
    ULARGE_INTEGER pos;
    BYTE hdr[160] = {0};
    ULONG got = 0;
    z.QuadPart = 0;
    if (strm && SUCCEEDED(strm->lpVtbl->Seek(strm, z, STREAM_SEEK_CUR, &pos))) {
        LARGE_INTEGER back;
        strm->lpVtbl->Read(strm, hdr, sizeof hdr, &got);
        back.QuadPart = (LONGLONG)pos.QuadPart;
        strm->lpVtbl->Seek(strm, back, STREAM_SEEK_SET, NULL);
    }
    /* a bare FTM payload (mshlflags <= 4, pointer, process GUID) where an OBJREF is expected: Win10 lightweight
       handlers ({BE88F957}) unmarshal their inner object with CoUnmarshalInterface, but the marshal side wrote it
       with our CoGetStdMarshalEx (= FTM) */
    if (got >= 24 && *(DWORD *)hdr != 0x574F454D && *(DWORD *)hdr <= 4) {
        static const GUID iim0 = {0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
        IUnknown *ftm = NULL;
        IMarshal *m0 = NULL;
        HRESULT h0 = E_FAIL;
        if (SUCCEEDED(CoCreateFreeThreadedMarshaler(NULL, &ftm)) && ftm) {
            if (SUCCEEDED(ftm->lpVtbl->QueryInterface(ftm, &iim0, (void **)&m0)) && m0) {
                h0 = m0->lpVtbl->UnmarshalInterface(m0, strm, iid, ppv);
                m0->lpVtbl->Release(m0);
            }
            ftm->lpVtbl->Release(ftm);
        }
        guid_str(iid, a);
        slog("[marshal] CoUnmarshalInterface(iid=%s): bare FTM payload -> 0x%08lX", a, (unsigned long)h0);
        return h0;
    }
    /* custom OBJREF naming a shell class (CLSID_ShellItem ...): Win10 shell items marshal by value, and Win7 COM
       would create that class from Win7's registry and hand windows.storage a Win7 shell item. The unmarshaler comes
       from Win10 windows.storage instead. */
    if (got >= 48 && *(DWORD *)hdr == 0x574F454D && *(DWORD *)(hdr + 4) == 4) {
        static const GUID iim1 = {0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
        IMarshal *m1 = NULL;
        if (SUCCEEDED(com_storage_first((GUID *)(hdr + 24), NULL, &iim1, (void **)&m1)) && m1) {
            LARGE_INTEGER at;
            HRESULT h1;
            char c1[48];
            at.QuadPart = (LONGLONG)pos.QuadPart + 48;
            strm->lpVtbl->Seek(strm, at, STREAM_SEEK_SET, NULL);
            h1 = m1->lpVtbl->UnmarshalInterface(m1, strm, iid, ppv);
            m1->lpVtbl->Release(m1);
            guid_str((GUID *)(hdr + 24), c1);
            {
                static LONG k;
                if (InterlockedIncrement(&k) <= 10 || FAILED(h1)) {
                    slog("[marshal] CoUnmarshalInterface: shell class %s unmarshaled by Win10 windows.storage -> "
                         "0x%08lX",
                         c1, (unsigned long)h1);
                }
            }
            if (SUCCEEDED(h1)) {
                return h1;
            }
            {
                LARGE_INTEGER back;
                back.QuadPart = (LONGLONG)pos.QuadPart;
                strm->lpVtbl->Seek(strm, back, STREAM_SEEK_SET, NULL);
            }
        }
    }
    ps_ensure();
    hr = f(strm, iid, ppv);
    guid_str(iid, a);
    slog("[marshal] CoUnmarshalInterface(iid=%s) -> 0x%08lX", a, (unsigned long)hr);
    /* OBJREF: 'MEOW', flags, iid, then (custom) clsid */
    if (FAILED(hr) && got >= 40) {
        char c[48], o[48];
        guid_str((GUID *)(hdr + 8), o);
        guid_str((GUID *)(hdr + 24), c);
        slog("[marshal]   OBJREF sig 0x%08lX flags %lu iid %s next %s", *(DWORD *)hdr, *(DWORD *)(hdr + 4), o, c);
        {
            char hx[400];
            ULONG k, n = got < 128 ? got : 128;
            for (k = 0; k < n; k++) {
                sprintf(hx + k * 3, "%02X ", hdr[k]);
            }
            hx[n * 3] = 0;
            slog("[marshal]   bytes @%llu: %s", (unsigned long long)pos.QuadPart, hx);
        }
        /* OBJREF_CUSTOM whose unmarshaler only Win10 registers (windows.storage's StorageItem marshaler {BE88F957}):
           create it from our class table and hand it the custom data. Header = sig, flags, iid, clsid, cbExtension,
           size (48 bytes). */
        if (hr == REGDB_E_CLASSNOTREG && *(DWORD *)hdr == 0x574F454D && *(DWORD *)(hdr + 4) == 4) {
            static const GUID iim = {0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
            IMarshal *m = NULL;
            HRESULT h2 = E_FAIL;
            /* Win10 lightweight handlers (windows.storage CStorageFile) marshal through CoGetStdMarshalEx, which we
               answer with the FTM: the custom payload then starts with FTM data (mshlflags, pointer, process GUID) -
               in this process the FTM unmarshals it to the original object. */
            if (got >= 72 && *(DWORD *)(hdr + 48) <= 4) {
                IUnknown *ftm = NULL;
                if (SUCCEEDED(CoCreateFreeThreadedMarshaler(NULL, &ftm)) && ftm) {
                    if (SUCCEEDED(ftm->lpVtbl->QueryInterface(ftm, &iim, (void **)&m)) && m) {
                        LARGE_INTEGER at;
                        at.QuadPart = (LONGLONG)pos.QuadPart + 48;
                        strm->lpVtbl->Seek(strm, at, STREAM_SEEK_SET, NULL);
                        h2 = m->lpVtbl->UnmarshalInterface(m, strm, iid, ppv);
                        m->lpVtbl->Release(m);
                        m = NULL;
                    }
                    ftm->lpVtbl->Release(ftm);
                }
                slog("[marshal]   custom OBJREF with FTM payload -> FTM unmarshal 0x%08lX", (unsigned long)h2);
                if (SUCCEEDED(h2)) {
                    sip_rebuild(iid, ppv);
                    return h2;
                }
            }
            h2 = com_inproc((GUID *)(hdr + 24), NULL, &iim, (void **)&m, 0);
            if (SUCCEEDED(h2) && m) {
                LARGE_INTEGER at;
                at.QuadPart = (LONGLONG)pos.QuadPart + 48;
                strm->lpVtbl->Seek(strm, at, STREAM_SEEK_SET, NULL);
                h2 = m->lpVtbl->UnmarshalInterface(m, strm, iid, ppv);
                m->lpVtbl->Release(m);
            }
            slog("[marshal]   custom unmarshal via Win10 class %s -> 0x%08lX", c, (unsigned long)h2);
            if (SUCCEEDED(h2)) {
                hr = h2;
            }
        }
    }
    return hr;
}
__declspec(dllexport) HRESULT WINAPI CoGetMarshalSizeMax(ULONG *sz, REFIID iid, IUnknown *unk, DWORD dctx, void *dptr,
                                                         DWORD flags)
{
    typedef HRESULT(WINAPI * F)(ULONG *, REFIID, IUnknown *, DWORD, void *, DWORD);
    static F f;
    HRESULT hr;
    char a[48];
    OLE_FWD("CoGetMarshalSizeMax");
    hr = f(sz, iid, unk, dctx, dptr, flags);
    guid_str(iid, a);
    slog("[marshal] CoGetMarshalSizeMax(iid=%s) -> 0x%08lX", a, (unsigned long)hr);
    return hr;
}
__declspec(dllexport) HRESULT WINAPI CoGetInterfaceAndReleaseStream(LPSTREAM strm, REFIID iid, void **ppv)
{
    typedef HRESULT(WINAPI * F)(LPSTREAM, REFIID, void **);
    static F f;
    HRESULT hr;
    char a[48];
    OLE_FWD("CoGetInterfaceAndReleaseStream");
    /* through our CoUnmarshalInterface (shell-class / FTM fallbacks), then the stream is released */
    if (strm) {
        LARGE_INTEGER z;
        z.QuadPart = 0;
        strm->lpVtbl->Seek(strm, z, STREAM_SEEK_SET, NULL);
        hr = CoUnmarshalInterface(strm, iid, ppv);
        strm->lpVtbl->Release(strm);
        guid_str(iid, a);
        slog("[marshal] CoGetInterfaceAndReleaseStream(iid=%s) via CoUnmarshalInterface -> 0x%08lX", a,
             (unsigned long)hr);
        return hr;
    }
    ps_ensure();
    hr = f(strm, iid, ppv);
    guid_str(iid, a);
    slog("[marshal] CoGetInterfaceAndReleaseStream(iid=%s) -> 0x%08lX", a, (unsigned long)hr);
    return hr;
}
__declspec(dllexport) HRESULT WINAPI CoMarshalInterThreadInterfaceInStream(REFIID iid, IUnknown *unk, LPSTREAM *strm)
{
    typedef HRESULT(WINAPI * F)(REFIID, IUnknown *, LPSTREAM *);
    static F f;
    HRESULT hr;
    char a[48];
    OLE_FWD("CoMarshalInterThreadInterfaceInStream");
    ps_ensure();
    hr = f(iid, unk, strm);
    guid_str(iid, a);
    slog("[marshal] CoMarshalInterThreadInterfaceInStream(iid=%s) -> 0x%08lX", a, (unsigned long)hr);
    /* Win7 ole32 refuses RPC_E_WRONG_THREAD for objects that marshal themselves (Win10 CShellItem) once seen in
       another apartment; Win10 asks the object. Retry: an OBJREF_CUSTOM written from the object's own IMarshal. */
    if (hr == RPC_E_WRONG_THREAD && unk && strm) {
        static const GUID iim = {0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
        IMarshal *m = NULL;
        IStream *s = NULL;
        GUID cls;
        HRESULT h2 = E_FAIL;
        ULONG sz = 0;
        if (SUCCEEDED(unk->lpVtbl->QueryInterface(unk, &iim, (void **)&m)) && m) {
            if (SUCCEEDED(
                        h2 = m->lpVtbl->GetUnmarshalClass(m, iid, unk, MSHCTX_INPROC, NULL, MSHLFLAGS_NORMAL, &cls)) &&
                SUCCEEDED(h2 = m->lpVtbl->GetMarshalSizeMax(m, iid, unk, MSHCTX_INPROC, NULL, MSHLFLAGS_NORMAL, &sz)) &&
                SUCCEEDED(h2 = CreateStreamOnHGlobal(NULL, TRUE, &s))) {
                DWORD hdr2[2] = {0x574F454D, 4}, ext[2] = {0, 0};
                LARGE_INTEGER z, at;
                ULARGE_INTEGER end;
                z.QuadPart = 0;
                s->lpVtbl->Write(s, hdr2, 8, NULL);
                s->lpVtbl->Write(s, iid, 16, NULL);
                s->lpVtbl->Write(s, &cls, 16, NULL);
                /* size patched below */
                s->lpVtbl->Write(s, ext, 8, NULL);
                if (SUCCEEDED(
                            h2 = m->lpVtbl->MarshalInterface(m, s, iid, unk, MSHCTX_INPROC, NULL, MSHLFLAGS_NORMAL))) {
                    s->lpVtbl->Seek(s, z, STREAM_SEEK_CUR, &end);
                    ext[1] = (DWORD)(end.QuadPart - 48);
                    at.QuadPart = 40;
                    s->lpVtbl->Seek(s, at, STREAM_SEEK_SET, NULL);
                    s->lpVtbl->Write(s, ext, 8, NULL);
                    s->lpVtbl->Seek(s, z, STREAM_SEEK_SET, NULL);
                    if (*strm) {
                        (*strm)->lpVtbl->Release(*strm);
                    }
                    *strm = s;
                    s = NULL;
                    hr = S_OK;
                }
            }
            if (s) {
                s->lpVtbl->Release(s);
            }
            m->lpVtbl->Release(m);
        }
        slog("[marshal]   self-marshal retry (object IMarshal, OBJREF_CUSTOM) -> 0x%08lX (size %lu, stage %s)",
             (unsigned long)h2, sz, sz ? "MarshalInterface" : "GetUnmarshalClass/GetMarshalSizeMax");
        if (SUCCEEDED(hr)) {
            return hr;
        }
    }
    if (FAILED(hr) && unk) {
        void **vt = WXR_VTBL(unk);
        HMODULE mod = NULL;
        WCHAR mn[MAX_PATH] = L"?";
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)vt[0], &mod)) {
            GetModuleFileNameW(mod, mn, MAX_PATH);
        }
        slog("[marshal]   failed object %p: vtable %ls+0x%Ix", (void *)unk,
             wcsrchr(mn, L'\\') ? wcsrchr(mn, L'\\') + 1 : mn, (ULONG_PTR)vt - (ULONG_PTR)mod);
        log_callers("[marshal]   failed marshal caller");
    }
    return hr;
}
__declspec(dllexport) HRESULT WINAPI CoGetStandardMarshal(REFIID iid, IUnknown *unk, DWORD dctx, void *dptr,
                                                          DWORD flags, LPMARSHAL *pm)
{
    typedef HRESULT(WINAPI * F)(REFIID, IUnknown *, DWORD, void *, DWORD, LPMARSHAL *);
    static F f;
    HRESULT hr;
    char a[48];
    OLE_FWD("CoGetStandardMarshal");
    hr = f(iid, unk, dctx, dptr, flags, pm);
    guid_str(iid, a);
    slog("[marshal] CoGetStandardMarshal(iid=%s) -> 0x%08lX", a, (unsigned long)hr);
    return hr;
}
/* CoGetStdMarshalEx(outer, smexflags, &inner): WinRT objects marshal through the standard marshaler. Without Win10's
   proxy/stub registry entries a free-threaded marshaler (in-process pointers) is the practical replacement (same
   trick as wine-uwp). */
__declspec(dllexport) HRESULT WINAPI CoGetStdMarshalEx(IUnknown *outer, DWORD flags, IUnknown **inner)
{
    HRESULT hr;
    (void)flags;
    if (!inner) {
        return E_POINTER;
    }
    hr = CoCreateFreeThreadedMarshaler(outer, inner);
    slog("[marshal] CoGetStdMarshalEx -> FTM 0x%08lX", (unsigned long)hr);
    return hr;
}





