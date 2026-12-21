// OnDemandBrokerClient.dll stand-in for WXR.
//
// Win10's TokenBroker starts an account provider's background task (CloudExperienceHost's BackgroundTokenProvider) through
// OnDemandBrokerClient.dll, whose real implementation is an RPC client of the BrokerInfrastructure service (bisrv.dll). That service
// is not hosted on Win7; this DLL exports the same entry point and the same object layout (vtable of OnDemandBrokerClient:
// IUnknown, RegisterSessionInternal, RegisterSession, UnregisterSession x2, LaunchBackgroundTask, CancelBackgroundTask, ...)
// and hands the launch to the WXR broker instead.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

typedef ULONG_PTR A;
static HMODULE g_self;

static void olog(const char *fmt, ...)
{
    char b[1024], path[MAX_PATH];
    va_list ap;
    int n;
    FILE *f;
    n = snprintf(b, sizeof b, "[odbc %lu] ", GetCurrentProcessId());
    va_start(ap, fmt);
    vsnprintf(b + n, sizeof b - n, fmt, ap);
    va_end(ap);
    OutputDebugStringA(b);
    GetModuleFileNameA(g_self, path, MAX_PATH);
    {
        char *s = strrchr(path, '\\');
        if (s) strcpy(s + 1, "odbc.log");
    }
    f = fopen(path, "ab");
    if (f) { fputs(b, f); fputc('\n', f); fclose(f); }
}

// printable form of one argument: pointer to wide text, HSTRING, or plain value
static void describe(int i, A v)
{
    char buf[400];
    int n = 0;
    {
        if (v > 0x10000 && v < 0x00007FFFFFFFFFFFull && !IsBadReadPtr((void *)v, 32)) {
            const WCHAR *w = (const WCHAR *)v;
            if (w[0] >= 0x20 && w[0] < 0x7f && w[1] >= 0x20 && w[1] < 0x7f) {
                n = snprintf(buf, sizeof buf, "arg%d=%p wide \"", i, (void *)v);
                for (int k = 0; k < 120 && w[k] && n < 380; k++) buf[n++] = w[k] < 0x7f ? (char)w[k] : '?';
                buf[n++] = '"'; buf[n] = 0;
            } else {
                const unsigned char *p = (const unsigned char *)v;
                n = snprintf(buf, sizeof buf, "arg%d=%p bytes", i, (void *)v);
                for (int k = 0; k < 24; k++) n += snprintf(buf + n, sizeof buf - n, " %02x", p[k]);
            }
        } else
            snprintf(buf, sizeof buf, "arg%d=0x%llx", i, (unsigned long long)v);
    }
    olog("%s", buf);
}

typedef struct Client Client;
struct Client {
    const void *const *vt;    // primary vtable (the one TokenBroker uses)
    LONG ref;
    LONG nextSession;
};

static HRESULT __stdcall Qi(Client *c, REFIID r, void **o)
{
    (void)r;
    *o = c;
    InterlockedIncrement(&c->ref);
    return S_OK;
}
static ULONG __stdcall AddRef(Client *c) { return InterlockedIncrement(&c->ref); }
static ULONG __stdcall Release(Client *c) { return InterlockedDecrement(&c->ref); }

// RegisterSessionInternal(this, sid, sessionType, callbacks, *sessionId)
static HRESULT __stdcall RegisterSessionInternal(Client *c, A sid, A type, A cb, A out, A a5, A a6)
{
    olog("RegisterSessionInternal sid=%p type=%llu cb=%p out=%p", (void *)sid, (unsigned long long)type, (void *)cb, (void *)out);
    if (out) *(DWORD *)out = (DWORD)InterlockedIncrement(&c->nextSession);
    return S_OK;
}
static HRESULT __stdcall RegisterSession(Client *c, A a1, A a2, A a3, A a4)
{
    olog("RegisterSession %llx %llx %llx %llx", (unsigned long long)a1, (unsigned long long)a2, (unsigned long long)a3, (unsigned long long)a4);
    return S_OK;
}
static HRESULT __stdcall Unregister(Client *c, A a1, A a2) { olog("UnregisterSession %llx %llx", (unsigned long long)a1, (unsigned long long)a2); return S_OK; }

// The task is run by wxrbgtask.exe (the layer's folder), started by the broker under the package's identity:
// package full name, task class, the trigger details class (16 bytes) and the serialized trigger details (buffer, size).
typedef DWORD(WINAPI *PStartTask)(const WCHAR *, const WCHAR *);
static void start_task(A pkg, A cls, A clsid, A buf, A size)
{
    PStartTask start = (PStartTask)GetProcAddress(GetModuleHandleA(NULL), "WxrBrokerStartTask");
    WCHAR args[1400], dir[MAX_PATH], file[MAX_PATH], *s;
    char gs[64];
    const GUID *g = (const GUID *)clsid;
    static LONG n;
    FILE *f;
    if (!start || !pkg || !cls || !clsid || !buf || IsBadReadPtr((void *)buf, (UINT_PTR)size) || IsBadReadPtr((void *)clsid, 16)) {
        olog("start_task: nothing to run (start %p)", (void *)start);
        return;
    }
    GetModuleFileNameW(NULL, dir, MAX_PATH);
    if ((s = wcsrchr(dir, L'\\'))) *s = 0;
    GetTempPathW(MAX_PATH, file);
    _snwprintf(file + wcslen(file), 40, L"wxr_bgtask_%lu_%ld.bin", GetCurrentProcessId(), InterlockedIncrement(&n));
    f = _wfopen(file, L"wb");
    if (!f) { olog("start_task: cannot write %ls", file); return; }
    fwrite((void *)buf, 1, (size_t)size, f);
    fclose(f);
    snprintf(gs, sizeof gs, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", g->Data1, g->Data2, g->Data3, g->Data4[0], g->Data4[1],
             g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
    _snwprintf(args, 1400, L"%hs \"%ls\" %ls \"%ls\\iidcand.txt\"", gs, file, (const WCHAR *)cls, dir);
    olog("starting %ls: %ls", (const WCHAR *)pkg, args);
    olog("  -> pid %lu", (unsigned long)start((const WCHAR *)pkg, args));
}
// LaunchBackgroundTask(this, sid, sid2, sessionId, then 8 stack args; the last one is the 16-byte work item id)
static HRESULT __stdcall Launch(Client *c, A sid, A sid2, A sess, A s0, A s1, A s2, A s3, A s4, A s5, A s6, A s7)
{
    GUID id;
    A v[11];
    v[0] = sid; v[1] = sid2; v[2] = sess; v[3] = s0; v[4] = s1; v[5] = s2; v[6] = s3; v[7] = s4; v[8] = s5; v[9] = s6; v[10] = s7;
    olog("LaunchBackgroundTask");
    for (int i = 0; i < 11; i++) describe(i, v[i]);
    CoCreateGuid(&id);
    if (s7 && !IsBadWritePtr((void *)s7, 16)) *(GUID *)s7 = id;
    start_task(s0, s1, s2, s3, s4);
    return S_OK;
}
static HRESULT __stdcall Cancel(Client *c, A a1, A a2, A a3) { olog("CancelBackgroundTask %llx %llx %llx", (unsigned long long)a1, (unsigned long long)a2, (unsigned long long)a3); return S_OK; }
static HRESULT __stdcall Other(Client *c) { olog("unexpected slot"); return E_NOTIMPL; }

static const void *const g_vt[] = {
    (void *)Qi, (void *)AddRef, (void *)Release,
    (void *)RegisterSessionInternal, (void *)RegisterSession, (void *)Unregister, (void *)Unregister,
    (void *)Launch, (void *)Cancel,
    (void *)Other, (void *)Other, (void *)Other, (void *)Other, (void *)Other, (void *)Other, (void *)Other,
};

static Client g_client = { g_vt, 1, 0 };

__declspec(dllexport) HRESULT CreateOnDemandBrokerClient(const WCHAR *caller, void **out)
{
    olog("CreateOnDemandBrokerClient(%ls)", caller ? caller : L"(null)");
    *out = &g_client;
    InterlockedIncrement(&g_client.ref);
    return S_OK;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    if (why == DLL_PROCESS_ATTACH) { g_self = h; olog("loaded"); }
    return TRUE;
}




