// OnDemandBrokerClient.dll stand-in for WXR.
//
// Win10's TokenBroker starts an account provider's background task (CloudExperienceHost's BackgroundTokenProvider) through
// OnDemandBrokerClient.dll, whose real implementation is an RPC client of the BrokerInfrastructure service (bisrv.dll). That service
// is not hosted on Win7; this DLL exports the same entry point and the same object layout (vtable of OnDemandBrokerClient:
// IUnknown, RegisterSessionInternal, RegisterSession, UnregisterSession x2, LaunchBackgroundTask, CancelBackgroundTask, ...)
// so that TokenBroker gets its sessions. Background tasks are not run: the sign-in goes through wlidsvc.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

typedef ULONG_PTR A;
static HMODULE g_self;

#ifdef WXR_RETAIL /* retail build: no log */
#define olog(...) ((void)0)
#else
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
#endif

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

// LaunchBackgroundTask(this, sid, sid2, sessionId, then 8 stack args; the last one is the 16-byte work item id)
static HRESULT __stdcall Launch(Client *c, A sid, A sid2, A sess, A s0, A s1, A s2, A s3, A s4, A s5, A s6, A s7)
{
    A v[11];
    v[0] = sid; v[1] = sid2; v[2] = sess; v[3] = s0; v[4] = s1; v[5] = s2; v[6] = s3; v[7] = s4; v[8] = s5; v[9] = s6; v[10] = s7;
    olog("LaunchBackgroundTask");
    for (int i = 0; i < 11; i++) describe(i, v[i]);
    return E_NOTIMPL; // the sign-in does not use the provider's background task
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




