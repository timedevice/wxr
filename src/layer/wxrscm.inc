/* wxrscm.inc - service-control stand-ins and fail-fast with a stack trace. Included by wxrsys.c. */
/* ================= service-control stand-ins =================
   CoreMessaging.dll *is* the CoreMessagingRegistrar service.  The server side (wxrsvc.exe calls its ServiceMain) registers with the SCM; clients check that the
   service exists/runs.  There is no SCM involved here: these answer for the one service we host ourselves and pass everything else to advapi32. */
#define FAKE_SCM ((SC_HANDLE)(ULONG_PTR)0xC0DE0001)
#define FAKE_SVC ((SC_HANDLE)(ULONG_PTR)0xC0DE0002)
#define FAKE_STH ((SERVICE_STATUS_HANDLE)(ULONG_PTR)0xC0DE0003)
static FARPROC adv(const char *n)
{
    HMODULE m = GetModuleHandleA("advapi32.dll");
    if (!m) {
        m = LoadLibraryA("advapi32.dll");
    }
    return m ? GetProcAddress(m, n) : NULL;
}
__declspec(dllexport) SC_HANDLE WINAPI OpenSCManagerW(LPCWSTR m, LPCWSTR d, DWORD a)
{
    slog("[scm] OpenSCManagerW -> fake");
    (void)m;
    (void)d;
    (void)a;
    return FAKE_SCM;
}
__declspec(dllexport) SC_HANDLE WINAPI OpenServiceW(SC_HANDLE h, LPCWSTR n, DWORD a)
{
    /* other services (AudioSrv: Windows.Media.MediaControl's SoundLevelBroker checks it when the audio renderer
       rebuilds its device, e.g. on a playback-rate change; "does not exist" became "We can't find an audio playback
       device") come from Win7's real SCM */
    if (h == FAKE_SCM) {
        static SC_HANDLE real;
        SC_HANDLE s;
        if (n && !lstrcmpiW(n, L"CoreMessagingRegistrar")) {
            slog("[scm] OpenServiceW(%ls) -> fake", n);
            return FAKE_SVC;
        }
        /* Windows Search: Win10's Windows.Storage queries a folder that Win7 indexes through the indexer with a
           Win10-only OLE DB command interface {48B37235} that Win7's Search.CollatorDSO lacks: GetFilesAsync failed
           E_NOINTERFACE (windows.storage.search CResultSetFactory::_CreateCommand) and Media Player's "Open folder"
           died. "Not installed" makes Win10 code (IsMSSearchEnabled) use its file-system enumeration, which works
           for every folder. */
        if (n && !lstrcmpiW(n, L"wsearch")) {
            slog("[scm] OpenServiceW(%ls) -> not installed (Win10 search uses the file system)", n);
            SetLastError(ERROR_SERVICE_DOES_NOT_EXIST);
            return NULL;
        }
        if (!real) {
            typedef SC_HANDLE(WINAPI * M)(LPCWSTR, LPCWSTR, DWORD);
            M mf = (M)adv("OpenSCManagerW");
            SC_HANDLE r = mf ? mf(NULL, NULL, SC_MANAGER_CONNECT) : NULL;
            if (r && InterlockedCompareExchangePointer((void **)&real, r, NULL)) {
                typedef BOOL(WINAPI * C)(SC_HANDLE);
                ((C)adv("CloseServiceHandle"))(r);
            }
        }
        {
            typedef SC_HANDLE(WINAPI * F)(SC_HANDLE, LPCWSTR, DWORD);
            F f = (F)adv("OpenServiceW");
            s = (real && f) ? f(real, n, a) : NULL;
        }
        slog("[scm] OpenServiceW(%ls) -> real %p (err %lu)", n ? n : L"?", (void *)s, s ? 0 : GetLastError());
        if (!s && !real) {
            SetLastError(ERROR_SERVICE_DOES_NOT_EXIST);
        }
        return s;
    }
    {
        typedef SC_HANDLE(WINAPI * F)(SC_HANDLE, LPCWSTR, DWORD);
        F f = (F)adv("OpenServiceW");
        return f ? f(h, n, a) : NULL;
    }
}
__declspec(dllexport) BOOL WINAPI CloseServiceHandle(SC_HANDLE h)
{
    if (h == FAKE_SCM || h == FAKE_SVC) {
        return TRUE;
    }
    {
        typedef BOOL(WINAPI * F)(SC_HANDLE);
        F f = (F)adv("CloseServiceHandle");
        return f ? f(h) : FALSE;
    }
}
__declspec(dllexport) BOOL WINAPI QueryServiceStatus(SC_HANDLE h, LPSERVICE_STATUS st)
{
    if (h == FAKE_SVC) {
        memset(st, 0, sizeof *st);
        st->dwServiceType = 0x20;
        st->dwCurrentState = SERVICE_RUNNING;
        st->dwControlsAccepted = 1;
        slog("[scm] QueryServiceStatus -> RUNNING");
        return TRUE;
    }
    {
        typedef BOOL(WINAPI * F)(SC_HANDLE, LPSERVICE_STATUS);
        F f = (F)adv("QueryServiceStatus");
        return f ? f(h, st) : FALSE;
    }
}
__declspec(dllexport) BOOL WINAPI StartServiceW(SC_HANDLE h, DWORD n, LPCWSTR *a)
{
    if (h == FAKE_SVC) {
        slog("[scm] StartServiceW -> ok (registrar is hosted by wxrsvc.exe)");
        return TRUE;
    }
    {
        typedef BOOL(WINAPI * F)(SC_HANDLE, DWORD, LPCWSTR *);
        F f = (F)adv("StartServiceW");
        return f ? f(h, n, a) : FALSE;
    }
}
__declspec(dllexport) SERVICE_STATUS_HANDLE WINAPI RegisterServiceCtrlHandlerExW(LPCWSTR n, LPHANDLER_FUNCTION_EX h,
                                                                                 LPVOID c)
{
    (void)h;
    (void)c;
    slog("[scm] RegisterServiceCtrlHandlerExW(%ls)", n ? n : L"?");
    return FAKE_STH;
}
static void log_frames(const char *tag, int skip);
__declspec(dllexport) BOOL WINAPI SetServiceStatus(SERVICE_STATUS_HANDLE h, LPSERVICE_STATUS st)
{
    slog("[scm] SetServiceStatus state=%lu controls=0x%lx exit=%lu/%lu", st ? st->dwCurrentState : 0,
         st ? st->dwControlsAccepted : 0, st ? st->dwWin32ExitCode : 0, st ? st->dwServiceSpecificExitCode : 0);
    /* a hosted service stopping on its own (nobody sends it a stop): who decided */
    if (st && (st->dwCurrentState == SERVICE_STOP_PENDING || (st->dwCurrentState == SERVICE_STOPPED && st->dwWin32ExitCode))) {
        log_frames("[scm] stop pending", 1);
    }
    (void)h;
    return TRUE;
}

/* RpcServerRegisterIf3 (Windows 8): RpcServerRegisterIf2 plus a security descriptor for the interface. The services
   the broker hosts (usermgr.dll) serve their RPC interfaces with it; Win7's rpcrt4 has If2 only. The descriptor is
   left out: the broker and its clients run as the same user here. The server stubs get Win7's NDR version
   (ndr_compat). */
__declspec(dllexport) RPC_STATUS RPC_ENTRY RpcServerRegisterIf3(RPC_IF_HANDLE ifs, UUID *mgr, RPC_MGR_EPV *epv,
                                                              unsigned flags, unsigned maxcalls, unsigned maxsize,
                                                              RPC_IF_CALLBACK_FN *cb, void *sd)
{
    typedef RPC_STATUS(RPC_ENTRY * PIf2)(RPC_IF_HANDLE, UUID *, RPC_MGR_EPV *, unsigned, unsigned, unsigned,
                                         RPC_IF_CALLBACK_FN *);
    static PIf2 f;
    HMODULE m = NULL;
    RPC_STATUS st;
    (void)sd;
    if (!f) {
        f = (PIf2)GetProcAddress(LoadLibraryA("rpcrt4.dll"), "RpcServerRegisterIf2");
    }
    if (!f) {
        return RPC_S_CANNOT_SUPPORT;
    }
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)ifs, &m) &&
        m) {
        ndr_compat(m);
    }
    st = f(ifs, mgr, epv, flags, maxcalls, maxsize, cb);
    {
        char a[48];
        guid_str(ifs ? &((RPC_SERVER_INTERFACE *)ifs)->InterfaceId.SyntaxGUID : &GUID_NULL, a);
        slog("[rpc] RpcServerRegisterIf3(%s, flags 0x%x) -> %ld (as RpcServerRegisterIf2, no descriptor)", a, flags,
             (long)st);
    }
    return st;
}
/* RpcBindingSetAuthInfoExW (forced): a Windows 10 service client (usermgrcli.dll) asks for mutual authentication with
   the service's account as the server SID (RPC_SECURITY_QOS_V3.Sid = LocalSystem). The broker hosts those services
   as this user (wxroop.inc), and for ncalrpc Win7's endpoint mapper then only returns endpoints registered by that
   SID (EPT_S_NOT_REGISTERED). A service account SID (S-1-5-18/19/20) is replaced by this user's SID: the server is
   still authenticated, as the account it really runs as. */
__declspec(dllexport) RPC_STATUS RPC_ENTRY WxrRpcBindingSetAuthInfoExW(RPC_BINDING_HANDLE b, RPC_WSTR princ, unsigned long lvl,
                                                                     unsigned long svc, RPC_AUTH_IDENTITY_HANDLE id,
                                                                     unsigned long authz, RPC_SECURITY_QOS *qos)
{
    typedef RPC_STATUS(RPC_ENTRY * PSet)(RPC_BINDING_HANDLE, RPC_WSTR, unsigned long, unsigned long,
                                         RPC_AUTH_IDENTITY_HANDLE, unsigned long, RPC_SECURITY_QOS *);
    static PSet f;
    static BYTE user[SECURITY_MAX_SID_SIZE];
    RPC_SECURITY_QOS_V3_W q3;
    if (!f) {
        f = (PSet)GetProcAddress(LoadLibraryA("rpcrt4.dll"), "RpcBindingSetAuthInfoExW");
    }
    if (!f) {
        return RPC_S_CANNOT_SUPPORT;
    }
    if (qos && qos->Version >= 3 && ((RPC_SECURITY_QOS_V3_W *)qos)->Sid) {
        PSID s = ((RPC_SECURITY_QOS_V3_W *)qos)->Sid;
        SID_IDENTIFIER_AUTHORITY *a = IsValidSid(s) ? GetSidIdentifierAuthority(s) : NULL;
        static const BYTE nt[6] = {0, 0, 0, 0, 0, 5};
        if (a && !memcmp(a->Value, nt, 6) && *GetSidSubAuthorityCount(s) == 1 && *GetSidSubAuthority(s, 0) >= 18 &&
            *GetSidSubAuthority(s, 0) <= 20) {
            if (!IsValidSid((PSID)user)) {
                HANDLE t;
                BYTE tu[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
                DWORD n = 0;
                if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
                    if (GetTokenInformation(t, TokenUser, tu, sizeof tu, &n)) {
                        CopySid(sizeof user, (PSID)user, ((TOKEN_USER *)tu)->User.Sid);
                    }
                    CloseHandle(t);
                }
            }
            if (IsValidSid((PSID)user)) {
                static volatile LONG nl;
                memcpy(&q3, qos, sizeof q3);
                q3.Version = 3; /* V4/V5 add fields after V3's: not copied */
                q3.Sid = (PSID)user;
                qos = (RPC_SECURITY_QOS *)&q3;
                if (InterlockedIncrement(&nl) <= 10) {
                    slog("[rpc] RpcBindingSetAuthInfoExW: server SID S-1-5-%lu -> this user (services run as the user "
                         "here)",
                         (unsigned long)*GetSidSubAuthority(s, 0));
                }
            }
        }
    }
    return f(b, princ, lvl, svc, id, authz, qos);
}

/* ================= fail-fast with a stack trace ================= */
static void log_frames(const char *tag, int skip)
{
    void *fr[20];
    USHORT n = CaptureStackBackTrace(skip, 20, fr, NULL), i;
    for (i = 0; i < n; i++) {
        HMODULE m = NULL;
        char nm[MAX_PATH] = "?";
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)fr[i], &m);
        if (m) {
            char *b;
            GetModuleFileNameA(m, nm, MAX_PATH);
            b = strrchr(nm, '\\');
            if (b) {
                memmove(nm, b + 1, strlen(b));
            }
        }
        slog("[%s]   #%u %s+0x%llx", tag, i, nm, (unsigned long long)((char *)fr[i] - (char *)m));
    }
}
#ifndef WXR_RETAIL
/* WXR_CRASHDUMP=<folder>: a dump of the process at its fail-fast (memory, so it holds whatever the app does) */
static void failfast_dump(PEXCEPTION_RECORD r, PCONTEXT c)
{
    typedef BOOL(WINAPI * PDump)(HANDLE, DWORD, HANDLE, int, void *, void *, void *);
#pragma pack(push, 4)
    struct {
        DWORD tid;
        EXCEPTION_POINTERS *ep;
        BOOL client;
    } x;
#pragma pack(pop)
    EXCEPTION_POINTERS ep;
    WCHAR dir[MAX_PATH], f[MAX_PATH];
    HANDLE h;
    PDump p;
    ep.ExceptionRecord = r;
    ep.ContextRecord = c;
    x.tid = GetCurrentThreadId();
    x.ep = &ep;
    x.client = FALSE;
    if (!GetEnvironmentVariableW(L"WXR_CRASHDUMP", dir, MAX_PATH) ||
        _snwprintf(f, MAX_PATH, L"%ls\\wxr_%lu.dmp", dir, GetCurrentProcessId()) < 0 ||
        !(p = (PDump)GetProcAddress(LoadLibraryA("dbghelp.dll"), "MiniDumpWriteDump"))) {
        return;
    }
    h = CreateFileW(f, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        /* data segments, private read/write memory, memory map, thread times */
        BOOL ok = p(GetCurrentProcess(), GetCurrentProcessId(), h, 0x1 | 0x200 | 0x800 | 0x1000, r && c ? &x : NULL,
                    NULL, NULL);
        slog("[failfast] dump %ls -> %d (%lu)", f, ok, ok ? 0 : GetLastError());
        CloseHandle(h);
    }
}
#endif
__declspec(dllexport) VOID WINAPI RaiseFailFastException(PEXCEPTION_RECORD r, PCONTEXT c, DWORD flags)
{
    typedef VOID(WINAPI * F)(PEXCEPTION_RECORD, PCONTEXT, DWORD);
    F f = (F)GetProcAddress(GetModuleHandleA("kernel32.dll"), "RaiseFailFastException");
    slog("[failfast] code=0x%08lX flags=0x%lx params=%llx,%llx,%llx,%llx", r ? r->ExceptionCode : 0, flags,
         r && r->NumberParameters > 0 ? (unsigned long long)r->ExceptionInformation[0] : 0ull,
         r && r->NumberParameters > 1 ? (unsigned long long)r->ExceptionInformation[1] : 0ull,
         r && r->NumberParameters > 2 ? (unsigned long long)r->ExceptionInformation[2] : 0ull,
         r && r->NumberParameters > 3 ? (unsigned long long)r->ExceptionInformation[3] : 0ull);
    log_frames("failfast", 0);
    if (!g_failfast_noted) {
        crash_note("fail-fast (RaiseFailFastException), code", r ? (HRESULT)r->ExceptionCode : 0, 0);
    }
#ifndef WXR_RETAIL
    failfast_dump(r, c);
#endif
    if (f) {
        f(r, c, flags);
    }
    TerminateProcess(GetCurrentProcess(), 0xC0000409);
}
/* WTSQueryUserToken needs SeTcbPrivilege (LocalSystem). The services the broker hosts run as the user, so Win7 refuses
   them (1314). For the session this process runs in, the answer is this user: a primary copy of the process token. */
__declspec(dllexport) BOOL WINAPI WxrWTSQueryUserToken(ULONG session, PHANDLE token)
{
    typedef BOOL(WINAPI * PQuery)(ULONG, PHANDLE);
    static PQuery f;
    DWORD mine = 0, e;
    HANDLE t;
    if (!f) {
        f = (PQuery)GetProcAddress(LoadLibraryA("wtsapi32.dll"), "WTSQueryUserToken");
    }
    if (f && f(session, token)) {
        return TRUE;
    }
    e = f ? GetLastError() : ERROR_PROC_NOT_FOUND;
    if (!token || !ProcessIdToSessionId(GetCurrentProcessId(), &mine) || session != mine ||
        !OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &t)) {
        SetLastError(e);
        return FALSE;
    }
    if (!DuplicateTokenEx(t, MAXIMUM_ALLOWED, NULL, SecurityImpersonation, TokenPrimary, token)) {
        e = GetLastError();
        CloseHandle(t);
        SetLastError(e);
        return FALSE;
    }
    CloseHandle(t);
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[wts] WTSQueryUserToken(%lu): refused (%lu), this process's own token instead", (unsigned long)session,
                 (unsigned long)e);
        }
    }
    return TRUE;
}
/* PrivilegeCheck: Windows 10 services the broker hosts accept some calls only from winlogon, checked as SeTcbPrivilege on
   the caller's token (usermgr.dll's UMgrInformUserLogon). The services run as the user, and the broker plays winlogon's
   part (it reports the logon, wxroop.inc). So SeTcbPrivilege counts as held only when the RPC call being served comes
   from this process; every other caller, and every other privilege, gets Win7's own answer. */
__declspec(dllexport) BOOL WINAPI WxrPrivilegeCheck(HANDLE token, PPRIVILEGE_SET set, LPBOOL result)
{
    typedef BOOL(WINAPI * PCheck)(HANDLE, PPRIVILEGE_SET, LPBOOL);
    typedef RPC_STATUS(RPC_ENTRY * PInqPid)(RPC_BINDING_HANDLE, unsigned long *);
    static PCheck f;
    static PInqPid inq;
    unsigned long pid = 0;
    BOOL ok;
    if (!f) {
        f = (PCheck)GetProcAddress(GetModuleHandleA("advapi32.dll"), "PrivilegeCheck");
    }
    if (!f) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    ok = f(token, set, result);
    if (!ok || *result || !set || set->PrivilegeCount != 1 || set->Privilege[0].Luid.LowPart != 7 /* SE_TCB_PRIVILEGE */ ||
        set->Privilege[0].Luid.HighPart) {
        return ok;
    }
    if (!inq) {
        inq = (PInqPid)GetProcAddress(GetModuleHandleA("rpcrt4.dll"), "I_RpcBindingInqLocalClientPID");
    }
    if (inq && inq(NULL, &pid) == RPC_S_OK && pid == GetCurrentProcessId()) {
        static volatile LONG nl;
        *result = TRUE;
        set->Privilege[0].Attributes |= SE_PRIVILEGE_USED_FOR_ACCESS;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[rpc] PrivilegeCheck(SeTcbPrivilege): the caller is this broker (winlogon's part) -> held");
        }
    }
    return ok;
}
/* LoadUserProfileW needs SeBackup/SeRestorePrivilege, which a user's process lacks (1314). The services the broker
   hosts run as the user (usermgr.dll loads the profile of the user the broker reports, wxroop.inc), and that profile is
   loaded already: for a token of this process's own user the answer is the loaded hive, HKEY_USERS\<sid>, the key
   Windows returns in hProfile. UnloadUserProfile closes such a key and leaves the hive loaded. */
#include <sddl.h>
#include <userenv.h>
static HKEY g_prof_keys[16];
static int prof_token_is_mine(HANDLE token, WCHAR *sidstr, int cap)
{
    BYTE a[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE], b[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD n;
    HANDLE me;
    LPWSTR s = NULL;
    int ok = 0;
    if (!GetTokenInformation(token, TokenUser, a, sizeof a, &n) ||
        !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &me)) {
        return 0;
    }
    if (GetTokenInformation(me, TokenUser, b, sizeof b, &n) &&
        EqualSid(((TOKEN_USER *)a)->User.Sid, ((TOKEN_USER *)b)->User.Sid) &&
        ConvertSidToStringSidW(((TOKEN_USER *)a)->User.Sid, &s)) {
        lstrcpynW(sidstr, s, cap);
        LocalFree(s);
        ok = 1;
    }
    CloseHandle(me);
    return ok;
}
__declspec(dllexport) BOOL WINAPI WxrLoadUserProfileW(HANDLE token, LPPROFILEINFOW pi)
{
    typedef BOOL(WINAPI * PLoad)(HANDLE, LPPROFILEINFOW);
    static PLoad f;
    WCHAR sid[200];
    HKEY k;
    DWORD e;
    int i;
    if (!f) {
        f = (PLoad)GetProcAddress(LoadLibraryA("userenv.dll"), "LoadUserProfileW");
    }
    if (f && f(token, pi)) {
        return TRUE;
    }
    e = f ? GetLastError() : ERROR_PROC_NOT_FOUND;
    if (e != ERROR_PRIVILEGE_NOT_HELD || !pi || !prof_token_is_mine(token, sid, 200) ||
        RegOpenKeyExW(HKEY_USERS, sid, 0, KEY_ALL_ACCESS, &k)) {
        SetLastError(e);
        return FALSE;
    }
    for (i = 0; i < 16 && InterlockedCompareExchangePointer((void **)&g_prof_keys[i], k, NULL); i++) {
    }
    pi->hProfile = k;
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 4) {
            slog("[profile] LoadUserProfileW: refused (1314); this user's loaded hive HKU\\%ls instead", sid);
        }
    }
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI WxrUnloadUserProfile(HANDLE token, HANDLE prof)
{
    typedef BOOL(WINAPI * PUnload)(HANDLE, HANDLE);
    static PUnload f;
    int i;
    for (i = 0; prof && i < 16; i++) {
        if (InterlockedCompareExchangePointer((void **)&g_prof_keys[i], NULL, prof) == prof) {
            RegCloseKey((HKEY)prof);
            return TRUE;
        }
    }
    if (!f) {
        f = (PUnload)GetProcAddress(LoadLibraryA("userenv.dll"), "UnloadUserProfile");
    }
    if (!f) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return f(token, prof);
}