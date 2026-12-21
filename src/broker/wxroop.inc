/* wxroop.inc - Windows 10 services that serve WinRT classes out of process, hosted in the broker. Included by
   wxrsvc.c. On Windows 10, Windows.Internal.Security.Authentication.Web.TokenBrokerInternal (the account pane's
   token broker) is registered with ActivationType 1, Server TokenBroker: the TokenBroker service (svchost,
   TokenBroker.dll) registers it with RoRegisterActivationFactories from its ServiceMain, and an app's
   RoGetActivationFactory reaches it through COM. Here the broker calls that ServiceMain (the layer keeps the
   registrations, wxrwin8.inc) and serves the factories on its pipe (wxrbroker.inc):
     factory\t<class>\t<iid>   -> "ok\t<hex>" (the factory's iid interface marshaled for this machine),
                                  "none" (no hosted service registered that class) or "error <hresult>"
   An app's layer asks for classes nothing in the app serves (oop_factory, wxrbuiltin.inc). The services run as this
   user, not as SYSTEM. TokenBroker.dll and usermgr.dll (g_oop_svc) are in the root only with the msa component. */
#include <objbase.h>
typedef HRESULT(WINAPI *PServeFactory)(const WCHAR *, const GUID *, IStream *);
static PServeFactory g_oop_serve;
/* the hosted services: name (what ServiceMain is told) and DLL. Each needs its component's files in the root. */
static struct {
    WCHAR *name;
    const char *dll;
    void(WINAPI *main)(DWORD, LPWSTR *);
} g_oop_svc[] = {
        {L"TokenBroker", "TokenBroker.dll", NULL}, /* the account pane's token broker (msa) */
        {L"UserManager", "usermgr.dll", NULL},     /* Windows.System.Internal.UserManager: the signed-in users (msa) */
        {L"wlidsvc", "wlidsvc.dll", NULL},       /* the Microsoft account service (liveidsvc RPC) the WAM extension and wlidcli call (msa) */
};
/* WXR_TBTRACE=<rva>:<name>,<rva>:<name>...  (debug aid): logs each call into the TokenBroker.dll function at that RVA and
   the value it returns ("[tbtrace] name -> 0x..."). INT3 at the entry, a one-shot INT3 at the return address, a trap
   flag step to put the entry back. A debugger cannot be attached to the broker (its RPC breaks), so this does it. */
#define TBT_MAX 4000
static struct {
    BYTE *at;
    BYTE orig;
    char name[40];
} g_tbt[TBT_MAX];
static int g_tbt_n;
static __declspec(thread) struct {
    BYTE *rearm;
    BYTE *ret;
    BYTE retorig;
    int idx;
    ULONG_PTR a1;
    ULONG_PTR a2, a4, a3;
    ULONG_PTR a7, a9; /* BCryptDecrypt: the output buffer (7th argument) and the result length pointer (9th) */
} t_tbt_state[8];
static __declspec(thread) int t_tbt_depth;
static void tbt_poke(BYTE *p, BYTE v)
{
    DWORD old;
    VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old);
    *p = v;
    VirtualProtect(p, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 1);
}
/* A request body for the log with the secrets taken out: the text of an element, and the value of an attribute, whose name
   holds pass / secret / key / token / cred / sig / cert / blob / ticket (any case) is replaced by its length. The shape
   of the request (names, device info, ids) stays, which is what the trace is for. */
static int tbt_secret_name(const char *n, int len)
{
    static const char *const w[] = {"pass", "secret", "key", "token", "cred", "sig", "cert", "blob", "ticket", "pwd", "proof",
                                    "cipher", "encrypted", "binary"};
    char lo[64];
    int i, k;
    if (len > 63) {
        len = 63;
    }
    for (i = 0; i < len; i++) {
        lo[i] = (n[i] >= 'A' && n[i] <= 'Z') ? (char)(n[i] + 32) : n[i];
    }
    lo[len] = 0;
    for (k = 0; k < (int)(sizeof w / sizeof w[0]); k++) {
        if (strstr(lo, w[k])) {
            return 1;
        }
    }
    return 0;
}
static void tbt_redact(const char *s, int n, char *out, int cap)
{
    int i = 0, o = 0, secret_text = 0;
    char tag[64];
    while (i < n && o < cap - 40) {
        if (s[i] == '<') {
            int j = i + 1, tl = 0, closing = 0;
            if (j < n && s[j] == '/') {
                closing = 1;
                j++;
            }
            while (j < n && s[j] != '>' && s[j] != ' ' && s[j] != '/' && tl < 63) {
                tag[tl++] = s[j++];
            }
            tag[tl] = 0;
            secret_text = (!closing && tbt_secret_name(tag, tl)) ? 1 : 0;
            while (i < n && s[i] != '>' && o < cap - 40) { /* the tag with its attributes */
                if (s[i] == '=' && i + 1 < n && (s[i + 1] == '"' || s[i + 1] == 0x27)) {
                    int a = i - 1, al = 0, q = s[i + 1], v = i + 2, vl = 0;
                    while (a >= 0 && s[a] != ' ' && s[a] != '<') {
                        a--;
                        al++;
                    }
                    while (v + vl < n && s[v + vl] != q) {
                        vl++;
                    }
                    if (tbt_secret_name(s + a + 1, al)) {
                        o += wsprintfA(out + o, "=%c<redacted %d>%c", q, vl, q);
                        i = v + vl + 1;
                        continue;
                    }
                }
                out[o++] = s[i++];
            }
        } else {
            int t0 = i;
            while (i < n && s[i] != '<') {
                i++;
            }
            if ((secret_text || i - t0 > 120) && i > t0) { /* (a long text is a token, a key or a blob: never shown) */
                o += wsprintfA(out + o, "<redacted %d>", i - t0);
            } else {
                int c = i - t0;
                if (o + c > cap - 40) {
                    c = cap - 40 - o;
                }
                memcpy(out + o, s + t0, c);
                o += c;
            }
            secret_text = 0;
        }
    }
    out[o] = 0;
}
/* every return address the tracer has put an INT3 on, with the byte that was there: an exception that unwinds past a traced
   function never reaches its return, leaving a stale INT3 behind; when one fires with no call waiting, the byte goes back */
static struct {
    BYTE *at;
    BYTE orig;
} g_tbt_pend[2048];
static volatile LONG g_tbt_npend;
static void tbt_pend_add(BYTE *at, BYTE orig)
{
    LONG i, n = g_tbt_npend;
    for (i = 0; i < n; i++) {
        if (g_tbt_pend[i].at == at) {
            return;
        }
    }
    if (n < 2048) {
        g_tbt_pend[n].orig = orig;
        g_tbt_pend[n].at = at;
        g_tbt_npend = n + 1;
    }
}
static int tbt_pend_restore(BYTE *at)
{
    LONG i, n = g_tbt_npend;
    for (i = 0; i < n; i++) {
        if (g_tbt_pend[i].at == at) {
            DWORD old;
            VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old);
            *at = g_tbt_pend[i].orig;
            VirtualProtect(at, 1, old, &old);
            FlushInstructionCache(GetCurrentProcess(), at, 1);
            return 1;
        }
    }
    return 0;
}
static void tbt_log_long(const char *tag, const char *s)
{ /* the log line is cut at ~600 characters: a long text goes out in pieces */
    int n = (int)strlen(s), k = 0;
    while (k < n) {
        char part[460];
        int c = n - k > 450 ? 450 : n - k;
        memcpy(part, s + k, c);
        part[c] = 0;
        L("[tbtrace]   %s %d: %s", tag, k / 450, part);
        k += c;
    }
}
static LONG CALLBACK tbt_veh(EXCEPTION_POINTERS *e)
{
    BYTE *ip = (BYTE *)e->ExceptionRecord->ExceptionAddress;
    int i;
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT) {
        for (i = 0; i < g_tbt_n; i++) {
            if (g_tbt[i].at == ip) {
                BYTE *ret = *(BYTE **)e->ContextRecord->Rsp;
                if (strstr(g_tbt[i].name, "WinHttpOpenRequest") && e->ContextRecord->R8 > 0x10000 &&
                    !IsBadReadPtr((void *)e->ContextRecord->R8, 8)) {
                    L("[tbtrace]   request path: %.200ls", (WCHAR *)e->ContextRecord->R8); /* (the object name: a path and query) */
                }
                if (strstr(g_tbt[i].name, "WinHttpOpen") && !strstr(g_tbt[i].name, "OpenRequest") && e->ContextRecord->Rcx > 0x10000 &&
                    !IsBadReadPtr((void *)e->ContextRecord->Rcx, 8)) {
                    L("[tbtrace]   user agent: %.300ls", (WCHAR *)e->ContextRecord->Rcx);
                }
                if (strstr(g_tbt[i].name, "WinHttpAddRequestHeaders") && e->ContextRecord->Rdx > 0x10000 &&
                    !IsBadReadPtr((void *)e->ContextRecord->Rdx, 8)) {
                    L("[tbtrace]   added headers: %.600ls", (WCHAR *)e->ContextRecord->Rdx); /* (no cookies or auth: the device request has none) */
                }
                if (strstr(g_tbt[i].name, "WinHttpSendRequest") && e->ContextRecord->Rdx > 0x10000 && (LONG)e->ContextRecord->R8 > 0 &&
                    !IsBadReadPtr((void *)e->ContextRecord->Rdx, 8)) {
                    L("[tbtrace]   send headers: %.600ls", (WCHAR *)e->ContextRecord->Rdx);
                }
                if (strstr(g_tbt[i].name, "WinHttpSendRequest") || strstr(g_tbt[i].name, "WinHttpWriteData")) {
                    const char *buf;
                    DWORD len;
                    if (strstr(g_tbt[i].name, "WriteData")) {
                        buf = (const char *)e->ContextRecord->Rdx;
                        len = (DWORD)e->ContextRecord->R8;
                    } else {
                        buf = (const char *)e->ContextRecord->R9; /* lpOptional; its length is the 5th argument */
                        len = !IsBadReadPtr((void *)(e->ContextRecord->Rsp + 0x28), 4) ? *(DWORD *)(e->ContextRecord->Rsp + 0x28) : 0;
                    }
                    if (buf && len && len < 20000 && !IsBadReadPtr(buf, len)) {
                        static char red[6000];
                        tbt_redact(buf, (int)len, red, sizeof red);
                        L("[tbtrace]   request body (%lu bytes, secrets redacted) follows", (unsigned long)len);
                        tbt_log_long("req", red);
                    }
                }
                if (strncmp(g_tbt[i].name, "ntdll.dll!Nt", 12)) { /* (the Nt* functions: only their failures are logged) */
                    L("[tbtrace] t%lu %s called (rcx=%p rdx=%p r8=%p r9=%p)", GetCurrentThreadId(), g_tbt[i].name, (void *)e->ContextRecord->Rcx,
                      (void *)e->ContextRecord->Rdx, (void *)e->ContextRecord->R8, (void *)e->ContextRecord->R9);
                }
                if (strncmp(g_tbt[i].name, "ntdll.dll!Nt", 12)) {
                    /* who called: the return address as module+offset, and the caller's own return address (the frame above) */
                    MEMORY_BASIC_INFORMATION mbi;
                    char nm[MAX_PATH];
                    if (VirtualQuery(ret, &mbi, sizeof mbi) && mbi.AllocationBase &&
                        GetModuleFileNameA((HMODULE)mbi.AllocationBase, nm, sizeof nm)) {
                        const char *b = strrchr(nm, 0x5C);
                        L("[tbtrace]   from %s+0x%lx", b ? b + 1 : nm, (unsigned long)(ret - (BYTE *)mbi.AllocationBase));
                    }
                }
                if (strstr(g_tbt[i].name, "CoMarshalInterface") && !IsBadReadPtr((void *)e->ContextRecord->Rdx, 16)) {
                    const GUID *g = (const GUID *)e->ContextRecord->Rdx;
                    L("[tbtrace]   marshal iid {%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", g->Data1, g->Data2, g->Data3,
                      g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
                }
                if (strstr(g_tbt[i].name, "MapSendError") && !IsBadReadPtr((void *)e->ContextRecord->Rcx, 4)) {
                    L("[tbtrace]   in: error value 0x%08lX", *(DWORD *)e->ContextRecord->Rcx); /* (the HRESULT the function maps, by pointer) */
                }
                if (strstr(g_tbt[i].name, "CoGetPSClsid") &&!IsBadReadPtr((void *)e->ContextRecord->Rcx, 16)) {
                    const GUID *g = (const GUID *)e->ContextRecord->Rcx;
                    L("[tbtrace]   iid {%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", g->Data1, g->Data2, g->Data3, g->Data4[0],
                      g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
                }
                if (strstr(g_tbt[i].name, "CoUnmarshalInterface") &&!IsBadReadPtr((void *)e->ContextRecord->Rcx, 8)) {
                    /* the OBJREF in the stream: signature, flags (1 standard, 2 handler, 4 custom), iid, then the class */
                    IStream *s = (IStream *)e->ContextRecord->Rcx, *c = NULL;
                    BYTE b[64];
                    ULONG got = 0;
                    if (SUCCEEDED(s->lpVtbl->Clone(s, &c)) && c) {
                        memset(b, 0, sizeof b);
                        c->lpVtbl->Read(c, b, sizeof b, &got);
                        L("[tbtrace]   objref %lu bytes: flags %lu, iid %08lX; +24: %02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x%02x%02x", got,
                          *(DWORD *)(b + 4), *(DWORD *)(b + 8), b[24], b[25], b[26], b[27], b[28], b[29], b[30], b[31], b[32], b[33],
                          b[34], b[35], b[36], b[37], b[38], b[39]);
                        c->lpVtbl->Release(c);
                    }
                }
                tbt_poke(ip, g_tbt[i].orig);
                if (t_tbt_depth < 8) {
                    t_tbt_state[t_tbt_depth].rearm = ip;
                    t_tbt_state[t_tbt_depth].ret = ret;
                    {
                        BYTE ob = *ret;
                        LONG q, nq = g_tbt_npend;
                        if (ob == 0xCC) { /* already marked (a stale or a pending one): the byte that was there is in the table */
                            for (q = 0; q < nq; q++) {
                                if (g_tbt_pend[q].at == ret) {
                                    ob = g_tbt_pend[q].orig;
                                    break;
                                }
                            }
                        } else {
                            tbt_pend_add(ret, ob);
                        }
                        t_tbt_state[t_tbt_depth].retorig = ob;
                    }
                    t_tbt_state[t_tbt_depth].idx = i;
                    t_tbt_state[t_tbt_depth].a1 = e->ContextRecord->Rcx;
                    t_tbt_state[t_tbt_depth].a2 = e->ContextRecord->Rdx;
                    t_tbt_state[t_tbt_depth].a3 = e->ContextRecord->R8;
                    t_tbt_state[t_tbt_depth].a4 = e->ContextRecord->R9;
                    t_tbt_state[t_tbt_depth].a7 = 0;
                    t_tbt_state[t_tbt_depth].a9 = 0;
                    if (strstr(g_tbt[i].name, "BCryptDecrypt") && !IsBadReadPtr((void *)(e->ContextRecord->Rsp + 0x50), 8)) {
                        t_tbt_state[t_tbt_depth].a7 = *(ULONG_PTR *)(e->ContextRecord->Rsp + 0x38);
                        t_tbt_state[t_tbt_depth].a9 = *(ULONG_PTR *)(e->ContextRecord->Rsp + 0x48);
                    }
                    tbt_poke(ret, 0xCC);
                    t_tbt_depth++;
                }
                e->ContextRecord->EFlags |= 0x100; /* one step, then the entry goes back */
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
        for (i = t_tbt_depth - 1; i >= 0; i--) {
            if (t_tbt_state[i].ret == ip) {
                if (strncmp(g_tbt[t_tbt_state[i].idx].name, "ntdll.dll!Nt", 12)) {
                    L("[tbtrace] t%lu %s -> 0x%08lX", GetCurrentThreadId(), g_tbt[t_tbt_state[i].idx].name, (unsigned long)e->ContextRecord->Rax);
                    if (e->ContextRecord->Rax == 0 && t_tbt_state[i].a7 > 0x10000 && t_tbt_state[i].a9 > 0x10000 &&
                        !IsBadReadPtr((void *)t_tbt_state[i].a9, 4)) {
                        ULONG n = *(ULONG *)t_tbt_state[i].a9;
                        if (n > 0 && n < 8000 && !IsBadReadPtr((void *)t_tbt_state[i].a7, n)) {
                            const char *p = (const char *)t_tbt_state[i].a7;
                            if (p[0] == '<' || ((BYTE)p[0] == 0xEF && (BYTE)p[1] == 0xBB)) { /* only XML text: the decrypted reply parts */
                                static char red[6000];
                                tbt_redact(p, (int)n, red, sizeof red);
                                L("[tbtrace]   decrypted %lu bytes (redacted) follows", (unsigned long)n);
                                tbt_log_long("dec", red);
                            }
                        }
                    }
                } else {
                    /* kernel-level opens that came back "not found": the object name (a UNICODE_STRING in OBJECT_ATTRIBUTES, or the value name) */
                    ULONG st = (ULONG)e->ContextRecord->Rax;
                    if (st == 0xC0000034 || st == 0xC000003A || st == 0xC0000033 || st == 0xC0000035) {
                        const char *fn = g_tbt[t_tbt_state[i].idx].name + 10;
                        ULONG_PTR oa = 0, un = 0;
                        if (strstr(fn, "NtCreateFile") || strstr(fn, "NtOpenFile") || strstr(fn, "NtOpenKey")) {
                            oa = t_tbt_state[i].a3; /* r8: POBJECT_ATTRIBUTES */
                        } else if (strstr(fn, "NtQueryAttributesFile") || strstr(fn, "NtQueryFullAttributesFile")) {
                            oa = t_tbt_state[i].a1; /* rcx */
                        } else if (strstr(fn, "NtQueryValueKey") || strstr(fn, "NtDeleteValueKey")) {
                            un = t_tbt_state[i].a2; /* rdx: PUNICODE_STRING value name */
                        }
                        if (oa > 0x10000 && !IsBadReadPtr((void *)oa, 24)) {
                            un = *(ULONG_PTR *)(oa + 16);
                        }
                        if (un > 0x10000 && !IsBadReadPtr((void *)un, 16)) {
                            USHORT len = *(USHORT *)un;
                            WCHAR *buf = *(WCHAR **)(un + 8);
                            if (buf && len < 1000 && !IsBadReadPtr(buf, len)) {
                                WCHAR nm[512];
                                memcpy(nm, buf, len);
                                nm[len / 2] = 0;
                                L("[tbtrace]   KERNEL NOT FOUND %s 0x%08lX: %.300ls", fn, st, nm);
                            }
                        }
                    }
                }
                {
                    /* registry values/keys and files that were not found (error 2, or INVALID_HANDLE/-1 for files) */
                    const char *fn = g_tbt[t_tbt_state[i].idx].name;
                    ULONG_PTR rx = e->ContextRecord->Rax;
                    ULONG_PTR s = 0;
                    int wide = 1;
                    if (rx == 2 && strstr(fn, "RegQueryValueExW")) { s = t_tbt_state[i].a2; }
                    else if (rx == 2 && strstr(fn, "RegQueryValueExA")) { s = t_tbt_state[i].a2; wide = 0; }
                    else if (rx == 2 && strstr(fn, "RegGetValueW")) { s = t_tbt_state[i].a3; }
                    else if (rx == 2 && strstr(fn, "RegOpenKeyExW")) { s = t_tbt_state[i].a2; }
                    else if (rx == 2 && strstr(fn, "RegOpenKeyExA")) { s = t_tbt_state[i].a2; wide = 0; }
                    else if (rx != 0 && rx < 0x10000 && strstr(fn, "RegSetValueExW")) { s = t_tbt_state[i].a2; }
                    else if (rx != 0 && rx < 0x10000 && strstr(fn, "RegCreateKeyExW")) { s = t_tbt_state[i].a2; }
                    else if (rx != 0 && rx < 0x10000 && strstr(fn, "RegSetKeyValueW")) { s = t_tbt_state[i].a3; }
                    else if (rx != 0 && rx < 0x10000 && strstr(fn, "RegDelete")) { s = t_tbt_state[i].a2; }
                    else if (rx == 0 && strstr(fn, "!WinHttp")) { L("[tbtrace]   FAILED %s (GetLastError %lu)", fn, GetLastError()); }
                    else if (rx == 0 && strstr(fn, "CryptProtectData")) { L("[tbtrace]   FAILED %s (GetLastError %lu)", fn, GetLastError()); }
                    else if (rx == 0 && strstr(fn, "CryptUnprotectData")) { L("[tbtrace]   FAILED %s (GetLastError %lu)", fn, GetLastError()); }
                    else if (((LONG)rx == -1 || rx == 0xFFFFFFFFFFFFFFFFull) && strstr(fn, "CreateFileW")) { s = t_tbt_state[i].a1; }
                    else if ((rx & 0xFFFFFFFF) == 0xFFFFFFFF && strstr(fn, "GetFileAttributesW")) { s = t_tbt_state[i].a1; }
                    if (s > 0x10000 && !IsBadReadPtr((void *)s, 4) && strstr(fn, "Reg") && rx != 0) {
                        /* which key: the handle's full path (NtQueryKey, KeyNameInformation) */
                        typedef LONG(NTAPI * PNtQueryKey)(HANDLE, int, void *, ULONG, ULONG *);
                        static PNtQueryKey nqk;
                        BYTE kb[1100];
                        ULONG got = 0;
                        HKEY hk = (HKEY)t_tbt_state[i].a1;
                        if (!nqk) {
                            nqk = (PNtQueryKey)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryKey");
                        }
                        if ((ULONG_PTR)hk >= 0x80000000ull && (ULONG_PTR)hk < 0x80000010ull) {
                            L("[tbtrace]   in predefined key 0x%lx", (unsigned long)(ULONG_PTR)hk);
                        } else if (nqk && nqk(hk, 3, kb, sizeof kb - 4, &got) >= 0 && got > 4) {
                            *(WCHAR *)(kb + 4 + *(ULONG *)kb) = 0;
                            L("[tbtrace]   in key %.260ls", (WCHAR *)(kb + 4));
                        }
                        if (strstr(fn, "RegGetValueW") && t_tbt_state[i].a2 > 0x10000 && !IsBadReadPtr((void *)t_tbt_state[i].a2, 4)) {
                            L("[tbtrace]   subkey %.200ls", (WCHAR *)t_tbt_state[i].a2);
                        }
                    }
                    if (s > 0x10000 && !IsBadReadPtr((void *)s, 4)) {
                        if (wide) {
                            L("[tbtrace]   NOT FOUND/FAILED(%lu) %s: %.200ls", (unsigned long)(rx & 0xFFFFFFFF), fn, (WCHAR *)s);
                        } else {
                            L("[tbtrace]   NOT FOUND/FAILED(%lu) %s: %.200s", (unsigned long)(rx & 0xFFFFFFFF), fn, (char *)s);
                        }
                    }
                }
                if (e->ContextRecord->Rax && strstr(g_tbt[t_tbt_state[i].idx].name, "WinHttpQueryHeaders") &&
                    !IsBadReadPtr((void *)t_tbt_state[i].a4, 4)) {
                    L("[tbtrace]   http status/value %lu", *(DWORD *)t_tbt_state[i].a4); /* (info level 0x20000013 = status code) */
                }
                if (e->ContextRecord->Rax && strstr(g_tbt[t_tbt_state[i].idx].name, "WinHttpReadData") &&
                    !IsBadReadPtr((void *)t_tbt_state[i].a4, 4)) {
                    DWORD n = *(DWORD *)t_tbt_state[i].a4;
                    if (n > 4000) {
                        n = 4000;
                    }
                    if (n && !IsBadReadPtr((void *)t_tbt_state[i].a2, n)) {
                        static char red[6000];
                        tbt_redact((const char *)t_tbt_state[i].a2, (int)n, red, sizeof red);
                        L("[tbtrace]   body (%lu bytes read, tokens and long values redacted) follows", *(DWORD *)t_tbt_state[i].a4);
                        tbt_log_long("resp", red);
                    }
                }
                if (strstr(g_tbt[t_tbt_state[i].idx].name, "CoMarshalInterface") && (LONG)e->ContextRecord->Rax >= 0 &&
                    !IsBadReadPtr((void *)t_tbt_state[i].a1, 8)) {
                    /* what the object put in the stream: flags (1 standard, 4 custom: the unmarshal class follows the iid) */
                    IStream *s = (IStream *)t_tbt_state[i].a1, *c = NULL;
                    BYTE b[64];
                    ULONG got = 0;
                    LARGE_INTEGER z;
                    z.QuadPart = 0;
                    if (SUCCEEDED(s->lpVtbl->Clone(s, &c)) && c) {
                        c->lpVtbl->Seek(c, z, STREAM_SEEK_SET, NULL);
                        memset(b, 0, sizeof b);
                        c->lpVtbl->Read(c, b, sizeof b, &got);
                        if (*(DWORD *)(b + 4) == 4) {
                            const GUID *g = (const GUID *)(b + 24);
                            L("[tbtrace]   marshaled custom, class {%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", g->Data1, g->Data2,
                              g->Data3, g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
                        }
                        c->lpVtbl->Release(c);
                    }
                }
                tbt_poke(ip, t_tbt_state[i].retorig);
                t_tbt_depth = i;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
    } else if (e->ExceptionRecord->ExceptionCode == EXCEPTION_SINGLE_STEP) {
        for (i = 0; i < g_tbt_n; i++) {
            if (t_tbt_depth > 0 && t_tbt_state[t_tbt_depth - 1].rearm == g_tbt[i].at) {
                tbt_poke(g_tbt[i].at, 0xCC);
                t_tbt_state[t_tbt_depth - 1].rearm = NULL;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
    }
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT && tbt_pend_restore(ip)) {
        return EXCEPTION_CONTINUE_EXECUTION; /* a stale return breakpoint (the call it belonged to never returned): removed */
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void tbt_arm_at(BYTE *at, const char *name)
{
    if (g_tbt_n >= TBT_MAX) {
        return;
    }
    lstrcpynA(g_tbt[g_tbt_n].name, name, sizeof g_tbt[g_tbt_n].name);
    g_tbt[g_tbt_n].at = at;
    g_tbt[g_tbt_n].orig = *at;
    g_tbt_n++;
    tbt_poke(at, 0xCC);
}
static void tbt_arm(HMODULE m, DWORD rva, const char *name)
{
    tbt_arm_at((BYTE *)m + rva, name);
}
static void tbt_arm_export(const char *spec)
{ /* "module!export" */
    char mod[64], *bang;
    HMODULE h;
    FARPROC p;
    lstrcpynA(mod, spec, sizeof mod);
    bang = strchr(mod, 0x21);
    if (!bang) {
        return;
    }
    *bang++ = 0;
    h = LoadLibraryA(mod);
    p = h ? GetProcAddress(h, bang) : NULL;
    if (p) {
        tbt_arm_at((BYTE *)p, spec);
    } else {
        L("[tbtrace] %s: not found", spec);
    }
}
static void tbt_install(HMODULE m)
{
    char spec[1024], *tok;
    if (!GetEnvironmentVariableA("WXR_TBTRACE", spec, sizeof spec)) {
        return;
    }
    AddVectoredExceptionHandler(1, tbt_veh);
    if (spec[0] == '@') { /* a file of "<rva hex> <name>" lines */
        FILE *f = fopen(spec + 1, "r");
        char ln[300];
        while (f && fgets(ln, sizeof ln, f)) {
            char *sp = strchr(ln, ' ');
            if (!sp && strchr(ln, 0x21)) { /* "module!export": an exported function */
                ln[strcspn(ln, "\r\n")] = 0;
                tbt_arm_export(ln);
            } else if (sp) {
                char *plus;
                *sp++ = 0;
                sp[strcspn(sp, "\r\n")] = 0;
                if ((plus = strchr(ln, 0x2B)) != NULL) { /* "module+<rva> name": a function of another module (wlidsvc...) */
                    HMODULE mm;
                    *plus++ = 0;
                    mm = GetModuleHandleA(ln);
                    if (mm) {
                        tbt_arm(mm, (DWORD)strtoul(plus, NULL, 16), sp);
                    }
                } else {
                    tbt_arm(m, (DWORD)strtoul(ln, NULL, 16), sp);
                }
            }
        }
        if (f) {
            fclose(f);
        }
    } else {
        for (tok = strtok(spec, ","); tok; tok = strtok(NULL, ",")) {
            char *c = strchr(tok, ':');
            if (strchr(tok, 0x2B)) { /* "module+rva:name" */
                char mod[64], *plus;
                lstrcpynA(mod, tok, sizeof mod);
                plus = strchr(mod, 0x2B);
                *plus++ = 0;
                if (GetModuleHandleA(mod)) {
                    tbt_arm(GetModuleHandleA(mod), (DWORD)strtoul(plus, NULL, 16), c ? c + 1 : tok);
                }
            } else if (strchr(tok, 0x21)) {
                tbt_arm_export(tok);
            } else {
                tbt_arm(m, (DWORD)strtoul(tok, NULL, 16), c ? c + 1 : tok);
            }
        }
    }
    L("[tbtrace] %d entry points armed", g_tbt_n);
}
static DWORD WINAPI dump_after_thread(LPVOID x)
{
    Sleep((DWORD)(INT_PTR)x * 1000);
    L("WXR_DUMPAFTER: dumping all threads");
    dump_all();
    return 0;
}
static DWORD WINAPI oop_service_thread(LPVOID x)
{
    int i = (int)(INT_PTR)x;
    LPWSTR sv[2] = {g_oop_svc[i].name, NULL};
    g_oop_svc[i].main(1, sv);
    L("%ls: ServiceMain returned", g_oop_svc[i].name);
    return 0;
}
/* On Windows 10, winlogon tells the UserManager service of each logon (usermgrcli.dll's UMgrInformUserLogon, the logon
   token passed as a [system_handle]); without it the service knows no user and every UMgrQueryUserContext fails with
   ERROR_NO_SUCH_LOGON_SESSION. The broker starts the service, so it plays winlogon's part with this user's token.
   usermgrcli.dll is loaded already: usermgr.dll imports it. */
static void oop_usermgr_logon(void)
{
    typedef HRESULT(WINAPI * PInform)(HANDLE);
    HMODULE cli = GetModuleHandleA("usermgrcli.dll");
    PInform inform = cli ? (PInform)GetProcAddress(cli, "UMgrInformUserLogon") : NULL;
    HANDLE t = NULL, p = NULL;
    HRESULT hr;
    int i;
    if (!inform) {
        L("UserManager: no UMgrInformUserLogon (usermgrcli.dll not loaded)");
        return;
    }
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &t) ||
        !DuplicateTokenEx(t, MAXIMUM_ALLOWED, NULL, SecurityImpersonation, TokenPrimary, &p)) {
        L("UserManager: this user's token not opened (%lu)", GetLastError());
        if (t) {
            CloseHandle(t);
        }
        return;
    }
    CloseHandle(t);
    /* the service registers its endpoint from ServiceMain: until then the call finds none (RPC_S_SERVER_UNAVAILABLE,
       EPT_S_NOT_REGISTERED) */
    for (i = 0; (hr = inform(p)) == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) ||
                hr == HRESULT_FROM_WIN32(EPT_S_NOT_REGISTERED);
         i++) {
        if (i == 40) {
            break;
        }
        Sleep(250);
    }
    CloseHandle(p);
    L("UserManager: logon of this user reported -> 0x%08lX", (unsigned long)hr);
}
/* The services are manual-start: nothing of them is loaded or running until the first request for one of their classes
   (oop_factory_reply). A broker that never serves an account request has no MSA threads, and exits at once. */
static char g_oop_root[MAX_PATH];
static volatile LONG g_oop_state; /* 0 not started, 1 starting, 2 started */
static void oop_services_start(void);
static void oop_start(const char *root)
{
    HMODULE layer = GetModuleHandleA("wxrsys.dll");
    lstrcpynA(g_oop_root, root, MAX_PATH);
    g_oop_serve = layer ? (PServeFactory)GetProcAddress(layer, "WxrServeFactory") : NULL;
    if (!g_oop_serve) {
        L("[oop] no services hosted: the layer has no WxrServeFactory");
        return;
    }
    {
        /* WXR_DUMPAFTER=<seconds> (debug aid): the stacks of all threads of the broker, once, after that long (a hang) */
        char w[16];
        if (GetEnvironmentVariableA("WXR_DUMPAFTER", w, sizeof w)) {
            CreateThread(NULL, 0, dump_after_thread, (LPVOID)(INT_PTR)atoi(w), 0, NULL);
        }
    }
}
/* the class a hosted service serves: the account pane's token broker and Web.Core internals, the user manager */
static int oop_msa_class(const WCHAR *cls)
{
    return wcsstr(cls, L"Authentication") || wcsstr(cls, L"UserManager") || wcsstr(cls, L"TokenBroker") || wcsstr(cls, L"WebAccount");
}
/* TokenBroker's ServiceMain registers its factories and then waits: ready when its main class is served */
static void oop_wait_registered(void)
{
    static const GUID iaf = {0x00000035, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    int i;
    for (i = 0; i < 50; i++) {
        IStream *s = NULL;
        HRESULT hr = E_FAIL;
        if (SUCCEEDED(CreateStreamOnHGlobal(NULL, TRUE, &s))) {
            hr = g_oop_serve(L"Windows.Internal.Security.Authentication.Web.TokenBrokerInternal", &iaf, s);
            s->lpVtbl->Release(s);
        }
        if (hr != S_FALSE) {
            return;
        }
        Sleep(100);
    }
    L("TokenBroker: its classes are not registered after 5 s");
}
static void oop_services_start(void)
{
    char p[MAX_PATH];
    const char *root = g_oop_root;
    HMODULE layer = GetModuleHandleA("wxrsys.dll");
    int i;
    {
        /* WXR_OOP_DELAY=<seconds>: time to attach a debugger before the services start */
        char w[16];
        if (GetEnvironmentVariableA("WXR_OOP_DELAY", w, sizeof w)) {
            L("[oop] waiting %s s (pid %lu)", w, GetCurrentProcessId());
            Sleep(atoi(w) * 1000);
        }
    }
    {
        /* WXR_TBTRACE_EARLY=<module!export,...>: armed before any service starts (a service's own start-up calls, like the
           WinHTTP session wlidsvc opens, are over by the time WXR_TBTRACE is armed) */
        char early[512], *tok;
        if (GetEnvironmentVariableA("WXR_TBTRACE_EARLY", early, sizeof early)) {
            AddVectoredExceptionHandler(1, tbt_veh);
            for (tok = strtok(early, ","); tok; tok = strtok(NULL, ",")) {
                tbt_arm_export(tok);
            }
            L("[tbtrace] %d early entry points armed", g_tbt_n);
        }
    }
    for (i = 0; i < (int)(sizeof g_oop_svc / sizeof g_oop_svc[0]); i++) {
        HMODULE m;
        HANDLE th;
        _snprintf(p, MAX_PATH, "%s\\Windows\\System32\\%s", root, g_oop_svc[i].dll);
        if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) {
            L("%ls: not hosted (%s not in the root)", g_oop_svc[i].name, g_oop_svc[i].dll);
            continue;
        }
        m = LoadLibraryExA(p, 0, 0);
        g_oop_svc[i].main = m ? (void *)GetProcAddress(m, "ServiceMain") : NULL;
        if (!g_oop_svc[i].main) {
            L("%ls: %s not loaded (%lu)", g_oop_svc[i].name, p, GetLastError());
            continue;
        }
        th = CreateThread(NULL, 0, oop_service_thread, (LPVOID)(INT_PTR)i, 0, NULL);
        /* its ServiceMain registers the classes (or its RPC endpoint), then waits for a stop that never comes */
        if (th) {
            CloseHandle(th);
        }
        L("%ls: ServiceMain started", g_oop_svc[i].name);
        if (!lstrcmpW(g_oop_svc[i].name, L"TokenBroker")) {
            oop_wait_registered();
        } else if (!lstrcmpW(g_oop_svc[i].name, L"UserManager")) {
            oop_usermgr_logon();
        }
    }
    tbt_install(GetModuleHandleA("TokenBroker.dll")); /* after the services' DLLs are in (WXR_TBTRACE may name any) */
    {
        /* the custom marshalers of the objects the token broker's callers hand it (wxr sync registers the classes) */
        typedef HRESULT(WINAPI * PBind)(const GUID *);
        PBind bind = (PBind)GetProcAddress(layer, "WxrBindClass");
        static const GUID mc[] = {{0xFE3C02B0, 0xB9FF, 0x4A45, {0xAE, 0x19, 0xE9, 0xA8, 0xD4, 0x89, 0x35, 0x11}},
                                  {0xDB5286F5, 0xC166, 0x4032, {0x95, 0xE2, 0x70, 0xD6, 0x2C, 0x8D, 0x26, 0xDA}},
                                  {0xCCC63AE1, 0x56A5, 0x4F9C, {0xAB, 0xE8, 0xE5, 0x56, 0x74, 0xF0, 0xC0, 0xA6}},
                                  {0xF6C29334, 0x47DC, 0x4397, {0x91, 0x50, 0xF5, 0x49, 0xCF, 0x1D, 0x48, 0x61}},
                                  {0xA64CAF32, 0x08CD, 0x4054, {0xBF, 0xD5, 0x98, 0x3B, 0xED, 0xA9, 0x26, 0x4A}},
                                  {0x2CD39202, 0x3A2F, 0x4935, {0x9A, 0x86, 0x65, 0xB9, 0x19, 0x91, 0x9A, 0x7F}},
                                  {0x6B0182CC, 0x5D01, 0x4AA2, {0xB2, 0x95, 0xB9, 0x9C, 0x14, 0x51, 0xEC, 0xA0}},
                                  {0x6B127DF8, 0xE5D6, 0x42CA, {0xB6, 0xA8, 0x2F, 0xDA, 0x5F, 0x7F, 0xAB, 0x17}},
                                  {0x95CABCC9, 0xBC57, 0x4C12, {0xB8, 0xDF, 0xBA, 0x19, 0x32, 0x32, 0xAA, 0x01}},
                                  {0xD593A7D5, 0x658F, 0x4FE1, {0x9D, 0x05, 0x0B, 0x13, 0xE1, 0x0D, 0x1A, 0x12}}};
        for (i = 0; bind && g_oop_svc[0].main && i < (int)(sizeof mc / sizeof mc[0]); i++) {
            bind(&mc[i]);
        }
        {
            /* WinTypes.dll's proxies (async operations, collections, streams) are mapped when its factory is first handed out:
               ask for it now (IBuffer), so that the services can marshal them */
            typedef HRESULT(WINAPI * PPsf)(const GUID *, IUnknown **);
            PPsf psf = (PPsf)GetProcAddress(layer, "WxrPSFactory");
            static const GUID ibuf = {0x905A0FE0, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
            IUnknown *f = NULL;
            if (psf && SUCCEEDED(psf(&ibuf, &f)) && f) {
                f->lpVtbl->Release(f);
            }
        }
    }
    L("[oop] the account services are up");
}
static int oop_hex(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}
/* "{8-4-4-4-12}" */
static int oop_guid(const char *s, GUID *g)
{
    static const int at[16] = {1, 3, 5, 7, 10, 12, 15, 17, 20, 22, 25, 27, 29, 31, 33, 35};
    BYTE b[16];
    int i;
    if (strlen(s) != 38 || s[0] != '{' || s[37] != '}') {
        return 0;
    }
    for (i = 0; i < 16; i++) {
        int h = oop_hex(s[at[i]]), l = oop_hex(s[at[i] + 1]);
        if (h < 0 || l < 0) {
            return 0;
        }
        b[i] = (BYTE)(h << 4 | l);
    }
    g->Data1 = (DWORD)b[0] << 24 | (DWORD)b[1] << 16 | (DWORD)b[2] << 8 | b[3];
    g->Data2 = (WORD)(b[4] << 8 | b[5]);
    g->Data3 = (WORD)(b[6] << 8 | b[7]);
    memcpy(g->Data4, b + 8, 8);
    return 1;
}
/* runs on the pipe thread (an MTA thread: what it marshals stays reachable while the broker runs) */
static void oop_factory_reply(char *args, char *reply, int cap)
{
    static int com;
    char *t = strchr(args, '\t');
    WCHAR cls[300];
    GUID iid;
    IStream *s = NULL;
    HRESULT hr;
    if (!t || !oop_guid(t + 1, &iid)) {
        _snprintf(reply, cap, "error malformed request");
        return;
    }
    *t = 0;
    if (!g_oop_serve || !MultiByteToWideChar(CP_UTF8, 0, args, -1, cls, 300)) {
        _snprintf(reply, cap, "none");
        return;
    }
    if (!oop_msa_class(cls)) {
        _snprintf(reply, cap, "none");
        return;
    }
    if (!com) {
        CoInitializeEx(NULL, COINIT_MULTITHREADED);
        com = 1;
    }
    /* the first request for one of the services' classes starts them (once; the others wait for it) */
    if (InterlockedCompareExchange(&g_oop_state, 1, 0) == 0) {
        oop_services_start();
        InterlockedExchange(&g_oop_state, 2);
    } else {
        int w;
        for (w = 0; w < 100 && g_oop_state != 2; w++) {
            Sleep(100);
        }
    }
    hr = CreateStreamOnHGlobal(NULL, TRUE, &s);
    if (SUCCEEDED(hr)) {
        hr = g_oop_serve(cls, &iid, s);
    }
    if (hr == S_FALSE) {
        _snprintf(reply, cap, "none");
    } else if (FAILED(hr)) {
        _snprintf(reply, cap, "error 0x%08lX", (unsigned long)hr);
    } else {
        HGLOBAL g = NULL;
        SIZE_T n, k;
        BYTE *b;
        GetHGlobalFromStream(s, &g);
        n = g ? GlobalSize(g) : 0;
        b = g ? (BYTE *)GlobalLock(g) : NULL;
        if (b && 3 + n * 2 < (SIZE_T)cap) {
            /* the stream's size, not the HGLOBAL's (which may be rounded up) */
            STATSTG st;
            if (SUCCEEDED(s->lpVtbl->Stat(s, &st, STATFLAG_NONAME)) && st.cbSize.QuadPart < n) {
                n = (SIZE_T)st.cbSize.QuadPart;
            }
            memcpy(reply, "ok\t", 3);
            for (k = 0; k < n; k++) {
                sprintf(reply + 3 + k * 2, "%02x", b[k]);
            }
            reply[3 + n * 2] = 0;
        } else {
            _snprintf(reply, cap, "error marshal data");
        }
        if (b) {
            GlobalUnlock(g);
        }
    }
    L("[oop] factory %ls -> %.40s", cls, reply);
    if (s) {
        s->lpVtbl->Release(s);
    }
}
