/* wxrerror.inc - RoOriginateError family, restricted error info, crash-report metadata. Included by wxrsys.c.
   RoOriginateError family: pass-through to the system's (VxKex) implementation. With WXR_LOGERR=1 every originated
   failure is logged with its message and the originating module+RVA, which names the WinRT call behind an exception
   the app swallows. */
static void err_log(const char *fn, HRESULT hr, const WCHAR *msg, UINT32 n, void *ret)
{
    static int on = -1;
    static volatile LONG cnt;
    HMODULE m = NULL;
    WCHAR mn[MAX_PATH] = L"?";
    if (on < 0) {
        on = GetEnvironmentVariableA("WXR_LOGERR", NULL, 0) ? 1 : 0;
    }
    if (!on || SUCCEEDED(hr) ||
        hr == (HRESULT)0x80040111 /* CLASS_E_CLASSNOTAVAILABLE: DllGetActivationFactory probes */ ||
        InterlockedIncrement(&cnt) > 200) {
        return;
    }
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)ret, &m);
    if (m) {
        GetModuleFileNameW(m, mn, MAX_PATH);
    }
    slog("[err] %s 0x%08lX from %ls+0x%Ix: %.*ls", fn, (unsigned long)hr,
         wcsrchr(mn, L'\\') ? wcsrchr(mn, L'\\') + 1 : mn, (ULONG_PTR)ret - (ULONG_PTR)m, (int)(n > 200 ? 200 : n),
         msg ? msg : L"");
    if (GetEnvironmentVariableA("WXR_LOGERR_STACK", NULL, 0)) {
        log_callers("[err]   stack");
    }
}
static FARPROC err_real(const char *name)
{
    HMODULE m = LoadLibraryA("api-ms-win-core-winrt-error-l1-1-0.dll");
    FARPROC p = m ? GetProcAddress(m, name) : NULL;
    return p;
}
__declspec(dllexport) BOOL WINAPI RoOriginateError(HRESULT hr, void *msg)
{
    typedef BOOL(WINAPI * F)(HRESULT, void *);
    static F f;
    UINT32 n = 0;
    const WCHAR *s = msg && hs_init() ? p_raw(msg, &n) : NULL;
    err_log("RoOriginateError", hr, s, n, __builtin_return_address(0));
    /* WXR_ERRSTACK=<hr hex> [WXR_ERRSTACK_MOD=<module name part>] */
    {
        char w[16], md[64] = "";
        static LONG k;
        if (GetEnvironmentVariableA("WXR_ERRSTACK", w, 16) && (HRESULT)strtoul(w, NULL, 16) == hr) {
            HMODULE em = NULL;
            char ep[MAX_PATH] = "";
            GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)__builtin_return_address(0), &em);
            if (em) {
                GetModuleFileNameA(em, ep, MAX_PATH);
            }
            if ((!GetEnvironmentVariableA("WXR_ERRSTACK_MOD", md, 64) || strstr(CharLowerA(ep), CharLowerA(md))) &&
                InterlockedIncrement(&k) <= 12) {
                log_callers("error");
            }
        }
    }
    if (!f) {
        f = (F)err_real("RoOriginateError");
    }
    return f ? f(hr, msg) : FALSE;
}
/* diagnostic (WXR_LOGERR): .NET (CsWinRT) asks for the restricted error info whenever a WinRT call it made failed -
   the only trace of failures that stay inside managed code. Logs the error and the app-code stack.
   IRestrictedErrorInfo (restrictederrorinfo.h): 3 GetErrorDetails(description, error, restrictedDescription,
   capabilitySid); the strings are BSTR * */
WXR_INLINE HRESULT restricted_error_GetErrorDetails(void *ri, void *desc, HRESULT *error, void *rdesc, void *sid)
{
    return WXR_SLOT(ri, 3, HRESULT(STDMETHODCALLTYPE *)(void *, void *, HRESULT *, void *, void *))(ri, desc, error,
                                                                                                    rdesc, sid);
}
__declspec(dllexport) HRESULT WINAPI GetRestrictedErrorInfo(IUnknown **out)
{
    typedef HRESULT(WINAPI * F)(IUnknown **);
    static F f;
    static int on = -1;
    HRESULT hr;
    HMODULE cm = NULL;
    WCHAR cp[MAX_PATH] = L"";
    if (!f) {
        f = (F)err_real("GetRestrictedErrorInfo");
    }
    /* combase always writes *out (NULL with S_FALSE when there is none); VxKex's can return success without writing
       it, and IL2CPP passes an uninitialized pointer and uses it on any non-failure HRESULT */
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    hr = f ? f(out) : E_NOTIMPL;
    if (hr != S_OK) {
        *out = NULL;
        if (SUCCEEDED(hr)) {
            hr = S_FALSE;
        }
    }
    if (on < 0) {
        on = GetEnvironmentVariableA("WXR_LOGERR", NULL, 0) ? 1 : 0;
    }
    if (on &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)__builtin_return_address(0), &cm) &&
        GetModuleFileNameW(cm, cp, MAX_PATH) && wcsstr(cp, L"\\WindowsApps\\")) {
        static LONG k;
        HRESULT e = 0;
        BSTR d = NULL, rd = NULL, sid = NULL;
        if (hr == S_OK && out && *out) {
            restricted_error_GetErrorDetails(*out, &d, &e, &rd, &sid);
        }
        if (InterlockedIncrement(&k) <= 1000) {
            slog("[err] app GetRestrictedErrorInfo -> 0x%08lX error 0x%08lX \"%ls\"", (unsigned long)hr,
                 (unsigned long)e, rd ? rd : (d ? d : L""));
            log_callers("restricted error");
        }
        if (d) {
            SysFreeString(d);
        }
        if (rd) {
            SysFreeString(rd);
        }
        if (sid) {
            SysFreeString(sid);
        }
    }
    return hr;
}
__declspec(dllexport) BOOL WINAPI RoOriginateErrorW(HRESULT hr, UINT n, const WCHAR *msg)
{
    typedef BOOL(WINAPI * F)(HRESULT, UINT, const WCHAR *);
    static F f;
    err_log("RoOriginateErrorW", hr, msg, msg ? (n ? n : (UINT)lstrlenW(msg)) : 0, __builtin_return_address(0));
    if (!f) {
        f = (F)err_real("RoOriginateErrorW");
    }
    return f ? f(hr, n, msg) : FALSE;
}
/* kernel32 (Win10 1703+): custom crash-report metadata. Win7 WER has none: accepted and dropped (the Store calls it
   from a static constructor). */
__declspec(dllexport) HRESULT WINAPI WerRegisterCustomMetadata(const WCHAR *key, const WCHAR *value)
{
    (void)value;
    return key ? S_OK : E_INVALIDARG;
}
__declspec(dllexport) HRESULT WINAPI WerUnregisterCustomMetadata(const WCHAR *key)
{
    return key ? S_OK : E_INVALIDARG;
}
/* ILanguageExceptionStackBackTrace {CBE53FB5-F967-4258-8D34-42F5E25833DE} (restrictederrorinfo.h): 3
   GetStackBackTrace */
WXR_INLINE HRESULT lang_bt_GetStackBackTrace(void *bt, ULONG max, ULONG_PTR *frames, ULONG *count)
{
    return WXR_SLOT(bt, 3, HRESULT(STDMETHODCALLTYPE *)(void *, ULONG, ULONG_PTR *, ULONG *))(bt, max, frames, count);
}
__declspec(dllexport) BOOL WINAPI RoOriginateLanguageException(HRESULT hr, void *msg, IUnknown *lang)
{
    typedef BOOL(WINAPI * F)(HRESULT, void *, IUnknown *);
    static F f;
    UINT32 n = 0;
    const WCHAR *s = msg && hs_init() ? p_raw(msg, &n) : NULL;
    err_log("RoOriginateLanguageException", hr, s, n, __builtin_return_address(0));
    {
        HMODULE cm = NULL;
        WCHAR cp[MAX_PATH] = L"";
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)__builtin_return_address(0), &cm) &&
            GetModuleFileNameW(cm, cp, MAX_PATH) && wcsstr(cp, L"\\WindowsApps\\") &&
            !wcsstr(cp, L"Microsoft.UI.Xaml")) {
            static LONG k;
            if (InterlockedIncrement(&k) <= 20) {
                slog("[err] app language exception 0x%08lX: %.*ls", (unsigned long)hr, (int)(n > 300 ? 300 : n),
                     s ? s : L"");
                log_callers("language exception");
                /* .NET Native's exception object gives the stack where it was THROWN
                   (ILanguageExceptionStackBackTrace); the stack above is often only the async continuation that
                   reports it */
                static const GUID IID_ILangBT = {
                        0xCBE53FB5, 0xF967, 0x4258, {0x8D, 0x34, 0x42, 0xF5, 0xE2, 0x58, 0x33, 0xDE}};
                IUnknown *bt = NULL;
                if (lang && SUCCEEDED(lang->lpVtbl->QueryInterface(lang, &IID_ILangBT, (void **)&bt)) && bt) {
                    ULONG_PTR ip[128];
                    ULONG c = 0, i;
                    char line[900];
                    int p = 0;
                    if (SUCCEEDED(lang_bt_GetStackBackTrace(bt, 128, ip, &c))) {
                        for (i = 0; i < c && p < 860; i++) {
                            HMODULE m = NULL;
                            char nm[MAX_PATH] = "?";
                            GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                               (LPCSTR)ip[i], &m);
                            if (m) {
                                GetModuleFileNameA(m, nm, MAX_PATH);
                                {
                                    char *s2 = strrchr(nm, '\\');
                                    if (s2) {
                                        memmove(nm, s2 + 1, strlen(s2));
                                    }
                                }
                            }
                            /* one line per (re)throw segment */
                            if (!m) {
                                line[p < 899 ? p : 899] = 0;
                                if (p) {
                                    slog("[stack] thrown at:%s", line);
                                }
                                p = 0;
                                continue;
                            }
                            p += _snprintf(line + p, 900 - p, " %s+0x%lx", nm, (unsigned long)(ip[i] - (ULONG_PTR)m));
                        }
                    }
                    line[p < 899 ? p : 899] = 0;
                    if (p) {
                        slog("[stack] thrown at:%s", line);
                    }
                    bt->lpVtbl->Release(bt);
                }
            }
        }
        {
            char w[16];
            static LONG k2;
            if (GetEnvironmentVariableA("WXR_ERRSTACK", w, 16) && (HRESULT)strtoul(w, NULL, 16) == hr &&
                InterlockedIncrement(&k2) <= 12) {
                log_callers("language error");
            }
        }
    }
    if (!f) {
        HMODULE m = LoadLibraryA("api-ms-win-core-winrt-error-l1-1-1.dll");
        f = m ? (F)GetProcAddress(m, "RoOriginateLanguageException") : NULL;
    }
    return f ? f(hr, msg, lang) : FALSE;
}

/* ---- crash stacks ---- An app that dies in a driver or a Win10 DLL leaves only "stopped working" behind. A
   vectored handler logs where each of the first 4 access violations happened and the call chain that led there
   (first-chance: the app may still handle them). */
static void crash_stack(const CONTEXT *cx0, const char *what)
{
    CONTEXT cx = *cx0;
    char line[900];
    int p = 0, i;
    /* a call through a null pointer: the caller's return address is on top of the stack */
    if (!cx.Rip && cx.Rsp && !IsBadReadPtr((void *)cx.Rsp, 8)) {
        cx.Rip = *(DWORD64 *)cx.Rsp;
        cx.Rsp += 8;
        p += _snprintf(line, sizeof line, " (null call from)");
    }
    for (i = 0; i < 24 && cx.Rip && p < 860; i++) {
        HMODULE m = NULL;
        char nm[MAX_PATH] = "?";
        DWORD64 base = 0, est = 0;
        void *hd = NULL;
        PRUNTIME_FUNCTION rf;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)cx.Rip, &m);
        if (m) {
            GetModuleFileNameA(m, nm, MAX_PATH);
            {
                char *s = strrchr(nm, '\\');
                if (s) {
                    memmove(nm, s + 1, strlen(s));
                }
            }
        }
        p += _snprintf(line + p, sizeof line - p, " %s+0x%llx", nm, (unsigned long long)(cx.Rip - (DWORD64)m));
        rf = RtlLookupFunctionEntry(cx.Rip, &base, NULL);
        /* leaf function: return address on top */
        if (!rf) {
            if (!cx.Rsp) {
                break;
            }
            cx.Rip = *(DWORD64 *)cx.Rsp;
            cx.Rsp += 8;
            continue;
        }
        RtlVirtualUnwind(0, base, cx.Rip, rf, &cx, &hd, &est, NULL);
    }
    line[p < (int)sizeof line - 1 ? p : (int)sizeof line - 1] = 0;
    slog("[crash] %s:%s", what, line);
}
static LONG CALLBACK crash_veh(EXCEPTION_POINTERS *ep)
{
    static volatile LONG n;
    EXCEPTION_RECORD *er = ep->ExceptionRecord;
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && InterlockedIncrement(&n) <= 4) {
        char what[160];
        _snprintf(what, sizeof what, "access violation (%s %p) on thread %lu",
                  er->NumberParameters > 1 ? (er->ExceptionInformation[0] == 8 ? "execute"
                                              : er->ExceptionInformation[0]    ? "write"
                                                                               : "read")
                                           : "?",
                  er->NumberParameters > 1 ? (void *)er->ExceptionInformation[1] : NULL, GetCurrentThreadId());
        what[sizeof what - 1] = 0;
        crash_stack(ep->ContextRecord, what);
        if (!ep->ContextRecord->Rip) { /* a call through a null table entry: the index is usually in a register */
            CONTEXT *c = ep->ContextRecord;
            slog("[crash]   rax=%llx rbx=%llx rcx=%llx rdx=%llx r8=%llx r15=%llx", c->Rax, c->Rbx, c->Rcx, c->Rdx, c->R8,
                 c->R15);
        }
    }
    /* RPC errors rpcrt4 raises (RPC_S_* / EPT_S_*, 0x6A4-0x7FF): which call met them. RPC_X_WRONG_STUB_VERSION (0x725)
       = a Win10 proxy or stub that Win7's rpcrt4 refuses (ndr_compat, wxrmarshal.inc) */
    {
        static volatile LONG nv;
        if (er->ExceptionCode >= 0x6A4 && er->ExceptionCode <= 0x7FF && InterlockedIncrement(&nv) <= 8) {
            char what[80];
            _snprintf(what, sizeof what, "RPC error %lu (0x%lx) on thread %lu",
                      (unsigned long)er->ExceptionCode, (unsigned long)er->ExceptionCode, GetCurrentThreadId());
            crash_stack(ep->ContextRecord, what);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void crash_log_install(void)
{
#ifndef WXR_RETAIL /* retail logs nothing: no handler */
    AddVectoredExceptionHandler(1, crash_veh);
#endif
}

/* OutputDebugStringW (forced): with WXR_DBGLOG=1 the text also goes to the log, the only trace of wil's ReturnHr /
   LogHr lines in a process no debugger watches (the broker and the Windows services it hosts) */
__declspec(dllexport) void WINAPI OutputDebugStringW(LPCWSTR s)
{
    typedef void(WINAPI * F)(LPCWSTR);
    static F f;
    static int on = -1;
    if (on < 0) {
        on = GetEnvironmentVariableA("WXR_DBGLOG", NULL, 0) ? 1 : 0;
    }
    if (on && s) {
        slog("[dbg] %.400ls", s);
    }
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("kernel32.dll"), "OutputDebugStringW");
    }
    if (f) {
        f(s);
    }
}

/* IsDebuggerPresent (forced): with WXR_DBGLOG=1 Windows 10's DLLs are told a debugger is there, so wil writes its
   ReturnHr / LogHr lines (it does so only for a debugger), which OutputDebugStringW above puts in the log */
__declspec(dllexport) BOOL WINAPI IsDebuggerPresent(void)
{
    typedef BOOL(WINAPI * F)(void);
    static F f;
    static int on = -1;
    if (on < 0) {
        on = GetEnvironmentVariableA("WXR_DBGLOG", NULL, 0) ? 1 : 0;
    }
    if (on) {
        return TRUE;
    }
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("kernel32.dll"), "IsDebuggerPresent");
    }
    return f ? f() : FALSE;
}