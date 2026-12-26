/* wxrpump.inc - the UI thread pump: CoreDispatcher / CoreMessaging bridge. Windows.UI.dll drives its CoreDispatcher
   through combase's private pump family, and CoreMessaging through private user32 calls that tie the thread's
   message queue to an I/O completion port. Win7 has neither; this is a polling emulation: CoMsgWaitInProcessEvents =
   wait on the handles (IoCompletion handles are polled by our WaitForMultipleObjectsEx) + GetQueueStatus(mask).
   Below: the thread that owns the CoreDispatcher / DXamlCore (first to install a message dispatcher). */
static volatile DWORD g_view_tid;
/* Callbacks that must not re-enter a view thread. PPL and .NET return to a UI thread with IContextCallback and
   IID_ICallbackWithNoReentrancyToApplicationSTA. Windows 10's application STA holds such a call back while its thread
   is inside another COM call or wait; Win7's ole32 does not know the IID and delivers it there. Paint 3D's engine then
   finished loading in the middle of a windows.storage call, ahead of its first frame, and drew with shaders it had not
   unpacked yet. Such a call is posted to a message-only window of the view thread instead: the thread's message loops
   run it, COM's own waits (which take only COM's messages) do not. */
typedef HRESULT(STDMETHODCALLTYPE *PCtxFn)(void *data);
typedef HRESULT(STDMETHODCALLTYPE *PCtxCall)(void *ctx, PCtxFn fn, void *data, REFIID riid, int method, IUnknown *unk);
typedef struct {
    PCtxFn fn;
    void *data;
    HANDLE done;
    HRESULT hr;
} AstaCall;
typedef struct AstaView {
    struct AstaView *next;
    void *ctx; /* the apartment's context object, only compared */
    HWND hwnd;
    HANDLE thread;
} AstaView;
#define WXR_ASTA_CALL (WM_APP + 1)
#define WXR_ASTA_COMMAND (WM_APP + 2)
static SRWLOCK g_asta_lk = SRWLOCK_INIT;
static AstaView *g_asta;
static PCtxCall g_ctx_call; /* ole32's IContextCallback::ContextCallback */
/* posts CoreMessaging's pending zero-delay round (wxr_fix_coremessaging), if there is one */
static BOOL cm_round_now(void)
{
    HWND z = t_cmzero;
    t_cmzero = NULL;
    return z && PostMessageW(z, WM_TIMER, 1, 0);
}
static LRESULT CALLBACK asta_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WXR_ASTA_CALL) {
        AstaCall *c = (AstaCall *)l;
        c->hr = c->fn(c->data);
        SetEvent(c->done); /* c is gone from here on */
        /* XAML's frames wait for that round, and a timer message only comes when nothing is posted: a long row of
           callbacks held them up for seconds (Paint 3D crashed: its engine expects a frame before the results of its
           background work). Posted here, it gets its turn between two callbacks. */
        cm_round_now();
        return 0;
    }
    if (m == WXR_ASTA_COMMAND) {
        MSG command = *(MSG *)l;
        HeapFree(GetProcessHeap(), 0, (void *)l);
        DispatchMessageW(&command);
        return 0;
    }
    if (m == WM_NCDESTROY) {
        AstaView **pp, *v = NULL;
        AcquireSRWLockExclusive(&g_asta_lk);
        for (pp = &g_asta; *pp; pp = &(*pp)->next) {
            if ((*pp)->hwnd == h) {
                v = *pp;
                *pp = v->next;
                break;
            }
        }
        ReleaseSRWLockExclusive(&g_asta_lk);
        if (v) {
            CloseHandle(v->thread);
            HeapFree(GetProcessHeap(), 0, v);
        }
    }
    return DefWindowProcW(h, m, w, l);
}
static HRESULT STDMETHODCALLTYPE asta_ctx_call(void *ctx, PCtxFn fn, void *data, REFIID riid, int method, IUnknown *unk)
{
    static const GUID noreent = {0x0A299774, 0x3E4E, 0xFC42, {0x1D, 0x9D, 0x72, 0xCE, 0xE1, 0x05, 0xCA, 0x57}};
    AstaCall c = {fn, data, NULL, RPC_E_DISCONNECTED};
    HANDLE w[2] = {NULL, NULL};
    BOOL posted = FALSE;
    AstaView *v;
    DWORD i;
    if (fn && riid && IsEqualGUID(riid, &noreent)) {
        AcquireSRWLockShared(&g_asta_lk);
        for (v = g_asta; v && v->ctx != ctx; v = v->next) {
        }
        /* the thread itself calls straight through, as in ole32 */
        if (v && GetWindowThreadProcessId(v->hwnd, NULL) != GetCurrentThreadId() &&
            DuplicateHandle(GetCurrentProcess(), v->thread, GetCurrentProcess(), &w[1], SYNCHRONIZE, FALSE, 0)) {
            c.done = w[0] = CreateEventW(NULL, TRUE, FALSE, NULL);
            posted = c.done && PostMessageW(v->hwnd, WXR_ASTA_CALL, 0, (LPARAM)&c);
        }
        ReleaseSRWLockShared(&g_asta_lk);
    }
    if (posted) {
        /* an STA caller keeps answering COM; the thread handle ends the wait if the view goes away */
        if (FAILED(CoWaitForMultipleHandles(0, INFINITE, 2, w, &i))) {
            WaitForMultipleObjects(2, w, FALSE, INFINITE);
        }
    }
    if (w[0]) {
        CloseHandle(w[0]);
    }
    if (w[1]) {
        CloseHandle(w[1]);
    }
    return posted ? c.hr : g_ctx_call(ctx, fn, data, riid, method, unk);
}
/* COM's wait for an outgoing call takes system commands off the queue, runs the few that switch tasks and drops the
   others. Windows 10's application STA leaves them until the call is over. Paint 3D makes a COM call whenever it is
   activated, which lost the SC_RESTORE that follows a click on its taskbar button. COM asks the thread's message filter
   first: it takes the command and the thread's message loops run it (WXR_ASTA_COMMAND). */
WXR_THREAD_VAR(HWND, t_asta_wnd)
#define t_asta_wnd (*t_asta_wnd_ptr())
static HRESULT STDMETHODCALLTYPE mf_qi(IMessageFilter *f, REFIID riid, void **out)
{
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IMessageFilter)) {
        *out = f;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE mf_ref(IMessageFilter *f)
{
    (void)f;
    return 1;
}
static DWORD STDMETHODCALLTYPE mf_incoming(IMessageFilter *f, DWORD type, HTASK caller, DWORD ticks,
                                           LPINTERFACEINFO info)
{
    (void)f;
    (void)type;
    (void)caller;
    (void)ticks;
    (void)info;
    return SERVERCALL_ISHANDLED;
}
static DWORD STDMETHODCALLTYPE mf_rejected(IMessageFilter *f, HTASK callee, DWORD ticks, DWORD type)
{
    (void)f;
    (void)callee;
    (void)ticks;
    (void)type;
    return (DWORD)-1; /* the call fails, as without a filter */
}
static DWORD STDMETHODCALLTYPE mf_pending(IMessageFilter *f, HTASK callee, DWORD ticks, DWORD type)
{
    MSG m;
    (void)f;
    (void)callee;
    (void)ticks;
    (void)type;
    while (PeekMessageW(&m, NULL, WM_SYSCOMMAND, WM_SYSCOMMAND, PM_REMOVE | PM_NOYIELD)) {
        MSG *kept = (MSG *)HeapAlloc(GetProcessHeap(), 0, sizeof *kept);
        if (kept) {
            *kept = m;
            if (!PostMessageW(t_asta_wnd, WXR_ASTA_COMMAND, 0, (LPARAM)kept)) {
                HeapFree(GetProcessHeap(), 0, kept);
            }
        }
    }
    return PENDINGMSG_WAITDEFPROCESS; /* the rest as without a filter */
}
static void asta_keep_commands(HWND h)
{
    static IMessageFilterVtbl vt = {mf_qi, mf_ref, mf_ref, mf_incoming, mf_rejected, mf_pending};
    static IMessageFilter filter = {&vt};
    IMessageFilter *previous = NULL;
    HRESULT hr;
    t_asta_wnd = h;
    hr = CoRegisterMessageFilter(&filter, &previous);
    if (SUCCEEDED(hr) && previous && previous != &filter) { /* the app's own stays */
        CoRegisterMessageFilter(previous, NULL);
        previous->lpVtbl->Release(previous);
    } else if (FAILED(hr)) {
        slog("[pump] CoRegisterMessageFilter -> 0x%08lx", (unsigned long)hr);
    }
}
/* on the view thread, once its apartment exists */
static void asta_register(void)
{
    /* IID_IContextCallback */
    static const GUID icc = {0x000001DA, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    HMODULE in = NULL, fn = NULL;
    WCHAR path[MAX_PATH];
    IUnknown *ctx = NULL;
    WNDCLASSW wc;
    AstaView *v;
    void **vt;
    DWORD old;
    HRESULT hr = CoGetObjectContext(&icc, (void **)&ctx);
    if (FAILED(hr) || !ctx) {
        slog("[pump] no context object for view tid %lu: 0x%08lx", GetCurrentThreadId(), (unsigned long)hr);
        return;
    }
    ctx->lpVtbl->Release(ctx);
    AcquireSRWLockShared(&g_asta_lk);
    for (v = g_asta; v && v->ctx != (void *)ctx; v = v->next) {
    }
    ReleaseSRWLockShared(&g_asta_lk);
    if (v) {
        return;
    }
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = asta_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"WxrAstaCalls";
    RegisterClassW(&wc);
    v = (AstaView *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *v);
    if (!v) {
        return;
    }
    v->ctx = ctx;
    v->thread = OpenThread(SYNCHRONIZE, FALSE, GetCurrentThreadId());
    v->hwnd = v->thread ? CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL)
                        : NULL;
    if (!v->hwnd) {
        if (v->thread) {
            CloseHandle(v->thread);
        }
        HeapFree(GetProcessHeap(), 0, v);
        return;
    }
    asta_keep_commands(v->hwnd);
    AcquireSRWLockExclusive(&g_asta_lk);
    v->next = g_asta;
    g_asta = v;
    /* one table in ole32 for every context object. The module is taken from the addresses: the image's ole32 can be
       loaded under the same name. */
    vt = WXR_VTBL(ctx);
    if (!g_ctx_call &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)vt, &in) &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)vt[3], &fn) &&
        in == fn && GetModuleFileNameW(in, path, MAX_PATH) > 10 &&
        !lstrcmpiW(path + lstrlenW(path) - 10, L"\\ole32.dll") &&
        VirtualProtect(&vt[3], sizeof vt[3], PAGE_READWRITE, &old)) {
        g_ctx_call = (PCtxCall)vt[3];
        InterlockedExchangePointer(&vt[3], (void *)asta_ctx_call);
        VirtualProtect(&vt[3], sizeof vt[3], old, &old);
    }
    ReleaseSRWLockExclusive(&g_asta_lk);
    slog("[pump] view tid %lu: callbacks without re-entrancy %s", GetCurrentThreadId(),
         g_ctx_call ? "wait for its message loop" : "not handled (unknown context object)");
}
__declspec(dllexport) HRESULT WINAPI CoSetMessageDispatcher(void *a, void *b)
{
    (void)a;
    (void)b;
    if (!g_view_tid) {
        g_view_tid = GetCurrentThreadId();
    }
    slog("[pump] CoSetMessageDispatcher (view tid %lu)", g_view_tid);
    asta_register();
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI CoBeginProcessEvents(void *ctx)
{
    if (ctx) {
        memset(ctx, 0, 16);
    }
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI CoEndProcessEvents(void *ctx)
{
    (void)ctx;
    return S_OK;
}
__declspec(dllexport) HRESULT WINAPI CoHandlePriorityEventsFromMessagePump(void)
{
    return S_OK;
}
static int cm_poll(void);
/* Win7's GetQueueStatus resets the "new since last call" bits of whatever it reports; Win10's *Readonly variants do
   not, and CoMsgWait (without MWMO_INPUTAVAILABLE) wakes only on those bits, so a read-only peek made the pump sleep
   with a message still queued. Every GetQueueStatus done on the caller's behalf records the new bits here; the wait
   consumes them. */
WXR_THREAD_VAR(HANDLE, t_cmiocp)
WXR_THREAD_VAR(HWND, t_cmhwnd)
WXR_THREAD_VAR(void *, t_cmpend)
#define t_cmiocp (*t_cmiocp_ptr())
#define t_cmhwnd (*t_cmhwnd_ptr())
#define t_cmpend (*t_cmpend_ptr())
/* CoreMessaging user integration, see cm_poll. A call for the view thread, made from its dispatcher wait (where
   Win10 delivers the activation call of an ASTA). Not an APC: .NET's waits are all alertable, and Activate
   re-entered the Store inside its App constructor and deadlocked. */
typedef void (*ViewCall)(ULONG_PTR);
static void *volatile g_view_call;
static volatile ULONG_PTR g_view_call_arg;
static void view_call_poll(void)
{
    if (g_view_call && GetCurrentThreadId() == g_view_tid) {
        ViewCall f = (ViewCall)InterlockedExchangePointer((void *volatile *)&g_view_call, NULL);
        if (f) {
            f(g_view_call_arg);
        }
    }
}
/* the queue state for CoreMessaging: GetQueueStatus is what is in the queue now (HIWORD); a peek cannot make the
   wait in CoMsgWaitInProcessEvents miss anything */
static DWORD qs_peek(DWORD mask)
{
    return GetQueueStatus(mask);
}
/* Pacing of the zero-delay dispatch timer (wxr_fix_coremessaging). On Win7 CoreMessaging asks for another round after
   every round, also when it has nothing to do: posting each one at once kept an idle app at a full core (about 45000
   rounds a second, 20 us each). Each round started by our post is timed, from the CoMsgWait return to the next call.
   One that costs up to 4 times the thread's cheapest recent round did nothing (+1 to a score capped at 64), a dearer
   one did work (-12). From 48 up the timer is left to Win7 (10-16 ms, as before the fast path). New work sets the
   score to 0: input, a CoreMessaging completion packet, or one of the caller's handles. Win7's own WM_TIMER rounds
   are not scored: most of them cost more than a posted one, also when idle. Measured on Calculator: idle goes from a
   full core to none; a mode switch (30-300 us rounds) keeps the fast path and takes 0.5-1 s. */
typedef struct {
    LONGLONG ret;         /* QPC at the last return for a round we posted, else 0 */
    LONGLONG floor, wmin; /* cheapest round: in use, and seen in the current second */
    DWORD wstart;
    int idle;   /* the score: 0 (busy) .. 64 (idle) */
    int posted; /* this call posted the timer */
    LONGLONG frame, commit; /* QPC since which a frame has waited (WxrFrameYield), else 0; of the last commit */
} CmPace;
WXR_THREAD_VAR(CmPace, t_cmpace)
static void cm_pace_enter(CmPace *p)
{
    LARGE_INTEGER q;
    LONGLONG d;
    DWORD now;
    if (!p->ret) {
        return;
    }
    QueryPerformanceCounter(&q);
    d = q.QuadPart - p->ret;
    p->ret = 0;
    if (!p->wmin || d < p->wmin) {
        p->wmin = d;
    }
    if (!p->floor || d < p->floor) {
        p->floor = d;
    }
    now = GetTickCount();
    if (now - p->wstart >= 1000) {
        p->floor = p->wmin;
        p->wmin = 0;
        p->wstart = now;
    }
    if (d <= 4 * p->floor) {
        p->idle += p->idle < 64;
    } else {
        p->idle = p->idle > 12 ? p->idle - 12 : 0;
    }
}
static DWORD cm_wait(CmPace *p, DWORD n, const HANDLE *h, DWORD ms, DWORD mask, DWORD flags);
/* dcomp.dll, before it draws a frame on this thread: TRUE = CoreMessaging has work queued, which was posted; the frame
   comes after it. XAML does one thing in several dispatches with a commit between them (a dialog's dimming layer: its
   exit transition is taken off, then the Unloaded handler closes it). On Windows 10 they all run before the next
   frame. Here frames are drawn on this thread and the next one is due when one is done, so the message loop took frame
   after frame and never came to CoMsgWait: the states in between were seen (the dimming came back for up to 160 ms). A
   frame waits until FRAME_YIELD_MS after it was due or after the last commit, FRAME_YIELD_MAX_MS in all, and not for
   rounds that do nothing (CmPace). Without a commit in the last FRAME_COMMIT_MS nothing is under way: a running
   animation alone does not wait. */
#define FRAME_YIELD_MS 8
#define FRAME_YIELD_MAX_MS 60
#define FRAME_COMMIT_MS 100
__declspec(dllexport) BOOL WINAPI WxrFrameYield(void)
{
    CmPace *p = t_cmpace_ptr();
    LARGE_INTEGER q, f;
    LONGLONG ms;
    BOOL work;
    cm_pace_enter(p);
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    ms = f.QuadPart / 1000;
    if (!p->frame) {
        p->frame = q.QuadPart;
    }
    if (p->commit && q.QuadPart - p->commit < FRAME_COMMIT_MS * ms &&
        q.QuadPart - (p->commit > p->frame ? p->commit : p->frame) < FRAME_YIELD_MS * ms &&
        q.QuadPart - p->frame < FRAME_YIELD_MAX_MS * ms) {
        work = cm_poll();
        if (work) {
            p->idle = 0;
        }
        if (t_cmzero && p->idle < 48 && cm_round_now()) {
            p->ret = q.QuadPart;
            work = TRUE;
        }
        if (work) {
            return TRUE;
        }
    }
    p->frame = 0;
    return FALSE;
}
/* dcomp.dll: the app committed, so more of its work may follow: a score that says idle is taken back some */
__declspec(dllexport) void WINAPI WxrFrameCommitted(void)
{
    CmPace *p = t_cmpace_ptr();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    p->commit = q.QuadPart;
    if (p->idle > 40) {
        p->idle = 40;
    }
}
__declspec(dllexport) DWORD WINAPI CoMsgWaitInProcessEvents(void *ctx, DWORD n, const HANDLE *h, DWORD ms, DWORD mask,
                                                            DWORD flags)
{
    CmPace *p = t_cmpace_ptr();
    LARGE_INTEGER q;
    DWORD r;
    (void)ctx;
    cm_pace_enter(p);
    p->posted = 0;
    r = cm_wait(p, n, h, ms, mask, flags);
    if (p->posted) {
        QueryPerformanceCounter(&q);
        p->ret = q.QuadPart;
    }
    return r;
}
static DWORD cm_wait(CmPace *p, DWORD n, const HANDLE *h, DWORD ms, DWORD mask, DWORD flags)
{
    DWORD t0 = GetTickCount(), r;
    {
        static volatile LONG nlog;
        if (InterlockedIncrement(&nlog) <= 6) {
            slog("[pump] CoMsgWait args: tid %lu n=%lu ms=%lu mask=%lx flags=%lx", GetCurrentThreadId(), n, ms, mask,
                 flags);
        }
    }
    mask &= QS_ALLINPUT;
    /* Win8 added QS_TOUCH/QS_POINTER; Win7 rejects unknown bits (returns 0) */
    if (!mask) {
        mask = QS_ALLINPUT;
    }
    for (;;) {
        DWORD el, slice;
        view_call_poll();
        wxr_listener_poll();
        /* CoreMessaging port packets -> 0x60/1 posted to its adapter window, seen below as input */
        if (cm_poll()) {
            p->idle = 0;
        }
        {
            DWORD qs = qs_peek(mask);
            static volatile LONG nret;
            if (((flags & 4) ? (DWORD)(qs | (qs >> 16)) : (DWORD)HIWORD(qs)) & mask) {
                if (InterlockedIncrement(&nret) <= 30) {
                    slog("[pump] CoMsgWait tid %lu: input qs=%08lx -> return %lu", GetCurrentThreadId(), qs, n);
                }
                if (HIWORD(qs) & QS_INPUT) {
                    p->idle = 0;
                }
                return WAIT_OBJECT_0 + n;
            }
        }
        /* see wxr_fix_coremessaging and CmPace */
        if (t_cmzero && p->idle < 48 &&
            !(LOWORD(GetQueueStatus(QS_ALLINPUT)) & (QS_INPUT | QS_POSTMESSAGE | QS_SENDMESSAGE | QS_PAINT))) {
            if (cm_round_now()) {
                p->posted = 1;
                continue;
            }
        }
        el = GetTickCount() - t0;
        if (ms != INFINITE && el >= ms) {
            return WAIT_TIMEOUT;
        }
        /* the slice only bounds how late a packet the queue is not told about is seen (cm_poll); messages end the wait
           at once. Idle (CmPace): Win7's default tick. */
        slice = p->idle >= 48 ? 15 : 2;
        if (ms != INFINITE && ms - el < slice) {
            slice = ms - el;
        }
        r = wxr_wait_or_message(n, h, slice, mask);
        if (r == n || r == WAIT_TIMEOUT || (!n && r == WAIT_IO_COMPLETION)) {
            continue;
        }
        if (r < WAIT_OBJECT_0 + n) {
            p->idle = 0;
        }
        return r;
    }
}
__declspec(dllexport) DWORD WINAPI NtUserGetQueueStatusReadonly(DWORD mask)
{
    return qs_peek(mask & QS_ALLINPUT);
}
__declspec(dllexport) DWORD WINAPI GetQueueStatusForCoreMessaging(DWORD mask)
{
    return qs_peek(mask & QS_ALLINPUT);
}
__declspec(dllexport) DWORD WINAPI GetQueueStatusReadonlyForCoreMessaging(DWORD mask)
{
    return qs_peek(mask & QS_ALLINPUT);
}
/* CoreMessaging in user-integrated mode never waits on its port: it associates its timers' and waits' completions
   with the port InitThreadCoreMessagingIocp returns and relies on win32k to wake the thread's message wait. Here
   CoMsgWait polls the port; a real packet (KeyContext = CoreMessaging's wait record, ApcContext bit 31 = the queue's
   own notification) is kept, 0x60/1 is posted to the adapter window (as UserAdapter::AsyncPostMessage does to run
   DoWork) and input is reported. Drain hands the records to CoreMessaging on the list at TEB+0x9e8 -> +8 (next at
   +0). */

/* a completion cm_poll already took from this thread's port */
static int cm_unlink_pending(HANDLE iocp, void *key)
{
    void **pp;
    if (!t_cmiocp || t_cmiocp != iocp) {
        return 0;
    }
    for (pp = &t_cmpend; *pp; pp = (void **)*pp) {
        if (*pp == key) {
            *pp = *(void **)key;
            return 1;
        }
    }
    return 0;
}
static int cm_poll(void)
{
    DWORD n;
    ULONG_PTR key;
    OVERLAPPED *ov;
    int got = 0;
    if (!t_cmiocp) {
        return 0;
    }
    while (GetQueuedCompletionStatus(t_cmiocp, &n, &key, &ov, 0) || ov) {
        if ((ULONG_PTR)ov & 0x80000000u || !key) { /* the queue's own notification */
            static volatile LONG nn;
            LONG c = InterlockedIncrement(&nn);
            if (c <= 12 || !(c % 500)) {
                slog("[pump] CoreMessaging notification packet #%ld: n=%lu key=%p ov=%p", c, n, (void *)key,
                     (void *)ov);
            }
            continue;
        }
        /* a record completed again before the drain: linking it twice would point it at itself and drop the rest */
        {
            void *p;
            int dup = 0;
            for (p = t_cmpend; p; p = *(void **)p) {
                if (p == (void *)key) {
                    dup = 1;
                    break;
                }
            }
            if (dup) {
                static volatile LONG nd;
                if (InterlockedIncrement(&nd) <= 20) {
                    slog("[pump] CoreMessaging record %p completed twice before drain (kept once)", (void *)key);
                }
                got = 1;
                continue;
            }
        }

        *(void **)key = t_cmpend;
        t_cmpend = (void *)key;
        got = 1;
    }
    if (got && t_cmhwnd) {
        PostMessageW(t_cmhwnd, 0x60, 1, 0);
    }
    return got;
}
__declspec(dllexport) HANDLE WINAPI InitThreadCoreMessagingIocp(HWND hwnd)
{
    if (!t_cmiocp) {
        t_cmiocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
    }
    {
        LONG i, n = g_ncmports;
        for (i = 0; i < n && i < 16; i++) {
            if (g_cmports[i].iocp == t_cmiocp) {
                break;
            }
        }
        if (i < 16) {
            g_cmports[i].hwnd = hwnd;
            g_cmports[i].iocp = t_cmiocp;
            if (i == n) {
                InterlockedIncrement(&g_ncmports);
            }
        }
    }
    t_cmhwnd = hwnd;
    slog("[pump] InitThreadCoreMessagingIocp(%p) -> %p", (void *)hwnd, (void *)t_cmiocp);
    return t_cmiocp;
}
__declspec(dllexport) DWORD WINAPI DrainThreadCoreMessagingCompletions(void)
{
    void **shared = *(void ***)((BYTE *)NtCurrentTeb() + 0x9e8), *r;
    cm_poll();
    /* was: dropped (t_cmpend = NULL) */
    if (!shared) {
        if (t_cmpend) {
            static volatile LONG nd;
            if (InterlockedIncrement(&nd) <= 40) {
                slog("[pump] Drain: no shared list at TEB+0x9e8, %s", "pending records KEPT for the next drain");
            }
        }
        return 1;
    }
    while ((r = t_cmpend)) {
        t_cmpend = *(void **)r;
        *(void **)r = shared[1];
        shared[1] = r;
    }
    return 1; /* 0 is CoreMessaging's E_FAIL fail-fast (DrainIoCompletionPort) */
}
/* NtUserScheduleDispatchNotification (user32 #2582): CoreMessaging acts on the answer itself - 1:
   SendMessageCallbackW(hwnd, 0x60, 7) (input priority, async across threads), 2: SetTimer(hwnd, 1, 0) (DoWork after
   pending input), 0: failure; win32k posts nothing. Same thread -> 2 (the request comes from YieldToUser); another
   thread -> 1, since SetTimer on another thread's window fails. Nothing is posted: CoreMessaging yields while a
   message is posted, so a post here made every DoWork yield and ask again. */
__declspec(dllexport) DWORD WINAPI ScheduleDispatchNotification(void *a, DWORD b)
{
    static volatile LONG nl;
    LONG c = InterlockedIncrement(&nl);
    DWORD r = a && GetWindowThreadProcessId((HWND)a, NULL) != GetCurrentThreadId() ? 1 : 2;
    if (c <= 5 || !(c % 1000)) {
        slog("[pump] ScheduleDispatchNotification(%p, %lu) #%ld from tid %lu (view %lu) -> %lu", a, b, c,
             GetCurrentThreadId(), g_view_tid, r);
    }
    return r;
}
__declspec(dllexport) DWORD WINAPI HasDeferredInputForCoreDispatcher(void)
{
    return 0;
}
__declspec(dllexport) HRESULT WINAPI RoCreateNonAgilePropertySet(void **out)
{
    void *hs = NULL;
    WCHAR *name = L"Windows.Foundation.Collections.PropertySet";
    typedef HRESULT(WINAPI * PCr)(const WCHAR *, UINT32, void **);
    PCr cr;
    HRESULT hr;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    cr = (PCr)GetProcAddress(LoadLibraryA("combase.dll"), "WindowsCreateString");
    if (!cr) {
        cr = (PCr)GetProcAddress(LoadLibraryA("kxcom.dll"), "WindowsCreateString");
    }
    if (!cr) {
        return E_NOTIMPL;
    }
    hr = cr(name, (UINT32)wcslen(name), &hs);
    if (FAILED(hr)) {
        return hr;
    }
    hr = RoActivateInstance(hs, out);
    slog("[impl] RoCreateNonAgilePropertySet -> 0x%08lX", (unsigned long)hr);
    return hr;
}
