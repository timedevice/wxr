/* wxrapisets.inc - logging ntdll stubs, feature staging, small api sets, package identity, profapi private exports. Included by wxrsys.c. */
/* ---------------- stubs that log (ntdll) ---------------- */
#define NTSTUB(name)                                \
    __declspec(dllexport) NTSTATUS NTAPI name(void) \
    {                                               \
        STUB_LOG(#name);                            \
        return STATUS_NOT_IMPLEMENTED;              \
    }
/* NtAlpcConnectPortEx (Windows 8+) -> Windows 7's NtAlpcConnectPort (ALPC exists in the Win7 kernel since Vista).  Differences: the Ex form takes the
   port name inside an OBJECT_ATTRIBUTES, and SIZE_T buffer length. */
typedef struct {
    USHORT Length, MaximumLength;
    PWSTR Buffer;
} USTR_;
typedef struct {
    ULONG Length;
    HANDLE Root;
    void *ObjectName;
    ULONG Attributes;
    PVOID Sd, Sqos;
} OBJA;
/* ALPC_MESSAGE_ATTRIBUTES: AllocatedAttributes, ValidAttributes */
typedef struct {
    ULONG Alloc, Valid;
} MATTR_;
static void hexs(char *o, size_t n, const void *p, size_t len)
{
    size_t i;
    o[0] = 0;
    if (!p) {
        _snprintf(o, n, "null");
        return;
    }
    for (i = 0; i < len && i * 2 + 3 < n; i++) {
        _snprintf(o + i * 2, 3, "%02x", ((const unsigned char *)p)[i]);
    }
}
/* ALPC_PORT_ATTRIBUTES: Flags, SecurityQos(12 bytes), then MaxMessageLength etc. */
static void pattr_str(char *o, size_t n, const void *pa)
{
    const ULONG *u = (const ULONG *)pa;
    if (!pa) {
        _snprintf(o, n, "null");
        return;
    }
    _snprintf(o, n,
              "{flags=0x%lx qos=%lx.%lx.%lx maxmsg=%llu membw=%llu maxpool=%llu maxsect=%llu maxview=%llu "
              "maxtotal=%llu dup=0x%lx}",
              u[0], u[1], u[2], u[3], (unsigned long long)*(SIZE_T *)(u + 4), (unsigned long long)*(SIZE_T *)(u + 6),
              (unsigned long long)*(SIZE_T *)(u + 8), (unsigned long long)*(SIZE_T *)(u + 10),
              (unsigned long long)*(SIZE_T *)(u + 12), (unsigned long long)*(SIZE_T *)(u + 14), *(ULONG *)(u + 16));
}
/* ALPC port names: a non-elevated user cannot create ports in (Sessions\N\)BaseNamedObjects
   (STATUS_PRIVILEGE_NOT_HELD); \RPC Control is where Win7 user-mode ALPC servers live. Plus .<root tag> (wxrpipe.inc). */
static OBJA *alpc_remap(const OBJA *in, OBJA *out, USTR_ *us, WCHAR *buf, size_t cap)
{
    USTR_ *n = in ? (USTR_ *)in->ObjectName : NULL;
    const WCHAR *w, *rest = NULL;
    size_t len;
    if (!n || !n->Buffer || in->Root) {
        return (OBJA *)in;
    }
    w = n->Buffer;
    len = n->Length / 2;
    if (len > 18 && !_wcsnicmp(w, L"\\BaseNamedObjects\\", 18)) {
        rest = w + 18;
    } else if (len > 10 && !_wcsnicmp(w, L"\\Sessions\\", 10)) {
        const WCHAR *p = w + 10;
        while ((size_t)(p - w) < len && *p >= L'0' && *p <= L'9') {
            p++;
        }
        if ((size_t)(p - w) + 18 <= len && !_wcsnicmp(p, L"\\BaseNamedObjects\\", 18)) {
            rest = p + 18;
        }
    }
    if (!rest) {
        return (OBJA *)in;
    }
    len = len - (size_t)(rest - w);
    if (len + 14 + 18 >= cap) {
        return (OBJA *)in;
    }
    memcpy(buf, L"\\RPC Control\\", 13 * 2);
    memcpy(buf + 13, rest, len * 2);
    buf[13 + len] = 0;
    /* one set of ports per root: the brokers of two roots (C:\WXR2 beside a development root) both host
       CoreMessagingRegistrar and CoreUISystemWindowIDManager, and the second one failed fast in ServiceMain while the
       first one's ports existed. Server and clients both come through here; only WXR's Win10 code uses these. */
    {
        WCHAR root[MAX_PATH];
        if (GetEnvironmentVariableW(L"WXR_ROOT", root, MAX_PATH) && root[0]) {
            _snwprintf(buf + 13 + len, 18, L".%016llX", wxr_root_tag(root));
            buf[13 + len + 17] = 0;
            len += 17;
        }
    }
    us->Buffer = buf;
    us->Length = (USHORT)((13 + len) * 2);
    us->MaximumLength = (USHORT)(us->Length + 2);
    *out = *in;
    out->ObjectName = us;
    return out;
}
typedef NTSTATUS(NTAPI *PNtAlpcConnectPort)(PHANDLE, void *, OBJA *, PVOID, ULONG, PVOID, PVOID, PULONG, PVOID, PVOID,
                                            PLARGE_INTEGER);
__declspec(dllexport) NTSTATUS NTAPI NtAlpcConnectPortEx(PHANDLE h, OBJA *conn, OBJA *client, PVOID pattr, ULONG flags,
                                                         PVOID sd, PVOID cmsg, SIZE_T *blen, PVOID outA, PVOID inA,
                                                         PLARGE_INTEGER to)
{
    static PNtAlpcConnectPort f;
    ULONG l32 = 0;
    NTSTATUS st;
    OBJA mo;
    USTR_ mu;
    WCHAR mb[400];
    (void)sd;
    if (!f) {
        f = (PNtAlpcConnectPort)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtAlpcConnectPort");
    }
    if (!f) {
        return STATUS_NOT_IMPLEMENTED;
    }
    if (!conn) {
        return STATUS_INVALID_PARAMETER;
    }
    if (blen) {
        l32 = (ULONG)*blen;
    }
    {
        char pa[300], hx[200], oa[40] = "-", ia[40] = "-";
        pattr_str(pa, sizeof pa, pattr);
        hexs(hx, sizeof hx, cmsg, cmsg ? 40 + (((USHORT *)cmsg)[0]) : 0);
        if (outA) {
            _snprintf(oa, sizeof oa, "0x%lx/0x%lx", ((ULONG *)outA)[0], ((ULONG *)outA)[1]);
        }
        if (inA) {
            _snprintf(ia, sizeof ia, "0x%lx/0x%lx", ((ULONG *)inA)[0], ((ULONG *)inA)[1]);
        }
        slog("[alpc] ConnectPortEx pre: flags=0x%lx sd=%p pattr=%s cmsg=%p blen=%lu outAttr=%s inAttr=%s sqos=%p "
             "cmsg=%s",
             flags, sd, pa, cmsg, l32, oa, ia, client, hx);
    }
    conn = alpc_remap(conn, &mo, &mu, mb, 400);
    st = f(h, conn->ObjectName, client, pattr, flags, NULL, cmsg, blen ? &l32 : NULL, outA, inA, to);
    if (blen) {
        *blen = l32;
    }
    {
        USTR_ *u = (USTR_ *)conn->ObjectName;
        slog("[alpc] NtAlpcConnectPortEx(name=%.*ls root=%p flags=0x%lx) -> 0x%08lX", u ? u->Length / 2 : 0,
             u ? u->Buffer : L"", conn->Root, (unsigned long)flags, (unsigned long)st);
    }
    return st;
}
/* Plain NtAlpcConnectPort, forced so the client gets the same name remap as NtAlpcCreatePort below: WinUI 3's
   CoreMessagingXP creates its registrar port in BaseNamedObjects (moved to \RPC Control\) and then connects under
   the original name. */
__declspec(dllexport) NTSTATUS NTAPI NtAlpcConnectPort(PHANDLE h, USTR_ *name, OBJA *client, PVOID pattr, ULONG flags,
                                                       PVOID sid, PVOID cmsg, PULONG blen, PVOID outA, PVOID inA,
                                                       PLARGE_INTEGER to)
{
    static PNtAlpcConnectPort f;
    NTSTATUS st;
    OBJA in, mo;
    USTR_ mu;
    WCHAR mb[400];
    const OBJA *r;
    if (!f) {
        f = (PNtAlpcConnectPort)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtAlpcConnectPort");
    }
    if (!f) {
        return STATUS_NOT_IMPLEMENTED;
    }
    memset(&in, 0, sizeof in);
    in.Length = sizeof in;
    in.ObjectName = name;
    r = alpc_remap(&in, &mo, &mu, mb, 400);
    if (r != &in) {
        name = (USTR_ *)r->ObjectName;
    }
    st = f(h, name, client, pattr, flags, sid, cmsg, blen, outA, inA, to);
    slog("[alpc] NtAlpcConnectPort(name=%.*ls flags=0x%lx) -> 0x%08lX", name ? name->Length / 2 : 0,
         name && name->Buffer ? name->Buffer : L"", (unsigned long)flags, (unsigned long)st);
    return st;
}
/* server side: the port the registrar creates (forced for the image's DLLs) */
typedef NTSTATUS(NTAPI *PNtAlpcCreatePort)(PHANDLE, OBJA *, PVOID);
__declspec(dllexport) NTSTATUS NTAPI NtAlpcCreatePort(PHANDLE h, OBJA *oa, PVOID attr)
{
    static PNtAlpcCreatePort f;
    NTSTATUS st;
    USTR_ *u = oa ? (USTR_ *)oa->ObjectName : NULL;
    OBJA mo;
    USTR_ mu;
    WCHAR mb[400];
    if (!f) {
        f = (PNtAlpcCreatePort)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtAlpcCreatePort");
    }
    if (!f) {
        return STATUS_NOT_IMPLEMENTED;
    }
    oa = alpc_remap(oa, &mo, &mu, mb, 400);
    u = oa ? (USTR_ *)oa->ObjectName : NULL;
    st = f(h, oa, attr);
    if (st == (NTSTATUS)0xC0000061 && oa && oa->Sd) {
        OBJA o3 = *oa;
        o3.Sd = NULL;
        st = f(h, &o3, attr);
        slog("[alpc] NtAlpcCreatePort: retried without the security descriptor -> 0x%08lX", (unsigned long)st);
    }
    if (st == (NTSTATUS)0xC0000061 && attr) {
        ULONG pa[18];
        static const SIZE_T tries[] = {0x8000, 0x4000, 0x2100, 0x1000};
        int k;
        for (k = 0; k < 4 && st == (NTSTATUS)0xC0000061; k++) {
            memcpy(pa, attr, sizeof pa);
            *(SIZE_T *)(pa + 4) = tries[k];
            st = f(h, oa, pa);
            if (!st) {
                slog("[alpc] NtAlpcCreatePort: MaxMessageLength clamped to 0x%llx", (unsigned long long)tries[k]);
            }
        }
    }
    {
        char pa[300];
        pattr_str(pa, sizeof pa, attr);
        slog("[alpc] NtAlpcCreatePort pattr=%s", pa);
    }
    slog("[alpc] NtAlpcCreatePort(name=%.*ls root=%p attrs=%lx) -> 0x%08lX handle=%p", u ? u->Length / 2 : 0,
         u ? u->Buffer : L"(none)", oa ? oa->Root : NULL, oa ? oa->Attributes : 0, (unsigned long)st, h ? *h : NULL);
    return st;
}
NTSTUB(RtlGetTokenNamedObjectPath)
NTSTUB(RtlAllocateWnfSerializationGroup)
/* RtlCapabilityCheck (Windows 10): does the token hold the capability (name or SID)? Windows 10's services (UserManager's
   queries, the token broker) check their callers' capabilities with it. No process here is an AppContainer; the capability
   declarations of the packages were granted when they were installed, so the answer is yes. (Unimplemented, the check
   was a silent "no": UserManager answered a package's user query with no token handle.) */
__declspec(dllexport) NTSTATUS NTAPI RtlCapabilityCheck(HANDLE token, void *capability, BOOLEAN *has)
{
    (void)token;
    (void)capability;
    if (has) {
        *has = TRUE;
    }
    return 0;
}
/* LsaLookupUserAccountType (Windows 10): what kind of account a SID is (LSA_USER_ACCOUNT_TYPE: 0 unknown, 1 local, 2 primary
   domain, 3 external domain, 4 local connected, 5 AAD, 6 internet, 7 MSA). wlidsvc asks it for the user it serves; unknown
   (what the unimplemented thunk left in the out value) made every request fail with ERROR_NO_SUCH_USER. The accounts here are
   local accounts. */
__declspec(dllexport) NTSTATUS NTAPI LsaLookupUserAccountType(PSID sid, ULONG *type)
{
    (void)sid;
    if (!type) {
        return STATUS_INVALID_PARAMETER;
    }
    *type = 1;
    slog("[lsa] LsaLookupUserAccountType -> local account");
    return 0;
}
/* _vscprintf, _wcslwr_s, _wcsupr_s: ntdll exports of Windows 10 (the image's DLLs import them from there), absent from
   Windows 7's ntdll. Exported under those names through wxrsys.def (+ the forced list in wxrldr.inc). _vscprintf is the
   C runtime's own (msvcrt.dll): ATL's CString::Format uses it to size the result, and the generated thunk's 0 left every
   formatted string empty. */
int __cdecl WxrVscprintf(const char *fmt, va_list ap)
{
    typedef int(__cdecl * F)(const char *, va_list);
    static F f;
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("msvcrt.dll"), "_vscprintf");
    }
    return f ? f(fmt, ap) : -1;
}
static int wxr_wcscase(WCHAR *s, size_t n, int up)
{
    size_t len;
    if (!s || !n) {
        return 22; /* EINVAL */
    }
    for (len = 0; len < n && s[len]; len++) {
    }
    if (len == n) {
        s[0] = 0; /* not terminated within the buffer: what the C runtime does */
        return 22;
    }
    if (len) {
        if (up) {
            CharUpperBuffW(s, (DWORD)len);
        } else {
            CharLowerBuffW(s, (DWORD)len);
        }
    }
    return 0;
}
int __cdecl WxrWcslwrS(WCHAR *s, size_t n)
{
    return wxr_wcscase(s, n, 0);
}
int __cdecl WxrWcsuprS(WCHAR *s, size_t n)
{
    return wxr_wcscase(s, n, 1);
}
/* ext-ms-win-msa-device-l1-1-0 (MsaDevice_*): the XToken / ECDSA device authentication. Desktop Windows 10 has no host for
   this contract (wlidsvc keeps to the legacy device credentials). UseXTokenBasedSessionKey / ...RequestSigning take no
   arguments and return a BOOL (non-zero = use the XToken way): they must answer 0 - an HRESULT failure is non-zero and
   made wlidsvc's service main give up. The calls that really need the device's XToken fail; the query/free ones are
   no-ops. (wxrsys.def aliases, forced names in wxrldr.inc) */
HRESULT WINAPI WxrMsaDeviceFail(void)
{
    return E_NOTIMPL;
}
HRESULT WINAPI WxrMsaDeviceNop(void)
{
    return S_OK;
}
/* cryptngc!NgcEnumContainers (Windows Hello containers): this machine has none. wlidsvc (ShouldCreateNgcKey) calls it in a
   loop that ends on NTE_NO_MORE_ITEMS (or on a state that is not a container): the generated thunk answered 0 and left the
   state pointer as it was, so the loop ran for ever or stopped by luck of what the stack held. */
HRESULT WINAPI WxrNgcEnumContainers(void *a, void **state, DWORD *count)
{
    (void)a;
    if (state) {
        *state = NULL;
    }
    (void)count;
    return (HRESULT)0x8009002A; /* NTE_NO_MORE_ITEMS */
}
/* CNG's SP800_108_CTR_HMAC key derivation (Windows 8+): Windows 7's bcrypt has neither the algorithm provider nor
   BCryptKeyDerivation. wlidsvc derives the keys that sign its requests with it (LiteCryptUtilities::DeriveKeyWithSP800108:
   open the provider, generate a "symmetric key" from the secret, derive with a label and a context): the not-found status
   of the open made every signed request fail with 0x80048504. NIST SP 800-108 in counter mode, HMAC as the PRF:
   K(i) = HMAC(secret, [i]32 big-endian || Label || 0x00 || Context || [L]32 big-endian), L = output bits, as CNG does.
   The HMAC is Windows 7's own. The five bcrypt functions are forced (wxrldr.inc): handles that are not these fake ones, and
   every other algorithm, go straight to the real bcrypt.dll. */
#define WXR_KDF_MAGIC 0x464B5857 /* "WXKF" */
typedef struct {
    DWORD magic; /* WXR_KDF_MAGIC */
    int is_key;
    BYTE *secret;
    DWORD secret_len;
} WxrKdf;
typedef struct {
    ULONG cbBuffer;
    ULONG BufferType;
    PVOID pvBuffer;
} WxrBcBuf;
typedef struct {
    ULONG ulVersion;
    ULONG cBuffers;
    WxrBcBuf *pBuffers;
} WxrBcDesc;
static CRITICAL_SECTION g_kdf_cs;
static LONG g_kdf_cs_init;
static WxrKdf *g_kdf_list[64];
static void kdf_lock(int on)
{
    if (!g_kdf_cs_init) {
        if (InterlockedCompareExchange(&g_kdf_cs_init, 2, 0) == 0) {
            InitializeCriticalSection(&g_kdf_cs);
            g_kdf_cs_init = 1;
        }
        while (g_kdf_cs_init != 1) {
            Sleep(0);
        }
    }
    if (on) {
        EnterCriticalSection(&g_kdf_cs);
    } else {
        LeaveCriticalSection(&g_kdf_cs);
    }
}
static WxrKdf *kdf_new(int is_key)
{
    WxrKdf *k = (WxrKdf *)calloc(1, sizeof *k);
    int i;
    if (!k) {
        return NULL;
    }
    k->magic = WXR_KDF_MAGIC;
    k->is_key = is_key;
    kdf_lock(1);
    for (i = 0; i < 64 && g_kdf_list[i]; i++) {
    }
    if (i < 64) {
        g_kdf_list[i] = k;
    } else {
        free(k);
        k = NULL;
    }
    kdf_lock(0);
    return k;
}
static WxrKdf *kdf_find(void *h)
{
    int i;
    WxrKdf *r = NULL;
    if (!h) {
        return NULL;
    }
    kdf_lock(1);
    for (i = 0; i < 64; i++) {
        if (g_kdf_list[i] == (WxrKdf *)h) {
            r = g_kdf_list[i];
            break;
        }
    }
    kdf_lock(0);
    return r;
}
static void kdf_free(WxrKdf *k)
{
    int i;
    kdf_lock(1);
    for (i = 0; i < 64; i++) {
        if (g_kdf_list[i] == k) {
            g_kdf_list[i] = NULL;
        }
    }
    kdf_lock(0);
    if (k->secret) {
        SecureZeroMemory(k->secret, k->secret_len);
        free(k->secret);
    }
    free(k);
}
typedef LONG(WINAPI *PBcOpen)(void **, LPCWSTR, LPCWSTR, ULONG);
typedef LONG(WINAPI *PBcClose)(void *, ULONG);
typedef LONG(WINAPI *PBcGenSym)(void *, void **, PUCHAR, ULONG, PUCHAR, ULONG, ULONG);
typedef LONG(WINAPI *PBcDestroy)(void *);
typedef LONG(WINAPI *PBcCreateHash)(void *, void **, PUCHAR, ULONG, PUCHAR, ULONG, ULONG);
typedef LONG(WINAPI *PBcHashData)(void *, PUCHAR, ULONG, ULONG);
typedef LONG(WINAPI *PBcFinish)(void *, PUCHAR, ULONG, ULONG);
typedef LONG(WINAPI *PBcDestroyHash)(void *);
static HMODULE g_bcrypt;
static PBcOpen p_bc_open;
static PBcClose p_bc_close;
static PBcGenSym p_bc_gensym;
static PBcDestroy p_bc_destroy;
static PBcCreateHash p_bc_createhash;
static PBcHashData p_bc_hashdata;
static PBcFinish p_bc_finish;
static PBcDestroyHash p_bc_destroyhash;
static void kdf_bind(void)
{
    if (g_bcrypt) {
        return;
    }
    {
        HMODULE m = LoadLibraryA("bcrypt.dll");
        p_bc_open = (PBcOpen)GetProcAddress(m, "BCryptOpenAlgorithmProvider");
        p_bc_close = (PBcClose)GetProcAddress(m, "BCryptCloseAlgorithmProvider");
        p_bc_gensym = (PBcGenSym)GetProcAddress(m, "BCryptGenerateSymmetricKey");
        p_bc_destroy = (PBcDestroy)GetProcAddress(m, "BCryptDestroyKey");
        p_bc_createhash = (PBcCreateHash)GetProcAddress(m, "BCryptCreateHash");
        p_bc_hashdata = (PBcHashData)GetProcAddress(m, "BCryptHashData");
        p_bc_finish = (PBcFinish)GetProcAddress(m, "BCryptFinishHash");
        p_bc_destroyhash = (PBcDestroyHash)GetProcAddress(m, "BCryptDestroyHash");
        g_bcrypt = m;
    }
}
LONG WINAPI WxrBCryptOpenAlgorithmProvider(void **ph, LPCWSTR id, LPCWSTR impl, ULONG flags)
{
    kdf_bind();
    if (id && !_wcsicmp(id, L"SP800_108_CTR_HMAC")) {
        WxrKdf *k = kdf_new(0);
        if (!ph || !k) {
            return (LONG)0xC000000D; /* STATUS_INVALID_PARAMETER */
        }
        *ph = k;
        slog("[bcrypt] SP800_108_CTR_HMAC provider (stand-in)");
        return 0;
    }
    return p_bc_open ? p_bc_open(ph, id, impl, flags) : (LONG)0xC00000BB;
}
LONG WINAPI WxrBCryptCloseAlgorithmProvider(void *h, ULONG flags)
{
    WxrKdf *k = kdf_find(h);
    kdf_bind();
    if (k) {
        kdf_free(k);
        return 0;
    }
    return p_bc_close ? p_bc_close(h, flags) : (LONG)0xC00000BB;
}
LONG WINAPI WxrBCryptGenerateSymmetricKey(void *hAlg, void **phKey, PUCHAR obj, ULONG objlen, PUCHAR secret, ULONG secretlen,
                                          ULONG flags)
{
    WxrKdf *a = kdf_find(hAlg);
    kdf_bind();
    if (a) {
        WxrKdf *k = kdf_new(1);
        if (!k || !phKey || !secret) {
            return (LONG)0xC000000D;
        }
        k->secret = (BYTE *)malloc(secretlen ? secretlen : 1);
        if (!k->secret) {
            kdf_free(k);
            return (LONG)0xC0000017; /* STATUS_NO_MEMORY */
        }
        memcpy(k->secret, secret, secretlen);
        k->secret_len = secretlen;
        *phKey = k;
        return 0;
    }
    return p_bc_gensym ? p_bc_gensym(hAlg, phKey, obj, objlen, secret, secretlen, flags) : (LONG)0xC00000BB;
}
LONG WINAPI WxrBCryptDestroyKey(void *h)
{
    WxrKdf *k = kdf_find(h);
    kdf_bind();
    if (k) {
        kdf_free(k);
        return 0;
    }
    return p_bc_destroy ? p_bc_destroy(h) : (LONG)0xC00000BB;
}
/* HMAC(key, a || b || c || d || e) with the named hash (BCRYPT_ALG_HANDLE_HMAC_FLAG on Windows 7's provider) */
static LONG kdf_hmac(LPCWSTR hash, const BYTE *key, DWORD keylen, const BYTE *p1, DWORD n1, const BYTE *p2, DWORD n2,
                     const BYTE *p3, DWORD n3, const BYTE *p4, DWORD n4, const BYTE *p5, DWORD n5, BYTE *out, DWORD outlen)
{
    void *alg = NULL, *h = NULL;
    LONG st = p_bc_open ? p_bc_open(&alg, hash, NULL, 0x8 /* BCRYPT_ALG_HANDLE_HMAC_FLAG */) : (LONG)0xC00000BB;
    if (st < 0) {
        return st;
    }
    st = p_bc_createhash(alg, &h, NULL, 0, (PUCHAR)key, keylen, 0);
    if (st >= 0) {
        const BYTE *pp[5] = {p1, p2, p3, p4, p5};
        DWORD nn[5];
        int i;
        nn[0] = n1; nn[1] = n2; nn[2] = n3; nn[3] = n4; nn[4] = n5;
        for (i = 0; i < 5 && st >= 0; i++) {
            if (pp[i] && nn[i]) {
                st = p_bc_hashdata(h, (PUCHAR)pp[i], nn[i], 0);
            }
        }
        if (st >= 0) {
            st = p_bc_finish(h, out, outlen, 0);
        }
        p_bc_destroyhash(h);
    }
    p_bc_close(alg, 0);
    return st;
}
LONG WINAPI WxrBCryptKeyDerivation(void *hKey, WxrBcDesc *params, PUCHAR out, ULONG outlen, ULONG *pres, ULONG flags)
{
    WxrKdf *k = kdf_find(hKey);
    const BYTE *label = NULL, *ctx = NULL;
    DWORD labellen = 0, ctxlen = 0, got = 0, counter = 1, lbits;
    LPCWSTR hash = L"SHA256";
    ULONG i;
    BYTE zero = 0, be[4], lb[4];
    DWORD hlen;
    (void)flags;
    if (!k) {
        return (LONG)0xC00000BB; /* STATUS_NOT_SUPPORTED: Windows 7's bcrypt has no BCryptKeyDerivation */
    }
    kdf_bind();
    if (!out || !k->is_key) {
        return (LONG)0xC000000D;
    }
    for (i = 0; params && params->pBuffers && i < params->cBuffers; i++) {
        WxrBcBuf *b = &params->pBuffers[i];
        if (b->BufferType == 0) { /* KDF_HASH_ALGORITHM */
            hash = (LPCWSTR)b->pvBuffer;
        } else if (b->BufferType == 13) { /* KDF_LABEL */
            label = (const BYTE *)b->pvBuffer;
            labellen = b->cbBuffer;
        } else if (b->BufferType == 14) { /* KDF_CONTEXT */
            ctx = (const BYTE *)b->pvBuffer;
            ctxlen = b->cbBuffer;
        }
    }
    hlen = !_wcsicmp(hash, L"SHA1") ? 20 : !_wcsicmp(hash, L"SHA384") ? 48 : !_wcsicmp(hash, L"SHA512") ? 64 : 32;
    lbits = outlen * 8;
    lb[0] = (BYTE)(lbits >> 24); lb[1] = (BYTE)(lbits >> 16); lb[2] = (BYTE)(lbits >> 8); lb[3] = (BYTE)lbits;
    slog("[bcrypt] KDF SP800-108 CTR HMAC(%ls): %lu bytes, label %lu, context %lu", hash, (unsigned long)outlen, (unsigned long)labellen,
         (unsigned long)ctxlen);
    while (got < outlen) {
        BYTE blk[64];
        DWORD n;
        LONG st;
        be[0] = (BYTE)(counter >> 24); be[1] = (BYTE)(counter >> 16); be[2] = (BYTE)(counter >> 8); be[3] = (BYTE)counter;
        st = kdf_hmac(hash, k->secret, k->secret_len, be, 4, label, labellen, &zero, 1, ctx, ctxlen, lb, 4, blk, hlen);
        if (st < 0) {
            return st;
        }
        n = outlen - got < hlen ? outlen - got : hlen;
        memcpy(out + got, blk, n);
        got += n;
        counter++;
    }
    if (pres) {
        *pres = outlen;
    }
    return 0;
}
/* GetVersionExW for the Windows 10 services the broker hosts (wxrsvc.exe only: apps and every other process keep the real
   answer). wlidsvc puts the OS version into the user agent it sends to login.live.com ("Windows NT 10.0", "IDCRL 24.10.0.
   19041.0.0"); Windows 7's 6.1.7601 made it a client that never existed, and the server refused the device registration. */
BOOL WINAPI WxrGetVersionExW(OSVERSIONINFOW *p)
{
    static int broker = -1;
    BOOL r = GetVersionExW(p);
    if (broker < 0) {
        WCHAR n[MAX_PATH];
        size_t l;
        GetModuleFileNameW(NULL, n, MAX_PATH);
        l = wcslen(n);
        broker = l >= 10 && !_wcsicmp(n + l - 10, L"wxrsvc.exe");
    }
    if (r && broker && p && p->dwOSVersionInfoSize >= sizeof(OSVERSIONINFOW)) {
        p->dwMajorVersion = 10;
        p->dwMinorVersion = 0;
        p->dwBuildNumber = 19041;
        p->dwPlatformId = 2;
        p->szCSDVersion[0] = 0;
        if (p->dwOSVersionInfoSize >= sizeof(OSVERSIONINFOEXW)) {
            ((OSVERSIONINFOEXW *)p)->wServicePackMajor = 0;
            ((OSVERSIONINFOEXW *)p)->wServicePackMinor = 0;
        }
    }
    return r;
}/* RpcServerInterfaceGroup{CreateW,Activate,Deactivate,Close} (Windows 8): the services' way to register their RPC interfaces
   and endpoints in one call (wlidsvc's liveidsvc). Win7's rpcrt4 has the pieces: register each interface, use the
   protocol sequences, put the endpoints in the endpoint mapper, listen. Layouts: RPC_INTERFACE_TEMPLATEW (0x50 bytes) and
   RPC_ENDPOINT_TEMPLATEW. The stubs are taken to NDR 0x60002 by ndr_compat (wxrmarshal.inc) when the service's DLL binds. */
typedef struct {
    ULONG Version;
    RPC_IF_HANDLE IfSpec;
    UUID *MgrTypeUuid;
    void *MgrEpv;
    UINT Flags, MaxCalls, MaxRpcSize;
    void *IfCallback;
    void *UuidVector;
    WCHAR *Annotation;
    void *SecurityDescriptor;
} WXR_IFTEMPLATE;
typedef struct {
    ULONG Version;
    WCHAR *ProtSeq, *Endpoint;
    void *SecurityDescriptor;
    ULONG Backlog;
} WXR_EPTEMPLATE;
typedef struct {
    ULONG n;
    WXR_IFTEMPLATE ifs[16];
    void *bindings;
    int active;
} WXR_IFGROUP;
static FARPROC rpc_fn(const char *n)
{
    HMODULE h = GetModuleHandleA("rpcrt4.dll");
    return h ? GetProcAddress(h, n) : NULL;
}
__declspec(dllexport) LONG WINAPI RpcServerInterfaceGroupCreateW(WXR_IFTEMPLATE *ifs, ULONG nifs, WXR_EPTEMPLATE *eps, ULONG neps,
                                                                 ULONG idle, void *idlefn, void *idlectx, void **group)
{
    typedef LONG(WINAPI * PUseEp)(WCHAR *, UINT, WCHAR *, void *);
    typedef LONG(WINAPI * PUse)(WCHAR *, UINT, void *);
    typedef LONG(WINAPI * PInq)(void **);
    PUseEp use_ep = (PUseEp)rpc_fn("RpcServerUseProtseqEpW");
    PUse use = (PUse)rpc_fn("RpcServerUseProtseqW");
    PInq inq = (PInq)rpc_fn("RpcServerInqBindings");
    WXR_IFGROUP *g;
    ULONG i;
    LONG st = 0;
    (void)idle;
    (void)idlefn;
    (void)idlectx;
    if (!ifs || !nifs || nifs > 16 || !group || !use_ep || !use || !inq) {
        return ERROR_INVALID_PARAMETER;
    }
    g = (WXR_IFGROUP *)LocalAlloc(LPTR, sizeof *g);
    if (!g) {
        return ERROR_OUTOFMEMORY;
    }
    g->n = nifs;
    for (i = 0; i < nifs; i++) {
        g->ifs[i] = ifs[i];
    }
    for (i = 0; i < neps; i++) {
        LONG e = eps[i].Endpoint ? use_ep(eps[i].ProtSeq, eps[i].Backlog ? eps[i].Backlog : 10, eps[i].Endpoint, eps[i].SecurityDescriptor)
                                 : use(eps[i].ProtSeq, eps[i].Backlog ? eps[i].Backlog : 10, eps[i].SecurityDescriptor);
        slog("[rpc] interface group: %ls %ls -> %ld", eps[i].ProtSeq ? eps[i].ProtSeq : L"?", eps[i].Endpoint ? eps[i].Endpoint : L"(dynamic)", e);
        if (e && e != RPC_S_DUPLICATE_ENDPOINT) {
            st = e;
        }
    }
    if (!st) {
        st = inq(&g->bindings);
    }
    if (st) {
        LocalFree(g);
        return st;
    }
    *group = g;
    return 0;
}
__declspec(dllexport) LONG WINAPI RpcServerInterfaceGroupActivate(void *group)
{
    typedef LONG(WINAPI * PReg2)(RPC_IF_HANDLE, UUID *, void *, UINT, UINT, UINT, void *);
    typedef LONG(WINAPI * PEpReg)(RPC_IF_HANDLE, void *, void *, WCHAR *);
    typedef LONG(WINAPI * PListen)(UINT, UINT, UINT);
    PReg2 reg = (PReg2)rpc_fn("RpcServerRegisterIf2");
    PEpReg epreg = (PEpReg)rpc_fn("RpcEpRegisterW");
    PListen listen = (PListen)rpc_fn("RpcServerListen");
    WXR_IFGROUP *g = (WXR_IFGROUP *)group;
    ULONG i;
    LONG st;
    if (!g || !reg || !epreg || !listen) {
        return ERROR_INVALID_PARAMETER;
    }
    for (i = 0; i < g->n; i++) {
        WXR_IFTEMPLATE *t = &g->ifs[i];
        st = reg(t->IfSpec, t->MgrTypeUuid, t->MgrEpv, t->Flags & ~0x8u /* ALLOW_SECURE_ONLY: callers need no RPC auth here */,
                 t->MaxCalls, t->MaxRpcSize ? t->MaxRpcSize : (UINT)-1, t->IfCallback);
        slog("[rpc] interface group: register #%lu -> %ld", i, st);
        if (st && st != RPC_S_ALREADY_REGISTERED) {
            return st;
        }
        st = epreg(t->IfSpec, g->bindings, t->UuidVector, t->Annotation);
        slog("[rpc] interface group: endpoint mapper #%lu -> %ld", i, st);
    }
    st = listen(1, 1234, TRUE);
    if (st == RPC_S_ALREADY_LISTENING) {
        st = 0;
    }
    g->active = 1;
    slog("[rpc] interface group: listening -> %ld", st);
    return st;
}
__declspec(dllexport) LONG WINAPI RpcServerInterfaceGroupDeactivate(void *group, ULONG force)
{
    typedef LONG(WINAPI * PUnreg)(RPC_IF_HANDLE, UUID *, UINT);
    typedef LONG(WINAPI * PEpUnreg)(RPC_IF_HANDLE, void *, void *);
    PUnreg unreg = (PUnreg)rpc_fn("RpcServerUnregisterIf");
    PEpUnreg epunreg = (PEpUnreg)rpc_fn("RpcEpUnregister");
    WXR_IFGROUP *g = (WXR_IFGROUP *)group;
    ULONG i;
    (void)force;
    if (!g || !g->active) {
        return 0;
    }
    for (i = 0; i < g->n; i++) {
        if (epunreg) {
            epunreg(g->ifs[i].IfSpec, g->bindings, g->ifs[i].UuidVector);
        }
        if (unreg) {
            unreg(g->ifs[i].IfSpec, g->ifs[i].MgrTypeUuid, FALSE);
        }
    }
    g->active = 0;
    return 0;
}
__declspec(dllexport) LONG WINAPI RpcServerInterfaceGroupClose(void *group)
{
    typedef LONG(WINAPI * PFree)(void **);
    PFree vfree = (PFree)rpc_fn("RpcBindingVectorFree");
    WXR_IFGROUP *g = (WXR_IFGROUP *)group;
    if (g) {
        if (g->bindings && vfree) {
            vfree(&g->bindings);
        }
        LocalFree(g);
    }
    return 0;
}/* SHA-256 with Windows 7's CNG; BCryptHash is Windows 10's, Windows 7 has the CreateHash/HashData/FinishHash steps */
static NTSTATUS sid_sha256(const void *data, ULONG len, DWORD out[8])
{
    typedef LONG(WINAPI * POpen)(void **, LPCWSTR, LPCWSTR, ULONG);
    typedef LONG(WINAPI * PClose)(void *, ULONG);
    typedef LONG(WINAPI * PCreate)(void *, void **, BYTE *, ULONG, BYTE *, ULONG, ULONG);
    typedef LONG(WINAPI * PData)(void *, BYTE *, ULONG, ULONG);
    typedef LONG(WINAPI * PDestroy)(void *);
    HMODULE b = LoadLibraryW(L"bcrypt.dll");
    POpen open = b ? (POpen)GetProcAddress(b, "BCryptOpenAlgorithmProvider") : NULL;
    PClose close_ = b ? (PClose)GetProcAddress(b, "BCryptCloseAlgorithmProvider") : NULL;
    PCreate cr = b ? (PCreate)GetProcAddress(b, "BCryptCreateHash") : NULL;
    PData da = b ? (PData)GetProcAddress(b, "BCryptHashData") : NULL;
    PData fi = b ? (PData)GetProcAddress(b, "BCryptFinishHash") : NULL;
    PDestroy de = b ? (PDestroy)GetProcAddress(b, "BCryptDestroyHash") : NULL;
    void *alg = NULL, *hh = NULL;
    LONG st;
    if (!open || !close_ || !cr || !da || !fi || !de || open(&alg, L"SHA256", NULL, 0) < 0) {
        return (NTSTATUS)0xC00000BB; /* STATUS_NOT_SUPPORTED */
    }
    st = cr(alg, &hh, NULL, 0, NULL, 0, 0);
    if (st >= 0) {
        st = da(hh, (BYTE *)data, len, 0);
        if (st >= 0) {
            st = fi(hh, (BYTE *)out, 32, 0);
        }
        de(hh);
    }
    close_(alg, 0);
    return st;
}
/* RtlDeriveCapabilitySidsFromName (Windows 10): a capability name -> its group SID S-1-5-32-<h0..h7> and its
   capability SID S-1-15-3-1024-<h0..h7>, h = SHA-256 of the upper-cased name (UTF-16LE) as 8 DWORDs. The caller
   gives both buffers (kernelbase's DeriveCapabilitySidsFromName passes SECURITY_MAX_SID_SIZE each). The UserManager
   service builds its security descriptors with it and stops when it fails. Hashing: Windows 7's CNG (bcrypt). */
__declspec(dllexport) NTSTATUS NTAPI RtlDeriveCapabilitySidsFromName(const USTR_ *name, PSID group, PSID cap)
{
    static SID_IDENTIFIER_AUTHORITY nt = {SECURITY_NT_AUTHORITY}, app = {SECURITY_APP_PACKAGE_AUTHORITY};
    WCHAR up[256];
    DWORD h[8];
    USHORT n, i;
    LONG st;
    if (!name || !name->Buffer || !group || !cap || name->Length / 2 > 256) {
        return STATUS_INVALID_PARAMETER;
    }
    n = name->Length / 2;
    for (i = 0; i < n; i++) {
        up[i] = name->Buffer[i];
    }
    CharUpperBuffW(up, n);
    st = sid_sha256(up, n * 2, h);
    if (st < 0) {
        return st;
    }
    InitializeSid(group, &nt, 9);
    InitializeSid(cap, &app, 10);
    *GetSidSubAuthority(group, 0) = SECURITY_BUILTIN_DOMAIN_RID;
    *GetSidSubAuthority(cap, 0) = SECURITY_CAPABILITY_BASE_RID;
    *GetSidSubAuthority(cap, 1) = 1024; /* SECURITY_CAPABILITY_APP_RID */
    for (i = 0; i < 8; i++) {
        *GetSidSubAuthority(group, 1 + i) = h[i];
        *GetSidSubAuthority(cap, 2 + i) = h[i];
    }
    return 0;
}
/* AppContainerDeriveSidFromMoniker (kernelbase): an app container's SID, S-1-15-2-<h0..h6>, h = SHA-256 of the
   lower-cased package family name (UTF-16LE). The caller frees it with FreeSid. TokenBroker makes the caller's address
   ms-app://<SID> from it, which the account server compares with the app's registration. */
static HRESULT appcontainer_sid(const WCHAR *moniker, DWORD sub[8])
{
    WCHAR low[256];
    DWORD h[8];
    size_t n = moniker ? wcslen(moniker) : 0;
    if (!n || n > 255) {
        return E_INVALIDARG;
    }
    memcpy(low, moniker, (n + 1) * sizeof(WCHAR));
    CharLowerBuffW(low, (DWORD)n);
    if (sid_sha256(low, (ULONG)(n * 2), h) < 0) {
        return E_FAIL;
    }
    sub[0] = 2; /* SECURITY_APP_PACKAGE_BASE_RID */
    memcpy(sub + 1, h, 7 * sizeof(DWORD));
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI AppContainerDeriveSidFromMoniker(LPCWSTR moniker, PSID *sid)
{
    static SID_IDENTIFIER_AUTHORITY app = {SECURITY_APP_PACKAGE_AUTHORITY};
    DWORD s[8];
    HRESULT hr;
    if (!sid) {
        return E_INVALIDARG;
    }
    *sid = NULL;
    hr = appcontainer_sid(moniker, s);
    if (SUCCEEDED(hr) && !AllocateAndInitializeSid(&app, 8, s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7], sid)) {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }
    slog("[token] AppContainerDeriveSidFromMoniker(%ls) -> 0x%08lX", moniker ? moniker : L"", (unsigned long)hr);
    return hr;
}
NTSTUB(RtlIsParentOfChildAppContainer)

/* ---------------- feature staging [impl]: "no overrides, use compiled-in defaults" ---------------- */
__declspec(dllexport) UINT32 WINAPI GetFeatureEnabledState(UINT32 id, int usage)
{
    (void)id;
    (void)usage;
    return 0; /* DEFAULT */
}
__declspec(dllexport) void WINAPI RecordFeatureUsage(UINT32 id, UINT32 a, UINT32 b, PCSTR n)
{
    (void)id;
    (void)a;
    (void)b;
    (void)n;
}
__declspec(dllexport) void WINAPI RecordFeatureError(UINT32 id, PVOID e)
{
    (void)id;
    (void)e;
}
__declspec(dllexport) void WINAPI SubscribeFeatureStateChangeNotification(PVOID *sub, PVOID cb, PVOID ctx)
{
    (void)cb;
    (void)ctx;
    if (sub) {
        *sub = (PVOID)(ULONG_PTR)1;
    }
}
__declspec(dllexport) void WINAPI UnsubscribeFeatureStateChangeNotification(PVOID sub)
{
    (void)sub;
}
__declspec(dllexport) UINT32 WINAPI GetFeatureVariant(UINT32 id, int usage, UINT32 *payloadId, BOOL *hasPayload)
{
    (void)id;
    (void)usage;
    if (payloadId) {
        *payloadId = 0;
    }
    if (hasPayload) {
        *hasPayload = FALSE;
    }
    return 0;
}

/* ---------------- misc api sets ---------------- quirk 0x20046: XAML's desktop input path subclasses the CoreWindow
   and reads WM_POINTER* itself; without it XAML never subscribes to pointer input. Every other quirk stays off. */
__declspec(dllexport) BOOL WINAPI QuirkIsEnabled(PVOID q)
{
    static volatile LONG n;
    if (InterlockedIncrement(&n) <= 20) {
        slog("[quirk] QuirkIsEnabled(0x%Ix)", (ULONG_PTR)q);
    }
    return (ULONG_PTR)q == 0x20046;
}
__declspec(dllexport) BOOL WINAPI QuirkIsEnabledForPackage(PCWSTR pkg, PVOID q)
{
    (void)pkg;
    (void)q;
    return FALSE;
}
__declspec(dllexport) HRESULT WINAPI IsDeveloperModeEnabled(BOOL *on)
{
    if (on) {
        *on = FALSE;
    }
    return S_OK;
}
__declspec(dllexport) BOOL WINAPI IsOneCoreTransformMode(void)
{
    return FALSE;
}
__declspec(dllexport) BOOL WINAPI OOBEComplete(BOOL *c)
{
    if (c) {
        *c = TRUE;
    }
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI IsApiSetImplemented(PCSTR n)
{
    slog("[impl] IsApiSetImplemented(%s) -> FALSE", n ? n : "?");
    return FALSE;
}
__declspec(dllexport) HRESULT WINAPI CapabilityCheck(HANDLE tok, PCWSTR cap, BOOL *has)
{
    (void)tok;
    (void)cap;
    if (has) {
        *has = TRUE;
    }
    return S_OK;
}
/* Windows 10 exposes DPI mostly as a scale enum (100, 125, 150...), while Win7 only knows the session/system DPI.
   Normalize it to the same enum so XAML, MRM image selection and the window-placement code all use one number. */
static UINT wxr_system_dpi(void)
{
    HDC dc = GetDC(NULL);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) {
        ReleaseDC(NULL, dc);
    }
    return dpi > 0 ? (UINT)dpi : 96;
}
static UINT wxr_scale_factor_for_dpi(UINT dpi)
{
    static const UINT ok[] = {100, 120, 125, 140, 150, 160, 175, 180, 200, 225, 250, 300, 350, 400, 450, 500};
    UINT pct = dpi * 100 / 96, best = 100, i;
    for (i = 0; i < sizeof ok / sizeof ok[0]; i++) {
        if (abs((int)ok[i] - (int)pct) < abs((int)best - (int)pct)) {
            best = ok[i];
        }
    }
    return best;
}
static UINT wxr_system_scale_factor(void)
{
    return wxr_scale_factor_for_dpi(wxr_system_dpi());
}
__declspec(dllexport) UINT32 WINAPI GetScaleFactorForDevice(int type)
{
    UINT scale = wxr_system_scale_factor();
    static volatile LONG nlog;
    if (InterlockedIncrement(&nlog) <= 8) {
        slog("[dpi] GetScaleFactorForDevice(%d) -> %u%%", type, scale);
    }
    return scale;
}
__declspec(dllexport) void WINAPI TerminateProcessOnMemoryExhaustion(SIZE_T n)
{
    (void)n;
    TerminateProcess(GetCurrentProcess(), (UINT)STATUS_NO_MEMORY);
}
/* kernelbase (Win10): where a component keeps its state in the registry. Without state separation that is the default
   path handed in. Sizes are in bytes and include the terminator. windows.storage sizes its buffer with one call and
   fail-fasts when the next one disagrees (reading a file in an app's LocalState). */
__declspec(dllexport) DWORD WINAPI GetPersistedRegistryLocationW(PCWSTR source, PCWSTR def, PWSTR out, UINT cb,
                                                                 UINT *need)
{
    UINT n;
    (void)source;
    if (!def) {
        return ERROR_INVALID_PARAMETER;
    }
    n = (UINT)(wcslen(def) + 1) * sizeof(WCHAR);
    if (need) {
        *need = n;
    }
    if (!out || cb < n) {
        return ERROR_MORE_DATA;
    }
    memcpy(out, def, n);
    return ERROR_SUCCESS;
}
__declspec(dllexport) DWORD WINAPI GetPersistedRegistryValueW(PCWSTR a, PCWSTR b, PVOID c, PVOID d)
{
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    STUB_LOG("GetPersistedRegistryValueW");
    return ERROR_FILE_NOT_FOUND;
}
__declspec(dllexport) HRESULT WINAPI SHLoadIndirectString(PCWSTR src, PWSTR out, UINT cch, PVOID *reserved)
{
    typedef HRESULT(WINAPI * F)(PCWSTR, PWSTR, UINT, PVOID *);
    static F f;
    if (!f) {
        HMODULE m = LoadLibraryW(L"shlwapi.dll");
        if (m) {
            f = (F)GetProcAddress(m, "SHLoadIndirectString");
        }
    }
    return f ? f(src, out, cch, reserved) : E_NOTIMPL;
}
/* SHTaskPoolQueueTask (shcore, Win8+): runs an IComPoolTask (IUnknown + void Run()) on a shell pool thread. Win10
   windows.storage creates its broker statics this way and reads the result right after the call. Args seen: (pool 5,
   flags 0x21, apartment|0x40000000, NULL, task, NULL). Flag 0x20 (the caller waits) runs the task inline, as a
   temporary STA thread died with the object's apartment; every other call goes to a worker thread, since XAML's
   material-policy task waits on the UI thread that queued it. */
static DWORD WINAPI tp_worker(void *task)
{
    typedef void(STDMETHODCALLTYPE * RUN)(void *);
    typedef ULONG(STDMETHODCALLTYPE * REL)(void *);
    void **vt = WXR_VTBL(task);
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ((RUN)vt[3])(task);
    ((REL)vt[2])(task);
    if (SUCCEEDED(hr)) {
        CoUninitialize();
    }
    return 0;
}
/* Flag 0x4 (apt = the queuing thread): the task runs later in the caller's apartment. DataTransfer's GetTextAsync
   reads the OLE clipboard's data object, which only answers on the UI thread (elsewhere RPC_E_WRONG_THREAD, and .NET
   Native Calculator fail-fasts on paste). A worker calls back into the caller's COM context. */
typedef struct {
    void *task;
    IUnknown *ctx; /* IContextCallback of the caller */
} TpCtx;
typedef struct {
    DWORD id, res;
    void *user;
} TpComCallData;
static HRESULT STDMETHODCALLTYPE tp_ctx_call(TpComCallData *d)
{
    void *task = d->user;
    ((void(STDMETHODCALLTYPE *)(void *))WXR_VTBL(task)[3])(task);
    return S_OK;
}
static DWORD WINAPI tp_ctx_worker(void *p)
{
    /* IID_ICallbackWithNoReentrancyToApplicationSTA */
    static const GUID cb = {0x0A299774, 0x3E4E, 0xFC42, {0x1D, 0x9D, 0x72, 0xCE, 0xE1, 0x05, 0xCA, 0x57}};
    typedef HRESULT(STDMETHODCALLTYPE * CTXCALL)(void *, void *, TpComCallData *, REFIID, int, IUnknown *);
    TpCtx *c = (TpCtx *)p;
    TpComCallData d = {0, 0, c->task};
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED), r;
    r = ((CTXCALL)WXR_VTBL(c->ctx)[3])(c->ctx, (void *)tp_ctx_call, &d, &cb, 5, NULL);
    if (FAILED(r)) {
        slog("[tpool] task for the caller's apartment: ContextCallback -> 0x%08lx", (unsigned long)r);
    }
    c->ctx->lpVtbl->Release(c->ctx);
    ((ULONG(STDMETHODCALLTYPE *)(void *))WXR_VTBL(c->task)[2])(c->task);
    HeapFree(GetProcessHeap(), 0, c);
    if (SUCCEEDED(hr)) {
        CoUninitialize();
    }
    return 0;
}
__declspec(dllexport) HRESULT WINAPI SHTaskPoolQueueTask(DWORD pool, DWORD flags, DWORD apt, void *r9, void *task,
                                                         void **out)
{
    typedef void(STDMETHODCALLTYPE * RUN)(void *);
    typedef ULONG(STDMETHODCALLTYPE * ADD)(void *);
    void **vt;
    (void)r9;
    if (out) {
        *out = NULL;
    }
    if (!task) {
        return E_INVALIDARG;
    }
    vt = WXR_VTBL(task);
    /* flags 0x20 = the caller waits for the task. Apartment 0 = the pool's MTA: from an STA caller it runs on an MTA
       worker while the caller waits pumping COM (inline on the STA, windows.storage's data-layer objects answered
       E_NOINTERFACE). Other apartments (0x21 broker statics ...) stay inline. */
    if ((flags & 0x20) && apt == 0) {
        APTTYPE at = APTTYPE_MTA;
        APTTYPEQUALIFIER aq;
        HANDLE th;
        DWORD idx;
        if (SUCCEEDED(CoGetApartmentType(&at, &aq)) && (at == APTTYPE_STA || at == APTTYPE_MAINSTA)) {
            ((ADD)vt[1])(task);
            th = CreateThread(NULL, 0, tp_worker, task, 0, NULL);
            if (th) {
                CoWaitForMultipleHandles(0, INFINITE, 1, &th, &idx);
                CloseHandle(th);
                slog("[tpool] SHTaskPoolQueueTask pool=%lu flags=0x%lx apt=0x%lx (MTA worker, waited)", pool, flags,
                     apt);
                return S_OK;
            }
            ((void(STDMETHODCALLTYPE *)(void *))vt[2])(task);
        }
    }
    if (flags & 0x20) {
        slog("[tpool] SHTaskPoolQueueTask pool=%lu flags=0x%lx apt=0x%lx (inline)", pool, flags, apt);
        ((RUN)vt[3])(task);
        return S_OK;
    }
    slog("[tpool] SHTaskPoolQueueTask pool=%lu flags=0x%lx apt=0x%lx (worker)", pool, flags, apt);
    ((ADD)vt[1])(task);
    if (flags & 4) {
        /* IID_IContextCallback */
        static const GUID icc = {0x000001DA, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
        TpCtx *c = (TpCtx *)HeapAlloc(GetProcessHeap(), 0, sizeof *c);
        if (c && SUCCEEDED(CoGetObjectContext(&icc, (void **)&c->ctx))) {
            c->task = task;
            if (QueueUserWorkItem(tp_ctx_worker, c, WT_EXECUTEDEFAULT)) {
                return S_OK;
            }
            c->ctx->lpVtbl->Release(c->ctx);
        }
        if (c) {
            HeapFree(GetProcessHeap(), 0, c);
        }
    }
    if (!QueueUserWorkItem(tp_worker, task, WT_EXECUTEDEFAULT)) {
        tp_worker(task);
    }
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI SHTaskPoolAllowThreadReuse(void)
{
    return S_OK;
}
/* shcore (Win8+); Win7 has the same function in shlwapi as ordinal 278. The clipboard's ContentChanged event makes
   its listener window with it. */
__declspec(dllexport) HWND WINAPI SHCreateWorkerWindowW(WNDPROC proc, HWND parent, DWORD exstyle, DWORD style,
                                                        HMENU menu, LONG_PTR data)
{
    typedef HWND(WINAPI * PCWW)(WNDPROC, HWND, DWORD, DWORD, HMENU, LONG_PTR);
    HMODULE m = LoadLibraryW(L"shlwapi.dll");
    PCWW fn = m ? (PCWW)GetProcAddress(m, MAKEINTRESOURCEA(278)) : NULL;
    return fn ? fn(proc, parent, exstyle, style, menu, data) : NULL;
}
__declspec(dllexport) HRESULT WINAPI GetSecurityInfo_stub(void)
{
    return E_NOTIMPL;
}

/* ---------------- package identity (kernelbase / appmodel-state / psm): "not packaged" until R2 ---------------- */
#define PKGSTUB(name)                            \
    __declspec(dllexport) LONG WINAPI name(void) \
    {                                            \
        STUB_LOG(#name);                         \
        return ERROR_NO_PACKAGE_ID;              \
    }
/* Media Foundation policy queries (Win10 mfplat): an E_NOTIMPL made MFStartup fail. Codec loading: 0 = all codecs
   allowed. Media behaviours: callers pre-zero the BOOL, so S_OK = "not enabled". */
__declspec(dllexport) LONG WINAPI AppPolicyGetMediaFoundationCodecLoading(HANDLE token, int *policy)
{
    (void)token;
    if (policy) {
        *policy = 0;
    }
    return ERROR_SUCCESS;
}
__declspec(dllexport) HRESULT WINAPI IsMediaBehaviorEnabled(void *behavior, void *enabled)
{
    (void)behavior;
    (void)enabled;
    return S_OK;
}
/* Store media extensions (codec packages): none on Win7. The stub's success with a NULL factory crashed mfplat's
   CStoreByteStreamRegistrar. */
__declspec(dllexport) HRESULT WINAPI GetMediaExtensionCommunicationFactory(void **out)
{
    if (out) {
        *out = NULL;
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
/* the other CompPkgSup entry points ((0, HSTRING category, IVector<IPropertySet> **out)): no media component
   packages either - failures, which the callers handle */
__declspec(dllexport) HRESULT WINAPI GetMediaComponentPackageInfo(void *a, void *b, void **out)
{
    (void)a;
    (void)b;
    if (out) {
        *out = NULL;
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
__declspec(dllexport) HRESULT WINAPI InstantiateComponentFromPackage(void *a, void *b, void *c, void **out)
{
    (void)a;
    (void)b;
    (void)c;
    if (out) {
        *out = NULL;
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
__declspec(dllexport) HRESULT WINAPI GetServerForPMP(void **out)
{
    if (out) {
        *out = NULL;
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
/* callers pre-zero the BOOL */
__declspec(dllexport) HRESULT WINAPI RequireNetworkDuringMediaTaskCompletion(DWORD a, void *b)
{
    (void)a;
    (void)b;
    return S_OK;
}
/* GetCurrentPackageInfo/2/3, the *Context APIs, GetStagedPackagePathByFullName(2), AppXGetOSMaxVersionTested: see
   wxrpackage.inc GetPackageResourcesProperty is implemented with the package manifest properties in wxrpackage.inc. */
PKGSTUB(GetSystemMetadataPathForPackage)
PKGSTUB(GetPackageStatusForUser)
PKGSTUB(GetStagedPackageOrigin)

/* Win10 keeps the user's language list under HKCU\Control Panel\International\User Profile (Languages =
   REG_MULTI_SZ, one subkey per language); Win7 has no such key. Created once from the Win7 UI language (+ en-US as
   the fallback). */
static void ensure_user_profile_languages(void)
{
    static LONG done;
    HKEY k = NULL, lk;
    WCHAR langs[200] = L"";
    ULONG n = 0, sz = 190;
    DWORD i, len = 0;
    typedef BOOL(WINAPI * PGet)(DWORD, PULONG, PWSTR, PULONG);
    PGet g;
    if (InterlockedExchange(&done, 1)) {
        return;
    }
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", 0, NULL, 0,
                        KEY_READ | KEY_WRITE, NULL, &k, NULL)) {
        return;
    }
    /* already present */
    if (!RegQueryValueExW(k, L"Languages", NULL, NULL, NULL, &len) && len > 4) {
        RegCloseKey(k);
        return;
    }
    g = (PGet)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetUserPreferredUILanguages");
    if (g && g(MUI_LANGUAGE_NAME, &n, langs, &sz) && n) { /* langs is already a MULTI_SZ */
        for (len = 0; len < 190 && !(langs[len] == 0 && langs[len + 1] == 0); len++)
            ;
        len += 2;
    } else {
        lstrcpyW(langs, L"en-US");
        len = 6;
        langs[len] = 0;
    }
    {
        int has_en = 0;
        WCHAR *p;
        for (p = langs; *p; p += wcslen(p) + 1) {
            if (!_wcsnicmp(p, L"en-US", 5)) {
                has_en = 1;
            }
        }
        if (!has_en) {
            len = 0;
            for (p = langs; *p; p += wcslen(p) + 1) {
                len += (DWORD)wcslen(p) + 1;
            }
            lstrcpyW(langs + len, L"en-US");
            len += 6;
            langs[len] = 0;
            len++;
        }
    }
    RegSetValueExW(k, L"Languages", 0, REG_MULTI_SZ, (BYTE *)langs, len * 2);
    {
        WCHAR *p;
        for (p = langs; *p; p += wcslen(p) + 1) {
            if (!RegCreateKeyExW(k, p, 0, NULL, 0, KEY_WRITE, NULL, &lk, NULL)) {
                RegCloseKey(lk);
            }
        }
    }
    RegCloseKey(k);
    (void)i;
}
/* OpenGlobalizationUserSettingsKey(REGSAM sam, PCWSTR subkey|NULL, HKEY *out): HKCU\Control
   Panel\International[\subkey] */
__declspec(dllexport) LONG WINAPI OpenGlobalizationUserSettingsKey(DWORD sam, const WCHAR *sub, HKEY *out)
{
    WCHAR path[260];
    ensure_user_profile_languages();
    _snwprintf(path, 259, L"Control Panel\\International%s%s", (sub && *sub) ? L"\\" : L"", (sub && *sub) ? sub : L"");
    path[259] = 0;
    return RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, sam, out);
} /* state repository is unavailable on Win7: callers treat a failed Open as "no cache" */
__declspec(dllexport) LONG WINAPI SRCacheManager_Open(void)
{
    STUB_LOG("SRCacheManager_Open");
    return (LONG)0x80070426;
}
__declspec(dllexport) LONG WINAPI SRCacheContext_Open(void)
{
    STUB_LOG("SRCacheContext_Open");
    return (LONG)0x80070426;
}

/* Win10 lets PROCESS_QUERY_LIMITED_INFORMATION handles be used for GetModuleFileNameEx etc.; Win7 needs
   query+vm_read */
__declspec(dllexport) HANDLE WINAPI OpenProcess(DWORD access, BOOL inh, DWORD pid)
{
    typedef HANDLE(WINAPI * F)(DWORD, BOOL, DWORD);
    static F f;
    HANDLE h;
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("kernel32.dll"), "OpenProcess");
    }
    h = f(access, inh, pid);
    if ((access & 0x1000) && !(access & 0x410)) {
        HANDLE h2 = f(access | 0x410, inh, pid);
        if (h2) {
            if (h) {
                CloseHandle(h);
            }
            h = h2;
        }
    }
    return h;
}

/* ---- profapi private exports (Win10 ordinals 104/113/114 are imported by ordinal; names from the public PDB) ---- */
static HRESULT prof_copy(const WCHAR *src, WCHAR *buf, DWORD cch)
{
    size_t n = wcslen(src);
    if (!buf || n + 1 > cch) {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }
    memcpy(buf, src, (n + 1) * sizeof(WCHAR));
    return S_OK;
}
/* GetBasicProfileFolderPath(type, token, buf, cch): 1 Users, 2 Default, 3 Public, 4 ProgramData, 5/6 user profile, 7
   AppData, 8 Local AppData */
__declspec(dllexport) HRESULT WINAPI GetBasicProfileFolderPath(DWORD type, HANDLE tok, WCHAR *buf, DWORD cch)
{
    WCHAR v[MAX_PATH], t[MAX_PATH], *s;
    DWORD n = 0;
    (void)tok;
    switch (type) {
    case 4:
        n = GetEnvironmentVariableW(L"ALLUSERSPROFILE", v, MAX_PATH);
        break;
    case 5:
    case 6:
        n = GetEnvironmentVariableW(L"USERPROFILE", v, MAX_PATH);
        break;
    case 7:
        n = GetEnvironmentVariableW(L"APPDATA", v, MAX_PATH);
        break;
    case 8:
        n = GetEnvironmentVariableW(L"LOCALAPPDATA", v, MAX_PATH);
        break;
    case 1:
    case 2:
    case 3:
        n = GetEnvironmentVariableW(L"USERPROFILE", t, MAX_PATH);
        if (!n || n >= MAX_PATH) {
            break;
        }
        s = wcsrchr(t, L'\\');
        if (s) {
            *s = 0;
        }
        _snwprintf(v, MAX_PATH, L"%s%s", t, type == 1 ? L"" : type == 2 ? L"\\Default" : L"\\Public");
        v[MAX_PATH - 1] = 0;
        n = (DWORD)wcslen(v);
        break;
    }
    if (!n || n >= MAX_PATH) {
        return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);
    }
    return prof_copy(v, buf, cch);
}
LONG WINAPI GetCurrentPackageFamilyName(UINT32 *len, WCHAR *name);
static void prof_pkg_base(WCHAR *out)
{
    WCHAR pfn[256], la[MAX_PATH];
    UINT32 n = 256;
    pfn[0] = 0;
    GetCurrentPackageFamilyName(&n, pfn);
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH)) {
        la[0] = 0;
    }
    _snwprintf(out, MAX_PATH, L"%s\\Packages\\%s", la, pfn[0] ? pfn : L"unpackaged");
    out[MAX_PATH - 1] = 0;
}
/* GetAppContainerSpecificSubPath(sid_or_name, kind, buf, cch): per-package storage root */
__declspec(dllexport) HRESULT WINAPI GetAppContainerSpecificSubPath(void *id, void *kind, WCHAR *buf, DWORD cch)
{
    WCHAR p[MAX_PATH];
    (void)id;
    (void)kind;
    prof_pkg_base(p);
    CreateDirectoryW(p, NULL);
    return prof_copy(p, buf, cch);
}
/* GetAppContainerRegistryHandleFromName(name, reserved, subpath, sam, HKEY*):
   HKCU\Software\WXR\AppContainer\<name>\<subpath> */
__declspec(dllexport) HRESULT WINAPI GetAppContainerRegistryHandleFromName(const WCHAR *name, void *res,
                                                                           const WCHAR *sub, DWORD sam, HKEY *out)
{
    WCHAR path[600];
    LONG r;
    DWORD disp;
    (void)res;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (name && IsBadStringPtrW(name, 256)) {
        name = NULL;
    }
    _snwprintf(path, 599, L"Software\\WXR\\AppContainer\\%s%s%s", (name && *name) ? name : L"default",
               (sub && *sub) ? L"\\" : L"", (sub && *sub) ? sub : L"");
    path[599] = 0;
    r = RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, sam, NULL, out, &disp);
    return r ? HRESULT_FROM_WIN32(r) : S_OK;
}

/* combase / shcore private apartment + DPI helpers: single-apartment no-op emulation */
__declspec(dllexport) HRESULT WINAPI CoGetApartmentIdentifier(unsigned long long *id)
{
    if (!id) {
        return E_INVALIDARG;
    }
    *id = (unsigned long long)GetCurrentThreadId();
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI CoRegisterForApartmentShutdown(void *cb, unsigned long long *id, void **cookie)
{
    (void)cb;
    if (id) {
        *id = (unsigned long long)GetCurrentThreadId();
    }
    if (cookie) {
        *cookie = (void *)(ULONG_PTR)1;
    }
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI CoRegisterServerShutdownDelay(DWORD ms)
{
    (void)ms;
    return S_OK;
}
/* combase's count of a shared (svchost) service's clients, imported by ordinal (66-68, names from the public PDB):
   a service stops itself when CoReleaseSharedService returns 0 (TokenBroker did, right after starting). Here the
   broker hosts the service for its whole life (wxroop.inc), so the count never drops below 1. */
static LONG g_svc_refs = 1;
__declspec(dllexport) HRESULT WINAPI CoGetSharedServiceId(DWORD *id)
{
    if (!id) {
        return E_POINTER;
    }
    *id = 1;
    return S_OK;
}
__declspec(dllexport) ULONG WINAPI CoAddRefSharedService(DWORD id)
{
    (void)id;
    return (ULONG)InterlockedIncrement(&g_svc_refs);
}
__declspec(dllexport) ULONG WINAPI CoReleaseSharedService(DWORD id)
{
    LONG n = g_svc_refs;
    (void)id;
    while (n > 1 && InterlockedCompareExchange(&g_svc_refs, n - 1, n) != n) {
        n = g_svc_refs;
    }
    return (ULONG)(n > 1 ? n - 1 : 1);
}
__declspec(dllexport) void WINAPI CoSignalPendingGitRegistrationWaits(void)
{}
__declspec(dllexport) HRESULT WINAPI RegisterScaleChangeNotificationsForWindow(HWND h, void *sink, void *ctx,
                                                                               DWORD *cookie)
{
    (void)h;
    (void)sink;
    (void)ctx;
    if (cookie) {
        *cookie = 1;
    }
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI RevokeScaleChangeNotificationsForWindow(HWND h, DWORD cookie)
{
    (void)h;
    (void)cookie;
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI RegisterScaleChangeSinkForWindow(void *a, void *b, void *c)
{
    (void)a;
    (void)b;
    (void)c;
    return S_OK;
}
