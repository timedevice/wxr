/* wxrsys.c - user-mode implementations of Windows 8/10 system functions that Microsoft's real WinRT/XAML DLLs import
   and Windows 7 (+VxKex) lacks, and the loader layer that runs those DLLs (wxrldr.inc). x64 only. Nothing silently
   pretends to work: real implementations are marked [impl], the rest are [stub] and log every call to wxrsys.log. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <tlhelp32.h>
#include <stdlib.h>
#include <objbase.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <wchar.h>
#include "../common/wxr_com.h"

typedef LONG NTSTATUS;
#define STATUS_SUCCESS         ((NTSTATUS)0)
#define STATUS_NOT_IMPLEMENTED ((NTSTATUS)0xC0000002)
#undef STATUS_INVALID_HANDLE
#define STATUS_INVALID_HANDLE ((NTSTATUS)0xC0000008)
#undef STATUS_INVALID_PARAMETER
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xC000000D)
#define STATUS_CANCELLED         ((NTSTATUS)0xC0000120)
#define STATUS_NOT_FOUND         ((NTSTATUS)0xC0000225)
#define STATUS_BUFFER_TOO_SMALL  ((NTSTATUS)0xC0000023)
#undef STATUS_NO_MEMORY
#define STATUS_NO_MEMORY    ((NTSTATUS)0xC0000017)
#define ERROR_NO_PACKAGE_ID 15700
#ifndef E_BOUNDS
#define E_BOUNDS ((HRESULT)0x8000000BL) /* MinGW's Win7 headers predate the documented Win8 HRESULT */
#endif

/* ---------------- logging ---------------- Retail builds (build.ps1 retail, -DWXR_RETAIL) log nothing: slog returns
   before formatting, so wxrsys.log is never written. */
static CRITICAL_SECTION g_cs;
static int g_cs_init;
/* <layer dir>\wxrsys.log, set once at process attach: slog runs inside other components' locks (CoreMessaging's
   while it reads WNF state), so it must never take the loader lock itself (GetModuleHandleEx/GetModuleFileName do) */
static char g_logpath[MAX_PATH];
/* keeps the caller's last error: opening the log file sets ERROR_ALREADY_EXISTS, which callers then saw as their own */
static void slog(const char *fmt, ...)
{
    static LONG n;
    char b[512];
    va_list ap;
    FILE *f;
    char path[MAX_PATH];
    DWORD le;
#ifdef WXR_RETAIL
    (void)fmt;
    return;
#endif
    le = GetLastError();
    if (InterlockedIncrement(&n) > 40000) {
        return;
    }
    va_start(ap, fmt);
    _vsnprintf(b, sizeof b - 1, fmt, ap);
    va_end(ap);
    b[sizeof b - 1] = 0;
    /* shows up inline in wxrrun's log */
    if (!strncmp(b, "[shell]", 7) || !strncmp(b, "[win]", 5) || !strncmp(b, "[rgaf]", 6)) {
        char d[560];
        _snprintf(d, sizeof d - 2, "%s\n", b);
        OutputDebugStringA(d);
    }
    if (!g_logpath[0]) {
        SetLastError(le);
        return;
    }
    lstrcpynA(path, g_logpath, MAX_PATH);
    /* "[pid/tid] s.mmm text": time since the process's first log line */
    {
        static DWORD t0;
        DWORD t = GetTickCount();
        if (!t0) {
            t0 = t;
        }
        t -= t0;
        f = fopen(path, "a");
        if (f) {
            fprintf(f, "[%lu/%lu] %lu.%03lu %s\n", GetCurrentProcessId(), GetCurrentThreadId(), t / 1000, t % 1000, b);
            fclose(f);
        }
    }
    SetLastError(le);
}
/* <layer dir>\wxrcrash.log: what ended an app (fail-fast), written by every build including retail, so a user's
   report can carry the cause. One line per event; the file starts over past 256 KB. Never on a hot path. */
static char g_crashpath[MAX_PATH];
static void crash_note(const char *what, HRESULT hr, int skip)
{
    char b[1800], exe[MAX_PATH] = "?", *e;
    void *bt[24];
    USHORT n, i;
    int k;
    SYSTEMTIME st;
    FILE *f;
    DWORD le = GetLastError();
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!g_crashpath[0]) {
        return;
    }
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    e = strrchr(exe, '\\');
    GetLocalTime(&st);
    k = _snprintf(b, 300, "%04u-%02u-%02u %02u:%02u:%02u %s (pid %lu): %s 0x%08lX, stack:", st.wYear, st.wMonth,
                  st.wDay, st.wHour, st.wMinute, st.wSecond, e ? e + 1 : exe, GetCurrentProcessId(), what,
                  (unsigned long)hr);
    if (k < 0) {
        k = 0;
    }
    n = RtlCaptureStackBackTrace((ULONG)skip + 1, 24, bt, NULL);
    for (i = 0; i < n && k < 1700; i++) {
        HMODULE m = NULL;
        char p[MAX_PATH];
        const char *s;
        int w;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)bt[i], &m) &&
            m && GetModuleFileNameA(m, p, MAX_PATH)) {
            s = strrchr(p, '\\');
            w = _snprintf(b + k, 1790 - k, " %s+0x%llx", s ? s + 1 : p,
                          (unsigned long long)((BYTE *)bt[i] - (BYTE *)m));
        } else {
            w = _snprintf(b + k, 1790 - k, " %p", bt[i]);
        }
        if (w < 0) {
            break;
        }
        k += w;
    }
    b[k < 1790 ? k : 1790] = 0;
    f = fopen(g_crashpath, GetFileAttributesExA(g_crashpath, GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 256 * 1024
                                   ? "w"
                                   : "a");
    if (f) {
        fprintf(f, "%s\n", b);
        fclose(f);
    }
    SetLastError(le);
}
/* wxrstub's rt_log writes here too */
__declspec(dllexport) void WINAPI WxrLog(const char *s)
{
    if (s) {
        slog("%s", s);
    }
}
#define STUB_LOG(n) slog("[stub] %s called", n)
/* the first n times only: for calls that come many times a second (wxrsys.log is not bounded) */
#define SLOG_FIRST(n, ...)                    \
    do {                                      \
        static volatile LONG k_;              \
        if (InterlockedIncrement(&k_) <= (n)) \
            slog(__VA_ARGS__);                \
    } while (0)

/* Called by the loader's logging thunks for imports nobody implements (r11 = name). Returns 0. */
__declspec(dllexport) ULONG_PTR WxrUnimplC(const char *name)
{
    slog("[unimpl] %s called (generated thunk)", name ? name : "?");
    if (name && (!strncmp(name, "Nt", 2) || !strncmp(name, "Zw", 2) || !strncmp(name, "Rtl", 3))) {
        return (ULONG_PTR)STATUS_NOT_IMPLEMENTED;
    }
    return 0;
}
/* asm entry: the thunk did  lea r11,[name] ; jmp [IAT]  so r11 = name.  Keep rcx,rdx,r8,r9. */
__asm__(".text\n.globl WxrUnimpl\nWxrUnimpl:\n"
        "push %rcx\n push %rdx\n push %r8\n push %r9\n sub $40,%rsp\n"
        "mov %r11,%rcx\n call WxrUnimplC\n add $40,%rsp\n pop %r9\n pop %r8\n pop %rdx\n pop %rcx\n ret\n");

/* Per-thread variables. MinGW's gcc ignores __declspec(thread) (the -w build hides the warning), which made them one
   copy for the whole process, and gcc's __thread would need libgcc_s. WXR_THREAD_VAR(type, name) gives name##_ptr():
   this thread's zero-initialised copy, kept in a TlsAlloc slot. */
static void *wxr_tls_block(volatile LONG *idx, SIZE_T size)
{
    void *p;
    if ((DWORD)*idx == TLS_OUT_OF_INDEXES) {
        DWORD n = TlsAlloc();
        if ((DWORD)InterlockedCompareExchange(idx, (LONG)n, (LONG)TLS_OUT_OF_INDEXES) != TLS_OUT_OF_INDEXES) {
            TlsFree(n);
        }
    }
    if ((DWORD)*idx == TLS_OUT_OF_INDEXES) {
        return NULL;
    }
    if (!(p = TlsGetValue((DWORD)*idx))) {
        p = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
        TlsSetValue((DWORD)*idx, p);
    }
    return p;
}
#define WXR_THREAD_VAR(type, name)                                   \
    static volatile LONG name##_tlsi = (LONG)TLS_OUT_OF_INDEXES;     \
    static type *name##_ptr(void)                                    \
    {                                                                \
        static type dead;                                            \
        type *p = (type *)wxr_tls_block(&name##_tlsi, sizeof(type)); \
        return p ? p : &dead;                                        \
    }
static void obj_type_name(HANDLE h, char *out, size_t n);
#include "../launcher/wxrpipe.inc" /* a root's broker pipe and registrar names */
#include "wxrntdll.inc"
#include "wxrdevquery.inc"
#include "wxrapisets.inc"
#include "wxrpkgnotify.inc" /* PackageCatalog events */
#include "wxruser.inc"
#include "wxrcom.inc"
#include "wxrwinacct.inc" /* the account Windows was signed in with */
#include "wxrgdk.inc"
#include "wxrmarshal.inc"
#include "wxrwin8.inc"
#include "wxractivation.inc"
#include "wxrdx.inc" /* D3D 11.2/11.3 tear-offs over Win7's D3D 11.1 (Win10 d2d1) */
#ifndef ERROR_BAD_COMPRESSION_BUFFER
#define ERROR_BAD_COMPRESSION_BUFFER 605L
#endif
/* Compression API (cabinet.dll #40/#43/#45), MSZIP: Win10 d2d1's compressed built-in effect shaders */
#include "wxrcab.inc"
#include "wxrshellapi.inc"
#include "wxrstream.inc"
#include "wxruri.inc"
#include "wxrerror.inc"
#include "wxrinet.inc"
#include "wxrcompat.inc"
#include "wxraudio.inc"
#include "wxrmisc.inc"
#include "wxrclasses.inc"
#include "wxrbuiltin.inc"
#include "wxrscm.inc"
#include "wxrpackage.inc"
#include "wxrsuspend.inc" /* suspend before the end, as Windows 10 closes apps */
#include "wxrldr.inc"       /* the loader layer: runs the image's Win10 files */
#include "wxrtheme.inc"     /* theme animations from Win10's aero.msstyles */
#include "wxrchild.inc"     /* packaged exes an app starts itself get the layer too */
#include "wxrstorage.inc"   /* StorageFolder stand-in for Package.InstalledLocation */
#include "wxrprop.inc"      /* MF property handler for tags, propsys lookup, no third-party in-proc COM */
#include "wxrgameinput.inc" /* GameInput stand-in when the real one (its Win10 service) fails */
#include "wxrgetproc.inc"
#include "wxrwait.inc"
/* mrt100.dll (Windows' .NET Native runtime stub, delay-loaded by mrt100_app.dll; Win7 has none): mrt100_app asks for
   an optional "managed runtime service" inside a __try that only swallows exception 0x505 and then uses its
   defaults. user32 private #2633/#2647/#2648: InputHost's ActivationController for each CoreWindow (BOOL
   CreateActivationObject(kind, in, HANDLE *out); FALSE -> fail-fast). Win7 has no activation objects: each one is an
   unsignalled event, and configure/destroy succeed. */
__declspec(dllexport) BOOL WINAPI NtUserCreateActivationObject(int kind, void *in, HANDLE *out)
{
    (void)in;
    if (out) {
        *out = CreateEventW(NULL, TRUE, FALSE, NULL);
    }
    slog("[stub] NtUserCreateActivationObject(kind %d) -> event %p", kind, out ? *out : NULL);
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI NtUserConfigureActivationObject(void *a, void *b, void *c, void *d)
{
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    return TRUE;
}
__declspec(dllexport) BOOL WINAPI NtUserDestroyActivationObject(void *h)
{
    (void)h;
    return TRUE;
}
__declspec(dllexport) void *WINAPI GetManagedRuntimeService(const GUID *id, void *arg)
{
    (void)id;
    (void)arg;
    RaiseException(0x505, 0, 0, NULL);
    return NULL;
}
/* the broker's activation record for this process (wxrshell.inc), from WXR_ACTIVATION; the variable is removed so the
   app's own child processes do not inherit it */
static DWORD g_act_id;
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID x)
{
    (void)x;
    if (r == DLL_PROCESS_ATTACH) {
        char *s;
        g_self = h;
        {
            WCHAR v[16];
            if (GetEnvironmentVariableW(L"WXR_ACTIVATION", v, 16) && v[0]) {
                g_act_id = wcstoul(v, NULL, 10);
                SetEnvironmentVariableW(L"WXR_ACTIVATION", NULL);
            }
        }
        if (GetModuleFileNameA(h, g_logpath, MAX_PATH - 12) && (s = strrchr(g_logpath, '\\'))) {
            strcpy(s, "\\wxrsys.log");
        } else {
            g_logpath[0] = 0;
        }
        if (g_logpath[0]) {
            lstrcpynA(g_crashpath, g_logpath, MAX_PATH);
            strcpy(strrchr(g_crashpath, '\\'), "\\wxrcrash.log");
        }
        wxr_start(h);
    }
    return TRUE;
}

#include "wxrpump.inc"
#include "wxrshell.inc"
