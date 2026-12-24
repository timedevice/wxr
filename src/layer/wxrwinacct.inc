/* wxrwinacct.inc - the account Windows itself was signed in with. Included by wxrsys.c.
   Windows 10's token broker (TokenBroker.dll, GetDefaultSignInAccount) asks lsass whether the Windows session belongs to a
   Microsoft or work account, then the identity store whether the local account is connected to a Microsoft account.
   Windows 7 accounts are neither, and it has neither question: the RPC failed (RPC server unavailable), and an app took
   the error for its own account being gone (the Store signed out at each start). Answered here as Windows 10 answers for a
   plain local account: no such account. */
/* LsaIdpExt {C0D930F0-B787-4124-99BC-21F0ECB642CE}, endpoint LSA_IDPEXT_ENDPOINT */
static const GUID g_lsaidp = {0xC0D930F0, 0xB787, 0x4124, {0x99, 0xBC, 0x21, 0xF0, 0xEC, 0xB6, 0x42, 0xCE}};
/* RPC_CLIENT_INTERFACE: ULONG length, then the interface's id */
static int lsaidp_is(const void *ifspec)
{
    return ifspec && IsEqualGUID((const GUID *)((const BYTE *)ifspec + 4), &g_lsaidp);
}
static LONG WINAPI lsaidp_RpcBindingBind(void *async, void *binding, void *ifspec)
{
    typedef LONG(WINAPI * F)(void *, void *, void *);
    static F f;
    if (lsaidp_is(ifspec)) {
        return 0; /* nothing to connect to: the call below does not use the binding */
    }
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "RpcBindingBind");
    }
    return f(async, binding, ifspec);
}
/* NdrClientCall3 is variadic (it reads its arguments from the stack): the ones TokenBroker.dll's calls can have are passed on */
static LONG_PTR WINAPIV lsaidp_NdrClientCall3(void *proxy, ULONG proc, void *ret, void *a1, void *a2, void *a3, void *a4,
                                              void *a5, void *a6, void *a7, void *a8, void *a9, void *a10, void *a11,
                                              void *a12)
{
    typedef LONG_PTR(WINAPIV * F)(void *, ULONG, void *, ...);
    static F f;
    /* MIDL_STUBLESS_PROXY_INFO.pStubDesc -> MIDL_STUB_DESC.RpcInterfaceInformation */
    if (proc == 5 && proxy && lsaidp_is(**(void ***)proxy)) {
        /* LsaGetSSOAccountType(binding, ULONG *type, GUID *provider): 0 = neither a Microsoft nor a work account */
        *(ULONG *)a2 = 0;
        memset(a3, 0, sizeof(GUID));
        slog("[account] LsaGetSSOAccountType: a local Windows account");
        return STATUS_SUCCESS;
    }
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "NdrClientCall3");
    }
    return f(proxy, proc, ret, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12);
}
/* TokenBroker.dll's delay imports of rpcrt4 (wxr_delay_one): the function to bind instead of p */
static FARPROC winacct_delay(HMODULE m, const char *fn, FARPROC p)
{
    if (m != GetModuleHandleA("TokenBroker.dll")) {
        return p;
    }
    return !strcmp(fn, "RpcBindingBind")   ? (FARPROC)lsaidp_RpcBindingBind
           : !strcmp(fn, "NdrClientCall3") ? (FARPROC)lsaidp_NdrClientCall3
                                           : p;
}
/* The identity store {30D49246} as IIdentityStore2 {7C0C01E3} (Windows 8+; Windows 7's IDStore.dll does not have it) */
static HRESULT STDMETHODCALLTYPE idstore2_qi(void *t, REFIID iid, void **o)
{
    static const GUID iu = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    static const GUID is2 = {0x7C0C01E3, 0xB1D3, 0x4823, {0x84, 0x41, 0xC3, 0x9E, 0x08, 0xBF, 0x02, 0xFA}};
    if (!o) {
        return E_POINTER;
    }
    *o = IsEqualGUID(iid, &iu) || IsEqualGUID(iid, &is2) ? t : NULL;
    return *o ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE idstore2_ref(void *t)
{
    (void)t;
    return 1;
}
static HRESULT STDMETHODCALLTYPE idstore2_no(void *t)
{
    (void)t;
    return E_NOTIMPL;
}
static HRESULT STDMETHODCALLTYPE idstore2_connected(void *t, BOOL *connected)
{
    (void)t;
    if (!connected) {
        return E_POINTER;
    }
    *connected = FALSE;
    return S_OK;
}
static void *g_idstore2_vt[] = {(void *)idstore2_qi, (void *)idstore2_ref, (void *)idstore2_ref,      (void *)idstore2_no,
                                (void *)idstore2_no, (void *)idstore2_no,  (void *)idstore2_connected};
static struct {
    void **vt;
} g_idstore2 = {g_idstore2_vt};
/* CoCreateInstance: 1 when the class was asked for as IIdentityStore2 (any other interface goes to Windows 7's own) */
static int idstore2_create(REFCLSID clsid, REFIID iid, void **o)
{
    static const GUID ids = {0x30D49246, 0xD217, 0x465F, {0xB0, 0x0B, 0xAC, 0x9D, 0xDD, 0x65, 0x2E, 0xB7}};
    static const GUID is2 = {0x7C0C01E3, 0xB1D3, 0x4823, {0x84, 0x41, 0xC3, 0x9E, 0x08, 0xBF, 0x02, 0xFA}};
    if (!o || !IsEqualGUID(clsid, &ids) || !IsEqualGUID(iid, &is2)) {
        return 0;
    }
    *o = &g_idstore2;
    return 1;
}
