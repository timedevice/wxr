/* wxrpump.inc - the UI thread pump: CoreDispatcher / CoreMessaging bridge. Windows.UI.dll drives its CoreDispatcher
   through combase's private pump family, and CoreMessaging through private user32 calls that tie the thread's
   message queue to an I/O completion port. Win7 has neither; this is a polling emulation: CoMsgWaitInProcessEvents =
   wait on the handles (IoCompletion handles are polled by our WaitForMultipleObjectsEx) + GetQueueStatus(mask).
   Below: the thread that owns the CoreDispatcher / DXamlCore (first to install a message dispatcher). */
static volatile DWORD g_view_tid;
__declspec(dllexport) HRESULT WINAPI CoSetMessageDispatcher(void *a, void *b)
{
    (void)a;
    (void)b;
    if (!g_view_tid) {
        g_view_tid = GetCurrentThreadId();
    }
    slog("[pump] CoSetMessageDispatcher (view tid %lu)", g_view_tid);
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
            HWND z = t_cmzero;
            t_cmzero = NULL;
            if (PostMessageW(z, WM_TIMER, 1, 0)) {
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
