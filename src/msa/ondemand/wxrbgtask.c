// wxrbgtask.exe: runs one WinRT background task of a package, the way Windows' background task host does it for the
// token broker's account provider (CloudExperienceHost's MicrosoftAccount.TokenProvider.BackgroundTokenProvider).
// Started by the OnDemandBrokerClient stand-in (ondemand.c, in the broker) under the provider package's identity:
//   wxrbgtask.exe <trigger details CLSID> <buffer file> <task class> [candidate IIDs file]
// It makes the trigger details object from the buffer (the class's factory: CreateEventDetailsInstance), makes the task
// object, and calls IBackgroundTask::Run with a task instance whose TriggerDetails is that object. The provider
// reports the result to the token broker itself; this only keeps the process alive until the task completes.
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <setjmp.h>

static char g_logpath[MAX_PATH];
static void blog(const char *fmt, ...)
{
    char b[1200];
    va_list ap;
    int n = snprintf(b, sizeof b, "[bgtask %lu %lu] ", GetCurrentProcessId(), GetTickCount());
    FILE *f;
    va_start(ap, fmt);
    vsnprintf(b + n, sizeof b - n, fmt, ap);
    va_end(ap);
    OutputDebugStringA(b);
    f = fopen(g_logpath, "ab");
    if (f) { fputs(b, f); fputc('\n', f); fclose(f); }
}

static const GUID IID_BgTask = {0x7D13D534, 0xFD12, 0x43CE, {0x8C, 0x22, 0xEA, 0x1F, 0xF1, 0x3C, 0x06, 0xDF}};
static const GUID IID_Insp = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
static const GUID IID_ActFactory = {0x00000035, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID IID_TaskInst = {0x865BDA7A, 0x21D8, 0x4573, {0x8F, 0x32, 0x92, 0x8A, 0x1B, 0x06, 0x41, 0xF6}};
static const GUID IID_Deferral = {0x93CC156D, 0xAF27, 0x4DD3, {0x84, 0x6E, 0x24, 0xEE, 0x40, 0xCA, 0xD4, 0xAB}};

static HANDLE g_done;
static void *g_trigger; // IInspectable *
static GUID g_instid;

// ---- IBackgroundTaskDeferral ----
typedef struct { const void *const *vt; LONG ref; } Obj;
static HRESULT __stdcall Def_QI(Obj *o, const GUID *iid, void **out)
{
    if (IsEqualGUID(iid, &IID_Deferral) || IsEqualGUID(iid, &IID_Insp) || IsEqualGUID(iid, &IID_IUnknown)) {
        *out = o; InterlockedIncrement(&o->ref); return S_OK;
    }
    *out = NULL; return E_NOINTERFACE;
}
static ULONG __stdcall Obj_AddRef(Obj *o) { return InterlockedIncrement(&o->ref); }
static ULONG __stdcall Obj_Release(Obj *o) { return InterlockedDecrement(&o->ref); }
static HRESULT __stdcall Obj_GetIids(Obj *o, ULONG *n, GUID **iids) { *n = 0; *iids = NULL; return S_OK; }
static HRESULT __stdcall Obj_GetName(Obj *o, void **s) { *s = NULL; return S_OK; }
static HRESULT __stdcall Obj_GetTrust(Obj *o, int *t) { *t = 0; return S_OK; }
static HRESULT __stdcall Def_Complete(Obj *o) { blog("deferral Complete"); SetEvent(g_done); return S_OK; }
static const void *const g_defvt[] = {(void *)Def_QI, (void *)Obj_AddRef, (void *)Obj_Release, (void *)Obj_GetIids,
                                      (void *)Obj_GetName, (void *)Obj_GetTrust, (void *)Def_Complete};
static Obj g_def = {g_defvt, 1};

// ---- IBackgroundTaskInstance ----
static HRESULT __stdcall Ti_QI(Obj *o, const GUID *iid, void **out)
{
    char s[64];
    if (IsEqualGUID(iid, &IID_TaskInst) || IsEqualGUID(iid, &IID_Insp) || IsEqualGUID(iid, &IID_IUnknown)) {
        *out = o; InterlockedIncrement(&o->ref); return S_OK;
    }
    snprintf(s, sizeof s, "%08lX-%04X-%04X", iid->Data1, iid->Data2, iid->Data3);
    blog("task instance QI %s refused", s);
    *out = NULL; return E_NOINTERFACE;
}
static HRESULT __stdcall Ti_InstanceId(Obj *o, GUID *id) { *id = g_instid; return S_OK; }
static HRESULT __stdcall Ti_Task(Obj *o, void **t) { *t = NULL; return S_OK; }
static HRESULT __stdcall Ti_Progress(Obj *o, ULONG *p) { *p = 0; return S_OK; }
static HRESULT __stdcall Ti_PutProgress(Obj *o, ULONG p) { return S_OK; }
static HRESULT __stdcall Ti_TriggerDetails(Obj *o, void **d)
{
    blog("get_TriggerDetails");
    *d = g_trigger;
    if (*d) { IUnknown_AddRef((IUnknown *)*d); }
    return S_OK;
}
static HRESULT __stdcall Ti_AddCanceled(Obj *o, void *h, LONGLONG *tok) { static LONGLONG n; *tok = ++n; return S_OK; }
static HRESULT __stdcall Ti_RemoveCanceled(Obj *o, LONGLONG tok) { return S_OK; }
static HRESULT __stdcall Ti_Suspended(Obj *o, ULONG *c) { *c = 0; return S_OK; }
static HRESULT __stdcall Ti_GetDeferral(Obj *o, void **d)
{
    blog("GetDeferral");
    ResetEvent(g_done);
    *d = &g_def; InterlockedIncrement(&g_def.ref); return S_OK;
}
static const void *const g_tivt[] = {(void *)Ti_QI, (void *)Obj_AddRef, (void *)Obj_Release, (void *)Obj_GetIids,
                                     (void *)Obj_GetName, (void *)Obj_GetTrust,
                                     (void *)Ti_InstanceId, (void *)Ti_Task, (void *)Ti_Progress, (void *)Ti_PutProgress,
                                     (void *)Ti_TriggerDetails, (void *)Ti_AddCanceled, (void *)Ti_RemoveCanceled,
                                     (void *)Ti_Suspended, (void *)Ti_GetDeferral};
static Obj g_ti = {g_tivt, 1};

static jmp_buf g_jb;
static volatile int g_guard;
static LONG CALLBACK guard_veh(EXCEPTION_POINTERS *e)
{
    if (g_guard && (e->ExceptionRecord->ExceptionCode >> 28) == 0xC) {
        blog("exception %08lX at %p", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
        g_guard = 0;
        longjmp(g_jb, 1);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static int parse_guid(const char *s, GUID *g)
{
    unsigned d1, d2, d3, b[8];
    if (*s == '{') s++;
    if (sscanf(s, "%8x-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x", &d1, &d2, &d3, &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &b[6], &b[7]) != 11)
        return 0;
    g->Data1 = d1; g->Data2 = (WORD)d2; g->Data3 = (WORD)d3;
    for (int i = 0; i < 8; i++) g->Data4[i] = (BYTE)b[i];
    return 1;
}

// WXR_BGTRACE=<module!export,...>: logs the calls of those functions that return a failure (negative) value, with the first
// argument (a GUID is printed when it is readable) - finds which call returns an HRESULT that is not logged anywhere else
#define MAXTR 16
static struct { BYTE *at; BYTE orig; char name[48]; } g_tr[MAXTR];
static int g_ntr;
static __declspec(thread) struct { BYTE *ret; BYTE retorig; int idx; GUID g; int hasg; BYTE *rearm; } t_st[6];
static __declspec(thread) int t_depth;
static void poke(BYTE *p, BYTE v)
{
    DWORD old;
    VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old);
    *p = v;
    VirtualProtect(p, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 1);
}
static LONG CALLBACK trace_veh(EXCEPTION_POINTERS *e)
{
    BYTE *ip = (BYTE *)e->ExceptionRecord->ExceptionAddress;
    int i;
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT) {
        for (i = 0; i < g_ntr; i++) {
            if (g_tr[i].at == ip && t_depth < 6) {
                BYTE *ret = *(BYTE **)e->ContextRecord->Rsp;
                const GUID *g = (const GUID *)e->ContextRecord->Rcx;
                if (strstr(g_tr[i].name, "CoUnmarshalInterface") && !IsBadReadPtr((void *)e->ContextRecord->Rcx, 8)) {
                    IStream *s = (IStream *)e->ContextRecord->Rcx, *c = NULL;
                    BYTE b[64];
                    ULONG got = 0;
                    if (SUCCEEDED(s->lpVtbl->Clone(s, &c)) && c) {
                        GUID *cls = (GUID *)(b + 24);
                        memset(b, 0, sizeof b);
                        c->lpVtbl->Read(c, b, sizeof b, &got);
                        blog("unmarshal objref: flags %lu iid %08lX; custom class {%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", *(DWORD *)(b + 4),
                             *(DWORD *)(b + 8), cls->Data1, cls->Data2, cls->Data3, cls->Data4[0], cls->Data4[1], cls->Data4[2], cls->Data4[3],
                             cls->Data4[4], cls->Data4[5], cls->Data4[6], cls->Data4[7]);
                        c->lpVtbl->Release(c);
                    }
                }
                t_st[t_depth].idx = i;
                t_st[t_depth].ret = ret;
                t_st[t_depth].retorig = *ret;
                t_st[t_depth].hasg = g && !IsBadReadPtr(g, 16);
                if (t_st[t_depth].hasg) t_st[t_depth].g = *g;
                t_st[t_depth].rearm = ip;
                poke(ip, g_tr[i].orig);
                poke(ret, 0xCC);
                t_depth++;
                e->ContextRecord->EFlags |= 0x100;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
        for (i = t_depth - 1; i >= 0; i--) {
            if (t_st[i].ret == ip) {
                if ((LONG)e->ContextRecord->Rax < 0) {
                    GUID *g = &t_st[i].g;
                    blog("%s -> 0x%08lX (rcx guid {%08lX-%04X-%04X-%02X%02X-...} if any)", g_tr[t_st[i].idx].name, (unsigned long)e->ContextRecord->Rax,
                         g->Data1, g->Data2, g->Data3, g->Data4[0], g->Data4[1]);
                }
                poke(ip, t_st[i].retorig);
                t_depth = i;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
    } else if (e->ExceptionRecord->ExceptionCode == EXCEPTION_SINGLE_STEP) {
        for (i = 0; i < g_ntr; i++) {
            if (t_depth > 0 && t_st[t_depth - 1].rearm == g_tr[i].at) {
                poke(g_tr[i].at, 0xCC);
                t_st[t_depth - 1].rearm = NULL;
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void trace_install(const char *list)
{
    char l[600], *tok;
    lstrcpynA(l, list, sizeof l);
    AddVectoredExceptionHandler(1, trace_veh);
    for (tok = strtok(l, ","); tok && g_ntr < MAXTR; tok = strtok(NULL, ",")) {
        char mod[64], *bang;
        lstrcpynA(mod, tok, sizeof mod);
        bang = strchr(mod, 0x21);
        if (!bang) continue;
        *bang++ = 0;
        HMODULE m = LoadLibraryA(mod);
        FARPROC p = m ? GetProcAddress(m, bang) : NULL;
        if (!p) { blog("trace: %s not found", tok); continue; }
        lstrcpynA(g_tr[g_ntr].name, tok, 48);
        g_tr[g_ntr].at = (BYTE *)p;
        g_tr[g_ntr].orig = *g_tr[g_ntr].at;
        poke(g_tr[g_ntr].at, 0xCC);
        g_ntr++;
    }
    blog("tracing %d functions", g_ntr);
}
int main(int argc, char **argv)
{
    HRESULT hr;
    GUID clsid, cand[400];
    int ncand = 0;
    void *fac = NULL;
    BYTE *buf = NULL;
    long blen = 0;
    FILE *f;
    char *s;
    WCHAR wcls[260];
    void *hs = NULL;
    HMODULE rt;

    GetModuleFileNameA(NULL, g_logpath, MAX_PATH);
    if ((s = strrchr(g_logpath, '\\'))) strcpy(s + 1, "bgtask.log");
    if (argc < 4 || !parse_guid(argv[1], &clsid)) { blog("usage: <clsid> <bufferfile> <taskclass> [iids]"); return 2; }
    AddVectoredExceptionHandler(1, guard_veh);
    { char tl[600]; if (GetEnvironmentVariableA("WXR_BGTRACE", tl, sizeof tl)) trace_install(tl); }
    g_done = CreateEventA(NULL, TRUE, TRUE, NULL);
    CoCreateGuid(&g_instid);
    {
        typedef HRESULT(__stdcall * RoInit)(int);
        HMODULE w = LoadLibraryA("api-ms-win-core-winrt-l1-1-0.dll");
        RoInit ri = w ? (RoInit)GetProcAddress(w, "RoInitialize") : NULL;
        hr = ri ? ri(1 /* RO_INIT_MULTITHREADED */) : E_NOTIMPL;
    }
    blog("start: clsid %s task %s RoInitialize 0x%08lX", argv[1], argv[3], (unsigned long)hr);
    f = fopen(argv[2], "rb");
    if (f) {
        fseek(f, 0, SEEK_END); blen = ftell(f); fseek(f, 0, SEEK_SET);
        buf = malloc(blen + 1); fread(buf, 1, blen, f); fclose(f);
    }
    blog("buffer %ld bytes", blen);
    if (argc > 4 && (f = fopen(argv[4], "r"))) {
        char l[100];
        while (fgets(l, sizeof l, f) && ncand < 400) if (parse_guid(l, &cand[ncand])) ncand++;
        fclose(f);
    }

    // the custom marshalers the buffer's objects may name: bound here first (the layer's class table), so that Win7's ole32,
    // which creates them from the registry, gets the bound DLL
    {
        static const GUID mc[] = {{0xFE3C02B0, 0xB9FF, 0x4A45, {0xAE, 0x19, 0xE9, 0xA8, 0xD4, 0x89, 0x35, 0x11}},
                                  {0xDB5286F5, 0xC166, 0x4032, {0x95, 0xE2, 0x70, 0xD6, 0x2C, 0x8D, 0x26, 0xDA}},
                                  {0xCCC63AE1, 0x56A5, 0x4F9C, {0xAB, 0xE8, 0xE5, 0x56, 0x74, 0xF0, 0xC0, 0xA6}},
                                  {0xF6C29334, 0x47DC, 0x4397, {0x91, 0x50, 0xF5, 0x49, 0xCF, 0x1D, 0x48, 0x61}}};
        for (int i = 0; i < 4; i++) {
            void *cf = NULL;
            HRESULT h = CoGetClassObject(&mc[i], CLSCTX_INPROC_SERVER, NULL, &IID_IUnknown, &cf);
            blog("bind marshaler %d: 0x%08lX", i, (unsigned long)h);
        }
    }
    {   // WinTypes.dll's proxies (async operations, collections, streams) get mapped when its factory is first handed out
        typedef HRESULT(WINAPI * PPsf)(const GUID *, IUnknown **);
        HMODULE lay = GetModuleHandleA("wxrsys.dll");
        PPsf psf = lay ? (PPsf)GetProcAddress(lay, "WxrPSFactory") : NULL;
        static const GUID ibuf = {0x905A0FE0, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
        IUnknown *pf = NULL;
        HRESULT h = psf ? psf(&ibuf, &pf) : E_NOTIMPL;
        blog("WinTypes proxies: 0x%08lX", (unsigned long)h);
        if (pf) IUnknown_Release(pf);
    }
    // trigger details: the class's factory, then its factory method taking (size, bytes)
    hr = CoGetClassObject(&clsid, CLSCTX_INPROC_SERVER, NULL, &IID_IUnknown, &fac);
    blog("CoGetClassObject(trigger details) 0x%08lX", (unsigned long)hr);
    if (SUCCEEDED(hr) && fac) {
        void *q;
        int isinsp = SUCCEEDED(IUnknown_QueryInterface((IUnknown *)fac, &IID_Insp, &q)) && q;
        blog("factory supports IInspectable: %d", isinsp);
        for (int i = 0; i < ncand; i++) {
            q = NULL;
            if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)fac, &cand[i], &q)) && q) {
                char gs[64];
                snprintf(gs, sizeof gs, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", cand[i].Data1, cand[i].Data2, cand[i].Data3,
                         cand[i].Data4[0], cand[i].Data4[1], cand[i].Data4[2], cand[i].Data4[3], cand[i].Data4[4], cand[i].Data4[5],
                         cand[i].Data4[6], cand[i].Data4[7]);
                blog("factory answers %s", gs);
                if (!IsEqualGUID(&cand[i], &IID_Insp) && !g_trigger) {
                    // CreateEventDetailsInstance(ULONG size, BYTE *bytes, IInspectable **out)
                    typedef HRESULT(__stdcall * CreateFn)(void *, ULONG, BYTE *, void *, const GUID *, void **);
                    int slot = isinsp ? 6 : 3;
                    CreateFn fn = (CreateFn)(*(void ***)q)[slot];
                    void *out = NULL;
                    HRESULT h2 = E_FAIL;
                    g_guard = 1;
                    if (!setjmp(g_jb)) { h2 = fn(q, (ULONG)blen, buf, NULL, &IID_Insp, &out); g_guard = 0; }
                    blog("  slot %d (size, bytes) -> 0x%08lX out %p", slot, (unsigned long)h2, out);
                    if (SUCCEEDED(h2) && out) g_trigger = out;
                }
                IUnknown_Release((IUnknown *)q);
            }
        }
    }
    blog("trigger details object: %p", g_trigger);

    // the task object
    rt = LoadLibraryA("combase.dll");
    {
        typedef HRESULT(__stdcall * CreateHs)(const WCHAR *, UINT32, void **);
        typedef HRESULT(__stdcall * GetAF)(void *, const GUID *, void **);
        CreateHs mk = (CreateHs)GetProcAddress(GetModuleHandleA("api-ms-win-core-winrt-string-l1-1-0.dll") ? GetModuleHandleA("api-ms-win-core-winrt-string-l1-1-0.dll") : rt, "WindowsCreateString");
        GetAF af = (GetAF)GetProcAddress(GetModuleHandleA("api-ms-win-core-winrt-l1-1-0.dll") ? GetModuleHandleA("api-ms-win-core-winrt-l1-1-0.dll") : rt, "RoGetActivationFactory");
        void *afac = NULL, *task = NULL;
        MultiByteToWideChar(CP_UTF8, 0, argv[3], -1, wcls, 260);
        if (!mk || !af) { blog("no WinRT entry points"); return 3; }
        mk(wcls, (UINT32)wcslen(wcls), &hs);
        hr = af(hs, &IID_ActFactory, &afac);
        blog("RoGetActivationFactory(%s) 0x%08lX", argv[3], (unsigned long)hr);
        if (FAILED(hr) || !afac) return 4;
        {
            typedef HRESULT(__stdcall * Act)(void *, void **);
            hr = ((Act)(*(void ***)afac)[6])(afac, &task);
            blog("ActivateInstance 0x%08lX task %p", (unsigned long)hr, task);
        }
        if (task) {
            void *run = NULL;
            GUID *iids = NULL;
            ULONG n = 0;
            typedef HRESULT(__stdcall * GetIids)(void *, ULONG *, GUID **);
            if (SUCCEEDED(((GetIids)(*(void ***)task)[3])(task, &n, &iids))) {
                for (ULONG i = 0; i < n; i++) {
                    char gs[64];
                    snprintf(gs, sizeof gs, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", iids[i].Data1, iids[i].Data2, iids[i].Data3,
                             iids[i].Data4[0], iids[i].Data4[1], iids[i].Data4[2], iids[i].Data4[3], iids[i].Data4[4], iids[i].Data4[5],
                             iids[i].Data4[6], iids[i].Data4[7]);
                    blog("task implements %s", gs);

                }
            }
            if (!run || 1) {
                void *q = NULL;
                if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)task, &IID_BgTask, &q)) && q) run = q;
                blog("QI IBackgroundTask -> %p", q);
            }
            for (int i = 0; i < ncand && !run; i++) {
                void *q = NULL;
                if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)task, &cand[i], &q)) && q && !IsEqualGUID(&cand[i], &IID_Insp)) {
                    blog("task answers candidate %08lX", cand[i].Data1);
                    run = q;
                }
            }
            if (run) {
                typedef HRESULT(__stdcall * RunFn)(void *, void *);
                HRESULT h2 = E_FAIL;
                blog("Run(task instance)");
                g_guard = 1;
                if (!setjmp(g_jb)) { h2 = ((RunFn)(*(void ***)run)[6])(run, &g_ti); g_guard = 0; }
                blog("Run -> 0x%08lX", (unsigned long)h2);
                blog("Web.Core base %p, TokenProvider.Core base %p, WAMExtension base %p", (void *)GetModuleHandleA("Windows.Security.Authentication.Web.Core.dll"),
                     (void *)GetModuleHandleA("MicrosoftAccount.TokenProvider.Core.dll"), (void *)GetModuleHandleA("MicrosoftAccountWAMExtension.dll"));
                // a task that took a deferral is finished when it completes it; wait up to 60 s
                if (WaitForSingleObject(g_done, 60000) == WAIT_TIMEOUT) blog("deferral not completed in 60 s");
                Sleep(500);
            } else
                blog("no Run interface found");
        }
    }
    blog("done");
    return 0;
}












