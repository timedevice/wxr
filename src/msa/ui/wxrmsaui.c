/* wxrmsaui.exe - WXR's Microsoft account sign-in window.
   On Windows 10 the account provider's sign-in window is CloudExperienceHost's App (Microsoft.Windows.CloudExperienceHost,
   a web app: default.html, WinJS, <x-ms-webview> = EdgeHTML, run by wwahost). WXR does not run EdgeHTML: this is that app's
   part for the Microsoft account flow (js\tokenProviderManager.js and js\msaUIHandler.js), written natively, with
   WebView2 (the Chromium based runtime, a prerequisite) as the web control:
     - the modal launch (wxrmodal.inc, the broker) starts it for CloudExperienceHost!App with the caller's
       WebAccountProviderActivatedEventArgs (WxrGetActivationObject, the layer);
     - it makes the provider's real MicrosoftAccount.TokenProvider.Core.TokenBrokerOperation with the operation and three
       delegates (LoadUrlInWebView, ShowErrorUX, StopListeningForVerificationCode), and a TokenProviderExecutor for it:
       Execute() runs the provider's flow, which hands the page to load to LoadUrlInWebView;
     - the page (login.live.com) talks to its host with CloudExperienceHost's bridge protocol (js\bridge.js): JSON
       {type: invoke|event|callback, value: {name, args, context}} out through window.external.notify (here
       chrome.webview.postMessage), in through the page's CloudExperienceHost.Bridge.dispatchMessage function. The calls it
       may make are the ones data\prod\uriRules.json allows it; the ones that matter for the sign-in are answered here, the
       others are logged (wxrmsaui.log, next to this exe) and answered with an error;
     - the page ends the flow with saveAuthStateAndCompleteWebFlow (the account's tokens): handed to the executor
       (ResumeAuthentication / FailAuthentication), which reports the result to the token broker.
   The WinRT objects are called through their vtables (the interfaces are in the winmds: tools\winmd.py). */
#define COBJMACROS
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601 /* TaskDialogIndirect */
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <wincrypt.h>
#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "WebView2.h"

/* ------------------------------------------------------------------ log */
static char g_dir[MAX_PATH], g_logpath[MAX_PATH];
#ifdef WXR_RETAIL /* retail build: no log */
#define wlog(...) ((void)0)
#else
/* cuts the query string and fragment off every address in s: ids, state and account names travel there */
static void strip_queries(char *s)
{
    char *r = s, *w = s;
    int url = 0, cut = 0;
    for (; *r; r++) {
        if (!url && !_strnicmp(r, "http", 4)) {
            url = 1;
        } else if (url && (strchr(" \"'<>", *r) || (unsigned char)*r < 0x20)) {
            url = cut = 0;
        }
        if (url && (*r == '?' || *r == '#')) {
            cut = 1;
        }
        if (!cut) {
            *w++ = *r;
        }
    }
    *w = 0;
}
static void wlog(const char *fmt, ...)
{
    char b[2400];
    va_list ap;
    int n = snprintf(b, sizeof b, "[msaui %lu %lu] ", GetCurrentProcessId(), GetTickCount());
    FILE *f;
    va_start(ap, fmt);
    vsnprintf(b + n, sizeof b - n, fmt, ap);
    va_end(ap);
    strip_queries(b);
    OutputDebugStringA(b);
    if ((f = fopen(g_logpath, "ab"))) {
        fputs(b, f);
        fputc('\n', f);
        fclose(f);
    }
}
#endif

/* ------------------------------------------------------------------ WinRT plumbing */
typedef HRESULT(WINAPI *PHsCreate)(const WCHAR *, UINT32, void **);
typedef HRESULT(WINAPI *PHsDelete)(void *);
typedef const WCHAR *(WINAPI *PHsRaw)(void *, UINT32 *);
typedef HRESULT(WINAPI *PRoGetAF)(void *, const GUID *, void **);
typedef HRESULT(WINAPI *PRoInit)(int);
static PHsCreate pHsCreate;
static PHsDelete pHsDelete;
static PHsRaw pHsRaw;
static PRoGetAF pRoGetAF;
#define VT(o) (*(void ***)(o))
#define CALL(o, slot, T) ((T)VT(o)[slot])
typedef HRESULT(__stdcall *F0)(void *);
typedef HRESULT(__stdcall *F1)(void *, void *);
typedef HRESULT(__stdcall *F2)(void *, void *, void *);
typedef HRESULT(__stdcall *F3)(void *, void *, void *, void *);

static const GUID IID_IActFactory = {0x00000035, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID IID_IAgile = {0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}};
static const GUID IID_IInsp = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
static const GUID IID_ActArgsWebAcct = {0x72B71774, 0x98EA, 0x4CCF, {0x97, 0x52, 0x46, 0xD9, 0x05, 0x10, 0x04, 0xF1}};
static const GUID IID_TboFactory = {0xD6814F06, 0xF757, 0x36A6, {0xBA, 0xEA, 0x17, 0x08, 0x3D, 0xE7, 0xF4, 0x8F}};
static const GUID IID_ExecFactory = {0x7D635EE6, 0xF532, 0x3CEA, {0x95, 0x69, 0xBD, 0x6D, 0x35, 0x9B, 0x86, 0x53}};
static const GUID IID_WfrData = {0x50731587, 0x8EC5, 0x3678, {0xBC, 0xD4, 0xB0, 0x75, 0xCC, 0xC2, 0x3B, 0x67}};
static const GUID IID_CryptBufStatics = {0x320B7E22, 0x3CB0, 0x4CDF, {0x86, 0x63, 0x1D, 0x28, 0x91, 0x00, 0x65, 0xEB}};
static const GUID IID_DlgLoadUrl = {0x7BEB27A2, 0x53BD, 0x32C3, {0xB8, 0x6C, 0x1A, 0xFB, 0x4E, 0xED, 0x35, 0xBE}};
static const GUID IID_DlgShowError = {0x18669800, 0x49B5, 0x3DD3, {0xB6, 0xB2, 0xB9, 0xC1, 0xB9, 0x47, 0x61, 0xC1}};
static const GUID IID_DlgStopListen = {0x1823418C, 0x35FC, 0x36F2, {0x89, 0xE8, 0xCB, 0x00, 0x7F, 0x74, 0x77, 0x87}};
static const GUID IID_IterableKV = {0xFE2F3D47, 0x5D47, 0x5499, {0x83, 0x74, 0x43, 0x0C, 0x7C, 0xDA, 0x02, 0x04}};
static const GUID IID_PropValue = {0x4BD682DD, 0x7554, 0x40E9, {0x9A, 0x9B, 0x82, 0x65, 0x4E, 0xDE, 0x6E, 0x62}};

static void *hs_new(const WCHAR *w)
{
    void *h = NULL;
    if (pHsCreate) {
        pHsCreate(w ? w : L"", (UINT32)lstrlenW(w ? w : L""), &h);
    }
    return h;
}
static void hs_free(void *h)
{
    if (h && pHsDelete) {
        pHsDelete(h);
    }
}
static void *hs_utf8(const char *s)
{
    WCHAR *w;
    void *h;
    int n = MultiByteToWideChar(CP_UTF8, 0, s ? s : "", -1, NULL, 0);
    if (!(w = (WCHAR *)malloc(n * sizeof(WCHAR)))) {
        return NULL;
    }
    MultiByteToWideChar(CP_UTF8, 0, s ? s : "", -1, w, n);
    h = hs_new(w);
    free(w);
    return h;
}
/* an HSTRING as malloc'd UTF-8 */
static char *hs_to_utf8(void *h)
{
    UINT32 n = 0;
    const WCHAR *w = h && pHsRaw ? pHsRaw(h, &n) : L"";
    int m = WideCharToMultiByte(CP_UTF8, 0, w ? w : L"", n, NULL, 0, NULL, NULL);
    char *s = (char *)malloc(m + 1);
    if (s) {
        WideCharToMultiByte(CP_UTF8, 0, w ? w : L"", n, s, m, NULL, NULL);
        s[m] = 0;
    }
    return s;
}
static HRESULT get_factory(const WCHAR *cls, const GUID *iid, void **out)
{
    void *h = hs_new(cls);
    HRESULT hr = pRoGetAF ? pRoGetAF(h, iid, out) : E_NOTIMPL;
    hs_free(h);
    if (FAILED(hr)) {
        char c[200];
        WideCharToMultiByte(CP_UTF8, 0, cls, -1, c, sizeof c, NULL, NULL);
        wlog("RoGetActivationFactory(%s) 0x%08lX", c, (unsigned long)hr);
    }
    return hr;
}
static void *activate(const WCHAR *cls, const GUID *iid)
{
    void *f = NULL, *i = NULL, *q = NULL;
    if (FAILED(get_factory(cls, &IID_IActFactory, &f)) || !f) {
        return NULL;
    }
    if (SUCCEEDED(CALL(f, 6, F1)(f, &i)) && i) {
        IUnknown_QueryInterface((IUnknown *)i, iid, &q);
        IUnknown_Release((IUnknown *)i);
    }
    IUnknown_Release((IUnknown *)f);
    return q;
}
static void rel(void *o)
{
    if (o) {
        IUnknown_Release((IUnknown *)o);
    }
}

/* ------------------------------------------------------------------ JSON */
typedef struct J {
    int t; /* 0 null, 1 bool, 2 number, 3 string, 4 array, 5 object */
    char *s;
    int b;
    int n;
    struct J **v;
    char **k;
} J;
static void jfree(J *j)
{
    int i;
    if (!j) {
        return;
    }
    for (i = 0; i < j->n; i++) {
        jfree(j->v[i]);
        if (j->k) {
            free(j->k[i]);
        }
    }
    free(j->v);
    free(j->k);
    free(j->s);
    free(j);
}
static void jws(const char **p)
{
    while (**p == ' ' || **p == '\t' || **p == '\r' || **p == '\n') {
        (*p)++;
    }
}
static void put8(char *o, int *n, unsigned c)
{
    if (c < 0x80) {
        o[(*n)++] = (char)c;
    } else if (c < 0x800) {
        o[(*n)++] = (char)(0xC0 | (c >> 6));
        o[(*n)++] = (char)(0x80 | (c & 63));
    } else if (c < 0x10000) {
        o[(*n)++] = (char)(0xE0 | (c >> 12));
        o[(*n)++] = (char)(0x80 | ((c >> 6) & 63));
        o[(*n)++] = (char)(0x80 | (c & 63));
    } else {
        o[(*n)++] = (char)(0xF0 | (c >> 18));
        o[(*n)++] = (char)(0x80 | ((c >> 12) & 63));
        o[(*n)++] = (char)(0x80 | ((c >> 6) & 63));
        o[(*n)++] = (char)(0x80 | (c & 63));
    }
}
static char *jstring(const char **p)
{
    const char *s = *p + 1;
    char *o = (char *)malloc(strlen(s) + 8);
    int n = 0;
    while (*s && *s != '"') {
        if (*s == '\\') {
            s++;
            switch (*s) {
            case 'n': o[n++] = '\n'; break;
            case 'r': o[n++] = '\r'; break;
            case 't': o[n++] = '\t'; break;
            case 'b': o[n++] = '\b'; break;
            case 'f': o[n++] = '\f'; break;
            case 'u': {
                unsigned c = 0, d = 0;
                sscanf(s + 1, "%4x", &c);
                s += 4;
                if (c >= 0xD800 && c < 0xDC00 && s[1] == '\\' && s[2] == 'u') {
                    sscanf(s + 3, "%4x", &d);
                    c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
                    s += 6;
                }
                put8(o, &n, c);
                break;
            }
            default: o[n++] = *s; break;
            }
            s++;
        } else {
            o[n++] = *s++;
        }
    }
    o[n] = 0;
    *p = *s ? s + 1 : s;
    return o;
}
static J *jparse(const char **p)
{
    J *j = (J *)calloc(1, sizeof *j);
    jws(p);
    if (**p == '"') {
        j->t = 3;
        j->s = jstring(p);
    } else if (**p == '[' || **p == '{') {
        int obj = **p == '{', cap = 0;
        (*p)++;
        j->t = obj ? 5 : 4;
        for (;;) {
            char *key = NULL;
            J *e;
            jws(p);
            if (**p == ']' || **p == '}' || !**p) {
                (*p) += **p ? 1 : 0;
                break;
            }
            if (**p == ',') {
                (*p)++;
                continue;
            }
            if (obj) {
                if (**p != '"') {
                    break;
                }
                key = jstring(p);
                jws(p);
                if (**p == ':') {
                    (*p)++;
                }
            }
            e = jparse(p);
            if (j->n == cap) {
                cap = cap ? cap * 2 : 8;
                j->v = (J **)realloc(j->v, cap * sizeof(J *));
                j->k = (char **)realloc(j->k, cap * sizeof(char *));
            }
            j->v[j->n] = e;
            j->k[j->n++] = key;
        }
    } else if (!strncmp(*p, "true", 4)) {
        j->t = 1;
        j->b = 1;
        *p += 4;
    } else if (!strncmp(*p, "false", 5)) {
        j->t = 1;
        *p += 5;
    } else if (!strncmp(*p, "null", 4)) {
        *p += 4;
    } else {
        const char *s = *p;
        j->t = 2;
        while (**p && strchr("+-.0123456789eE", **p)) {
            (*p)++;
        }
        j->s = (char *)malloc(*p - s + 1);
        memcpy(j->s, s, *p - s);
        j->s[*p - s] = 0;
        if (*p == s) {
            (*p)++; /* garbage: skip it */
        }
    }
    return j;
}
static J *jget(J *o, const char *key)
{
    int i;
    if (o && o->t == 5) {
        for (i = 0; i < o->n; i++) {
            if (o->k[i] && !strcmp(o->k[i], key)) {
                return o->v[i];
            }
        }
    }
    return NULL;
}
static const char *jstr(J *j)
{
    return j && (j->t == 3 || j->t == 2) && j->s ? j->s : "";
}
static J *jarg(J *args, int i)
{
    return args && args->t == 4 && i < args->n ? args->v[i] : NULL;
}
/* a JSON string literal of UTF-8 text into out; returns the new end */
static int jquote(char *out, int cap, const char *s)
{
    int n = 0;
    out[n++] = '"';
    for (; *s && n < cap - 8; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            out[n++] = '\\';
            out[n++] = (char)c;
        } else if (c == '\n') {
            out[n++] = '\\';
            out[n++] = 'n';
        } else if (c == '\r') {
            out[n++] = '\\';
            out[n++] = 'r';
        } else if (c == '\t') {
            out[n++] = '\\';
            out[n++] = 't';
        } else if (c < 0x20) {
            n += sprintf(out + n, "\\u%04x", c);
        } else {
            out[n++] = (char)c;
        }
    }
    out[n++] = '"';
    out[n] = 0;
    return n;
}

/* ------------------------------------------------------------------ "add a new account" request
   On Windows 10 the token broker shows the account chooser (AccountsControl) for a token request that names no account, and
   the provider is asked again for the account the user picked, or with WebAccountSelectionOptions.New when the user chose to
   add one. Asked straight (what the broker does here: no chooser yet) the provider takes the request for one for the default
   sign-in account, finds none (ERROR_NO_SUCH_USER) and ends. So the request the provider gets for an add-account is this
   one: the broker's operation, forwarded, with the provider request's selection options answering New. */
static const GUID IID_OpBase = {0x6D5D2426, 0x10B1, 0x419A, {0xA4, 0x4E, 0xF9, 0xC5, 0x16, 0x15, 0x74, 0xE6}};
static const GUID IID_OpTok = {0x95C613BE, 0x2034, 0x4C38, {0x94, 0x34, 0xD2, 0x6C, 0x14, 0xB2, 0xB4, 0xB2}};
static const GUID IID_OpRep = {0xBBA4ACBB, 0x993B, 0x4D57, {0xBB, 0xE4, 0x14, 0x21, 0xE3, 0x66, 0x8B, 0x4C}};
static const GUID IID_ProvReq = {0x1E18778B, 0x8805, 0x454B, {0x9F, 0x11, 0x46, 0x8D, 0x2A, 0xF1, 0x09, 0x5A}};
typedef struct {
    const void *const *vt_op, *const *vt_tok, *const *vt_rep; /* the three interfaces of the operation */
    const void *const *vt_req;                                /* the provider request */
    LONG ref;
    void *iop, *tok, *rep, *req; /* the broker's objects */
    void *wreq;                  /* req's own provider-request interface */
} OpWrap;
static HRESULT __stdcall ow_qi(OpWrap *w, int which, const GUID *iid, void **out)
{
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IInsp)) {
        *out = which == 0 ? (void *)&w->vt_op : which == 1 ? (void *)&w->vt_tok : which == 2 ? (void *)&w->vt_rep : (void *)&w->vt_req;
    } else if (which < 3 && IsEqualGUID(iid, &IID_OpBase)) {
        *out = &w->vt_op;
    } else if (which < 3 && IsEqualGUID(iid, &IID_OpTok)) {
        *out = &w->vt_tok;
    } else if (which < 3 && IsEqualGUID(iid, &IID_OpRep)) {
        *out = &w->vt_rep;
    } else if (which == 3 && IsEqualGUID(iid, &IID_ProvReq)) {
        *out = &w->vt_req;
    } else {
        /* any other interface is the broker's own (the ones this wrapper does not change) */
        return IUnknown_QueryInterface((IUnknown *)(which == 3 ? w->req : w->iop), iid, out);
    }
    InterlockedIncrement(&w->ref);
    return S_OK;
}
#define OW_BASE(w, field) ((OpWrap *)((char *)(w) - offsetof(OpWrap, field)))
static HRESULT __stdcall ow0_qi(void *t, const GUID *i, void **o) { return ow_qi(OW_BASE(t, vt_op), 0, i, o); }
static HRESULT __stdcall ow1_qi(void *t, const GUID *i, void **o) { return ow_qi(OW_BASE(t, vt_tok), 1, i, o); }
static HRESULT __stdcall ow2_qi(void *t, const GUID *i, void **o) { return ow_qi(OW_BASE(t, vt_rep), 2, i, o); }
static HRESULT __stdcall ow3_qi(void *t, const GUID *i, void **o) { return ow_qi(OW_BASE(t, vt_req), 3, i, o); }
static ULONG __stdcall ow0_ref(void *t) { return InterlockedIncrement(&OW_BASE(t, vt_op)->ref); }
static ULONG __stdcall ow1_ref(void *t) { return InterlockedIncrement(&OW_BASE(t, vt_tok)->ref); }
static ULONG __stdcall ow2_ref(void *t) { return InterlockedIncrement(&OW_BASE(t, vt_rep)->ref); }
static ULONG __stdcall ow3_ref(void *t) { return InterlockedIncrement(&OW_BASE(t, vt_req)->ref); }
static ULONG __stdcall ow_unref(void *t) { (void)t; return 1; /* kept for the life of the process */ }
static HRESULT __stdcall ow_iids(void *t, ULONG *n, GUID **g) { (void)t; *n = 0; *g = NULL; return S_OK; }
static HRESULT __stdcall ow_name(void *t, void **h) { (void)t; *h = NULL; return S_OK; }
static HRESULT __stdcall ow_trust(void *t, int *l) { (void)t; *l = 0; return S_OK; }
/* IWebAccountProviderOperation: 6 Kind */
static HRESULT __stdcall ow_kind(void *t, int *k) { return CALL(OW_BASE(t, vt_op)->iop, 6, F1)(OW_BASE(t, vt_op)->iop, k); }
/* IWebAccountProviderTokenOperation: 6 ProviderRequest, 7 ProviderResponses, 8 put_CacheExpirationTime, 9 get_CacheExpirationTime */
static HRESULT __stdcall ow_getreq(void *t, void **o)
{
    OpWrap *w = OW_BASE(t, vt_tok);
    *o = &w->vt_req;
    InterlockedIncrement(&w->ref);
    return S_OK;
}
static HRESULT __stdcall ow_getresp(void *t, void **o) { return CALL(OW_BASE(t, vt_tok)->tok, 7, F1)(OW_BASE(t, vt_tok)->tok, o); }
static HRESULT __stdcall ow_putexp(void *t, INT64 v) { return CALL(OW_BASE(t, vt_tok)->tok, 8, HRESULT(__stdcall *)(void *, INT64))(OW_BASE(t, vt_tok)->tok, v); }
static HRESULT __stdcall ow_getexp(void *t, INT64 *v) { return CALL(OW_BASE(t, vt_tok)->tok, 9, F1)(OW_BASE(t, vt_tok)->tok, v); }
/* IWebAccountProviderBaseReportOperation: 6 ReportCompleted, 7 ReportError */
static HRESULT __stdcall ow_repdone(void *t) { return CALL(OW_BASE(t, vt_rep)->rep, 6, F0)(OW_BASE(t, vt_rep)->rep); }
static HRESULT __stdcall ow_reperr(void *t, void *e) { return CALL(OW_BASE(t, vt_rep)->rep, 7, F1)(OW_BASE(t, vt_rep)->rep, e); }
/* IWebProviderTokenRequest: 6 ClientRequest, 7 WebAccounts, 8 WebAccountSelectionOptions (New = 1), 9 ApplicationCallbackUri,
   10 GetApplicationTokenBindingKeyAsync(type, uri, out) */
static HRESULT __stdcall ow_creq(void *t, void **o) { return CALL(OW_BASE(t, vt_req)->wreq, 6, F1)(OW_BASE(t, vt_req)->wreq, o); }
static HRESULT __stdcall ow_accts(void *t, void **o) { return CALL(OW_BASE(t, vt_req)->wreq, 7, F1)(OW_BASE(t, vt_req)->wreq, o); }
static HRESULT __stdcall ow_selopt(void *t, int *o)
{
    (void)t;
    *o = 1;
    return S_OK;
}
static HRESULT __stdcall ow_cburi(void *t, void **o) { return CALL(OW_BASE(t, vt_req)->wreq, 9, F1)(OW_BASE(t, vt_req)->wreq, o); }
static HRESULT __stdcall ow_tbkey(void *t, int k, void *u, void **o)
{
    return CALL(OW_BASE(t, vt_req)->wreq, 10, HRESULT(__stdcall *)(void *, int, void *, void **))(OW_BASE(t, vt_req)->wreq, k, u, o);
}
static const void *const vt_ow_op[] = {ow0_qi, ow0_ref, ow_unref, ow_iids, ow_name, ow_trust, ow_kind};
static const void *const vt_ow_tok[] = {ow1_qi, ow1_ref, ow_unref, ow_iids, ow_name, ow_trust, ow_getreq, ow_getresp, ow_putexp, ow_getexp};
static const void *const vt_ow_rep[] = {ow2_qi, ow2_ref, ow_unref, ow_iids, ow_name, ow_trust, ow_repdone, ow_reperr};
static const void *const vt_ow_req[] = {ow3_qi, ow3_ref, ow_unref, ow_iids, ow_name, ow_trust, ow_creq, ow_accts, ow_selopt, ow_cburi, ow_tbkey};
static OpWrap g_opw;
/* the broker's operation wrapped (the wrapper answers for an add-account request); NULL when it cannot be */
static void *wrap_add_account(void *op)
{
    void *tok = NULL, *rep = NULL, *req = NULL, *wreq = NULL;
    if (FAILED(IUnknown_QueryInterface((IUnknown *)op, &IID_OpTok, &tok)) || !tok || FAILED(IUnknown_QueryInterface((IUnknown *)op, &IID_OpRep, &rep)) || !rep ||
        FAILED(CALL(tok, 6, F1)(tok, &req)) || !req || FAILED(IUnknown_QueryInterface((IUnknown *)req, &IID_ProvReq, &wreq)) || !wreq) {
        return NULL;
    }
    g_opw.vt_op = vt_ow_op;
    g_opw.vt_tok = vt_ow_tok;
    g_opw.vt_rep = vt_ow_rep;
    g_opw.vt_req = vt_ow_req;
    g_opw.ref = 1;
    g_opw.iop = op;
    g_opw.tok = tok;
    g_opw.rep = rep;
    g_opw.req = req;
    g_opw.wreq = wreq;
    return &g_opw.vt_op;
}
/* ------------------------------------------------------------------ state */
static HWND g_hwnd;

/* The provider's parent window. It asks CoreWindow.GetForCurrentThread() for its handle (GetCurrentWindowHandle), which on
   Windows 10 is the CloudExperienceHost's CoreWindow. This host has a plain window, so the handle stayed 0, and for a
   request that names a known account wlidsvc refuses that (HandleAcquireTokensWithNGC: ERROR_INVALID_WINDOW_HANDLE) before
   it gets to asking for the password page. Only the provider's own import is replaced, and only for that class. */
static const GUID IID_CoreWindowStatic = {0x4D239005, 0x3C2A, 0x41B1, {0x90, 0x22, 0x53, 0x6B, 0xB9, 0xCF, 0x93, 0xB1}};
static const GUID IID_CoreWindowInterop = {0x45D64A29, 0xA63E, 0x4CB6, {0xB4, 0x98, 0x57, 0x81, 0xD2, 0x98, 0xCB, 0x4F}};
static HRESULT __stdcall cw_qi(void *t, const GUID *iid, void **out);
static ULONG __stdcall cw_ref(void *t)
{
    (void)t;
    return 1; /* static objects */
}
static HRESULT __stdcall cw_handle(void *t, HWND *h)
{
    (void)t;
    *h = g_hwnd;
    wlog("the provider's parent window: %p", (void *)g_hwnd);
    return g_hwnd ? S_OK : E_FAIL;
}
static HRESULT __stdcall cw_none(void *t)
{
    (void)t;
    return E_NOTIMPL;
}
static HRESULT __stdcall cw_current(void *t, void **out);
static void *const g_cw_static_vt[] = {cw_qi, cw_ref, cw_ref, cw_none, cw_none, cw_none, cw_current};
static void *const g_cw_interop_vt[] = {cw_qi, cw_ref, cw_ref, cw_handle, cw_none /* put_MessageHandled */};
static void *const *g_cw_static = g_cw_static_vt;
static void *const *g_cw_interop = g_cw_interop_vt;
static HRESULT __stdcall cw_current(void *t, void **out)
{
    (void)t;
    *out = &g_cw_interop;
    return S_OK;
}
static HRESULT __stdcall cw_qi(void *t, const GUID *iid, void **out)
{
    const GUID *own = t == (void *)&g_cw_static ? &IID_CoreWindowStatic : &IID_CoreWindowInterop;
    *out = NULL;
    if (!IsEqualGUID(iid, own) && !IsEqualGUID(iid, &IID_IUnknown)) {
        return E_NOINTERFACE;
    }
    *out = t;
    return S_OK;
}
static PRoGetAF g_provider_getaf;
static HRESULT WINAPI provider_getaf(void *cls, const GUID *iid, void **out)
{
    const WCHAR *n = pHsRaw(cls, NULL);
    if (n && !wcscmp(n, L"Windows.UI.Core.CoreWindow") && IsEqualGUID(iid, &IID_CoreWindowStatic)) {
        *out = (void *)&g_cw_static;
        return S_OK;
    }
    return g_provider_getaf(cls, iid, out);
}
static void provider_window(void)
{
    BYTE *m = (BYTE *)GetModuleHandleW(L"MicrosoftAccount.TokenProvider.Core.dll");
    IMAGE_NT_HEADERS *nt = m ? (IMAGE_NT_HEADERS *)(m + ((IMAGE_DOS_HEADER *)m)->e_lfanew) : NULL;
    DWORD rva = nt ? nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress : 0;
    IMAGE_IMPORT_DESCRIPTOR *d = rva ? (IMAGE_IMPORT_DESCRIPTOR *)(m + rva) : NULL;
    for (; d && d->Name; d++) {
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(m + d->OriginalFirstThunk);
        IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA *)(m + d->FirstThunk);
        for (; d->OriginalFirstThunk && names->u1.AddressOfData; names++, iat++) {
            DWORD old;
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) ||
                strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(m + names->u1.AddressOfData))->Name, "RoGetActivationFactory")) {
                continue;
            }
            if (VirtualProtect(iat, sizeof *iat, PAGE_READWRITE, &old)) {
                g_provider_getaf = (PRoGetAF)(ULONG_PTR)iat->u1.Function;
                iat->u1.Function = (ULONG_PTR)provider_getaf;
                VirtualProtect(iat, sizeof *iat, old, &old);
                return;
            }
        }
    }
    wlog("the provider's window import was not found");
}
static ICoreWebView2 *g_wv;
static ICoreWebView2Controller *g_ctl;
static ICoreWebView2Environment *g_env;
static void *g_op;   /* IWebAccountProviderOperation */
static void *g_tbo;  /* TokenBrokerOperation (its default interface) */
static void *g_exec; /* TokenProviderExecutor */
static int g_ended;
/* the context capability PreferAssociate (the server offers "use this account everywhere on your device": linking it to the Windows account, which a token
   request does not need): 0 (Windows 10's own app sends 1) */
#define WXR_ASSOC "1"
#define WM_NAVIGATE (WM_APP + 1)
#define WM_SCRIPT (WM_APP + 2)
#define WM_ERRORUX (WM_APP + 3)
#define WM_STARTEXEC (WM_APP + 4)

/* what the page may read back with Storage.PrivateData / SharableData: the provider's private properties */
static struct {
    char *k, *v;
} g_store[64];
static int g_nstore;
static void store_put(const char *k, const char *v)
{
    int i;
    for (i = 0; i < g_nstore; i++) {
        if (!strcmp(g_store[i].k, k)) {
            free(g_store[i].v);
            g_store[i].v = _strdup(v);
            return;
        }
    }
    if (g_nstore < 64) {
        g_store[g_nstore].k = _strdup(k);
        g_store[g_nstore++].v = _strdup(v);
    }
}
static const char *store_get(const char *k)
{
    int i;
    for (i = 0; i < g_nstore; i++) {
        if (!strcmp(g_store[i].k, k)) {
            return g_store[i].v;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ the executor's side */
static void exec_fail(const char *hr, const char *hri)
{
    void *a = hs_utf8(hr), *b = hs_utf8(hri);
    HRESULT h = CALL(g_exec, 9, F2)(g_exec, a, b); /* FailAuthentication */
    wlog("FailAuthentication(%s, %s) -> 0x%08lX", hr, hri, (unsigned long)h);
    hs_free(a);
    hs_free(b);
}
static void *make_buffer_bytes(const BYTE *b, UINT32 n)
{
    void *st = NULL, *buf = NULL;
    if (SUCCEEDED(get_factory(L"Windows.Security.Cryptography.CryptographicBuffer", &IID_CryptBufStatics, &st)) && st) {
        /* 9 CreateFromByteArray(UINT32 length, BYTE *value, IBuffer **) */
        CALL(st, 9, HRESULT(__stdcall *)(void *, UINT32, const BYTE *, void **))(st, n, b, &buf);
        rel(st);
    }
    return buf;
}
static void *make_buffer_b64(const char *b64)
{
    void *st = NULL, *buf = NULL, *h;
    if (SUCCEEDED(get_factory(L"Windows.Security.Cryptography.CryptographicBuffer", &IID_CryptBufStatics, &st)) && st) {
        h = hs_utf8(b64);
        CALL(st, 13, F2)(st, h, &buf); /* DecodeFromBase64String */
        hs_free(h);
        rel(st);
    }
    return buf;
}
/* a WebFlowResultData with the fields the page gave; setters: 7 DATokenBuffer, 9 SessionKeyBuffer, 11 SessionKeyType,
   13 DATokenCreationTime, 15 DATokenExpiryTime, 17 FlowToken, 19 Username, 21 Puid, 23 IsCompleteWebFlow */
static void *make_result(const char *da, const char *skey, const char *sktype, const char *created, const char *expiry,
                         const char *flow, const char *user, const char *puid, int complete)
{
    void *d = activate(L"MicrosoftAccount.TokenProvider.Core.WebFlowResultData", &IID_WfrData);
    void *h;
    if (!d) {
        return NULL;
    }
#define SETHS(slot, val)                    \
    h = hs_utf8(val);                       \
    CALL(d, slot, F1)(d, h);                \
    hs_free(h);
    if (da && *da) {
        void *b = make_buffer_bytes((const BYTE *)da, (UINT32)strlen(da));
        CALL(d, 7, F1)(d, b);
        rel(b);
    }
    if (skey && *skey) {
        void *b = make_buffer_b64(skey);
        CALL(d, 9, F1)(d, b);
        rel(b);
    }
    SETHS(11, sktype ? sktype : "")
    SETHS(13, created ? created : "")
    SETHS(15, expiry ? expiry : "")
    SETHS(17, flow ? flow : "")
    SETHS(19, user ? user : "")
    SETHS(21, puid ? puid : "")
    CALL(d, 23, HRESULT(__stdcall *)(void *, BOOL))(d, complete);
    return d;
}
static void set_was_prompted(void)
{
    CALL(g_tbo, 23, HRESULT(__stdcall *)(void *, BOOL))(g_tbo, TRUE); /* WasUserPrompted */
}

/* ------------------------------------------------------------------ the bridge: calls from the page */
typedef int (*BridgeFn)(J *args, char *out, int cap);
static int r_null(J *a, char *o, int c)
{
    (void)a;
    (void)c;
    strcpy(o, "null");
    return 1;
}
static int r_true(J *a, char *o, int c)
{
    (void)a;
    (void)c;
    strcpy(o, "true");
    return 1;
}
static int r_false(J *a, char *o, int c)
{
    (void)a;
    (void)c;
    strcpy(o, "false");
    return 1;
}
static int r_empty_str(J *a, char *o, int c)
{
    (void)a;
    (void)c;
    strcpy(o, "\"\"");
    return 1;
}
static int r_lang(J *a, char *o, int c)
{
    (void)a;
    jquote(o, c, "en-US");
    return 1;
}
static int r_platform(J *a, char *o, int c)
{
    (void)a;
    jquote(o, c, "CloudExperienceHost.Platform.DESKTOP");
    return 1;
}
static int r_getcontext(J *a, char *o, int c)
{
    (void)a;
    (void)c;
    strcpy(o, "{\"host\":\"TokenBroker\",\"protocol\":\"TokenBroker\",\"source\":\"TokenBroker\","
              "\"platform\":\"CloudExperienceHost.Platform.DESKTOP\","
              "\"capabilities\":\"{\\\"PrivatePropertyBag\\\":1,\\\"PasswordlessConnect\\\":1,\\\"PreferAssociate\\\":" WXR_ASSOC ","
              "\\\"ChromelessUI\\\":0}\"}");
    return 1;
}
static int r_store_get(J *a, char *o, int c)
{
    const char *v = store_get(jstr(jarg(a, 0)));
    if (v) {
        jquote(o, c, v);
    } else {
        strcpy(o, "null");
    }
    return 1;
}
static int r_store_add(J *a, char *o, int c)
{
    (void)c;
    store_put(jstr(jarg(a, 0)), jstr(jarg(a, 1)));
    strcpy(o, "null");
    return 1;
}
/* CloudExperienceHost.MSAUIHandler.saveAuthStateAndCompleteWebFlow(status, requestId, puid, username, daToken,
   daTokenCreationTime, daTokenExpiryTime, sessionKey, flowToken, hr, hrInternal, sessionKeyType) */
static int r_save_complete(J *a, char *o, int c)
{
    const char *status = jstr(jarg(a, 0));
    (void)c;
    set_was_prompted();
    /* (the JS also stops listening for a verification code: nothing listens here. Slot 13 is a setter and needs an
       argument: calling it bare crashed inside the provider) */
    if (!strcmp(status, "success")) {
        void *d = make_result(jstr(jarg(a, 4)), jstr(jarg(a, 7)), jstr(jarg(a, 11)), jstr(jarg(a, 5)), jstr(jarg(a, 6)),
                              jstr(jarg(a, 8)), jstr(jarg(a, 3)), jstr(jarg(a, 2)), 0);
        HRESULT h = CALL(g_exec, 7, F1)(g_exec, d); /* ResumeAuthentication */
        wlog("ResumeAuthentication -> 0x%08lX", (unsigned long)h);
        rel(d);
    } else {
        const char *hr = jstr(jarg(a, 9)), *hri = jstr(jarg(a, 10));
        if (!*hr) {
            hr = "0xc0000163";
        }
        if (!_stricmp(hr, "0X80860010")) {
            wlog("RestartAuthentication (throttled): 0x%08lX", (unsigned long)CALL(g_exec, 8, F0)(g_exec));
        } else {
            exec_fail(hr, hri);
        }
    }
    strcpy(o, "null");
    return 1;
}
/* CloudExperienceHost.MSAUIHandler.completeWebFlow(data {hr, hrInternal, flowToken, puid, username, completeRequest}) */
static int r_complete_webflow(J *a, char *o, int c)
{
    J *d = jarg(a, 0);
    const char *hr = jstr(jget(d, "hr"));
    (void)c;
    set_was_prompted();
    if (!_stricmp(hr, "0x0")) {
        void *r = make_result(NULL, NULL, NULL, NULL, NULL, jstr(jget(d, "flowToken")), jstr(jget(d, "username")),
                              jstr(jget(d, "puid")), 1);
        J *cr = jget(d, "completeRequest");
        HRESULT h = cr && cr->t == 1 && cr->b ? CALL(g_exec, 10, F1)(g_exec, r) : CALL(g_exec, 7, F1)(g_exec, r);
        wlog("%s -> 0x%08lX", cr && cr->t == 1 && cr->b ? "CompleteAuthentication" : "ResumeAuthentication", (unsigned long)h);
        rel(r);
    } else {
        exec_fail(hr, jstr(jget(d, "hrInternal")));
    }
    strcpy(o, "null");
    return 1;
}
/* CloudExperienceHost.MSAUIHandler.saveAuthenticationState(data {daToken, sessionKey, sessionKeyType, daTokenCreationTime,
   daTokenExpiryTime, puid, username}) */
static int r_save_state(J *a, char *o, int c)
{
    J *d = jarg(a, 0);
    void *r = make_result(jstr(jget(d, "daToken")), jstr(jget(d, "sessionKey")), jstr(jget(d, "sessionKeyType")),
                          jstr(jget(d, "daTokenCreationTime")), jstr(jget(d, "daTokenExpiryTime")), NULL, jstr(jget(d, "username")),
                          jstr(jget(d, "puid")), 0);
    void *op = NULL;
    HRESULT h;
    (void)c;
    set_was_prompted();
    h = CALL(g_exec, 13, F2)(g_exec, r, &op); /* SaveAuthenticationState -> IAsyncAction */
    wlog("SaveAuthenticationState -> 0x%08lX", (unsigned long)h);
    rel(op);
    rel(r);
    strcpy(o, "null");
    return 1;
}
/* CloudExperienceHost.MSA.encryptUserData(plainText): the text protected for this user (DPAPI), base64. (Windows 10 uses the
   WinRT DataProtectionProvider "local=user"; the page only hands the result back to the provider's account cache.) */
static int r_encrypt(J *a, char *o, int c)
{
    const char *pt = jstr(jarg(a, 0));
    DATA_BLOB in, out;
    typedef BOOL(WINAPI * PProt)(DATA_BLOB *, LPCWSTR, DATA_BLOB *, PVOID, PVOID, DWORD, DATA_BLOB *);
    typedef BOOL(WINAPI * PB64)(const BYTE *, DWORD, DWORD, LPSTR, DWORD *);
    HMODULE cr = LoadLibraryA("crypt32.dll");
    PProt prot = cr ? (PProt)GetProcAddress(cr, "CryptProtectData") : NULL;
    PB64 b64 = cr ? (PB64)GetProcAddress(cr, "CryptBinaryToStringA") : NULL;
    if (!*pt) {
        strcpy(o, "\"\"");
        return 1;
    }
    in.pbData = (BYTE *)pt;
    in.cbData = (DWORD)strlen(pt);
    if (prot && b64 && prot(&in, NULL, NULL, NULL, NULL, 0, &out)) {
        DWORD n = 0;
        char *s;
        b64(out.pbData, out.cbData, 0x40000001 /* BASE64, no CRLF */, NULL, &n);
        s = (char *)malloc(n + 1);
        if (s && b64(out.pbData, out.cbData, 0x40000001, s, &n)) {
            s[n] = 0;
            wlog("encryptUserData: done"); /* no sizes: they give the password's length away */
            jquote(o, c, s);
            free(s);
            LocalFree(out.pbData);
            return 1;
        }
        free(s);
        LocalFree(out.pbData);
    }
    wlog("encryptUserData: could not protect the text (%lu)", GetLastError());
    strcpy(o, "\"\"");
    return 1;
}
static const struct {
    const char *name;
    BridgeFn fn;
} g_api[] = {
    {"CloudExperienceHost.MSAUIHandler.saveAuthStateAndCompleteWebFlow", r_save_complete},
    {"CloudExperienceHost.MSAUIHandler.completeWebFlow", r_complete_webflow},
    {"CloudExperienceHost.MSAUIHandler.saveAuthenticationState", r_save_state},
    {"CloudExperienceHost.MSAUIHandler.getVerificationCode", r_empty_str},
    {"CloudExperienceHost.MSAUIHandler.updateLogonCache", r_null},
    {"CloudExperienceHost.MSA.isNgcEnabled", r_false},
    {"CloudExperienceHost.MSA.encryptUserData", r_encrypt},
    {"CloudExperienceHost.getContext", r_getcontext},
    {"CloudExperienceHost.Environment.hasInternetAccess", r_true},
    {"CloudExperienceHost.Environment.hasNetworkConnectivity", r_true},
    {"CloudExperienceHost.Environment.getPlatform", r_platform},
    {"CloudExperienceHost.Environment.isRemoteDesktopSession", r_false},
    {"CloudExperienceHost.Environment.isSpeechDisabled", r_true},
    {"CloudExperienceHost.FeatureStaging.isOobeFeatureEnabled", r_false},
    {"CloudExperienceHost.Globalization.getPreferredLang", r_lang},
    {"CloudExperienceHost.Globalization.getCode", r_lang},
    {"CloudExperienceHost.Storage.PrivateData.getItem", r_store_get},
    {"CloudExperienceHost.Storage.PrivateData.addItem", r_store_add},
    {"CloudExperienceHost.Storage.SharableData.getValue", r_store_get},
    {"CloudExperienceHost.Storage.SharableData.addValue", r_store_add},
    {"CloudExperienceHost.Telemetry.AppTelemetry.getInstance", r_null},
    {"CloudExperienceHost.setShowCloseButton", r_null},
    {"CloudExperienceHost.setShowBackButton", r_null},
    {"CloudExperienceHost.setDisableBackNavigation", r_null},
    {"CloudExperienceHost.notifyPanelChange", r_null},
    {"CloudExperienceHost.showProgressWhenPageIsBusy", r_null},
    {"CloudExperienceHost.shouldShowEaseOfAccessControl", r_false},
    {"CloudExperienceHost.shouldShowInputSwitchButton", r_false},
    {"CloudExperienceHost.setShowInputSwitchButton", r_null},
    {"CloudExperienceHost.unhandledException", r_null},
};

/* a message to the page: the callback of an invoke */
static void post_script(const char *script_utf8)
{
    WCHAR *w;
    int n = MultiByteToWideChar(CP_UTF8, 0, script_utf8, -1, NULL, 0);
    if (!(w = (WCHAR *)malloc(n * sizeof(WCHAR)))) {
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, script_utf8, -1, w, n);
    PostMessageW(g_hwnd, WM_SCRIPT, 0, (LPARAM)w);
}
static void reply(const char *context, const char *result_json, int iserror)
{
    size_t cap = strlen(result_json) + strlen(context) + 512;
    char *msg = (char *)malloc(cap), *lit = (char *)malloc(cap * 2 + 64), *scr = (char *)malloc(cap * 2 + 256);
    int n;
    char qc[400];
    jquote(qc, sizeof qc, context);
    snprintf(msg, cap, "{\"type\":\"callback\",\"value\":{\"context\":%s,\"result\":%s,\"iserror\":%s}}", qc, result_json,
             iserror ? "true" : "false");
    n = jquote(lit, (int)(cap * 2 + 64), msg);
    (void)n;
    snprintf(scr, cap * 2 + 256, "window[\"CloudExperienceHost.Bridge.dispatchMessage\"](%s);", lit);
    post_script(scr);
    free(msg);
    free(lit);
    free(scr);
}
static void on_page_message(const char *text)
{
    const char *p = text;
    J *m = jparse(&p);
    const char *type = jstr(jget(m, "type"));
    if (strcmp(type, "invoke") && strcmp(type, "event") && strcmp(type, "callback")) {
        wlog("message of %u bytes with no known type (starts %.12s)", (unsigned)strlen(text), text);
    }
    J *v = jget(m, "value");
    const char *name = jstr(jget(v, "name"));
    if (!strcmp(type, "invoke")) {
        const char *ctx = jstr(jget(v, "context"));
        J *args = jget(v, "args");
        char *out = (char *)malloc(16384);
        int i, found = 0;
        /* the arguments of the account calls carry credentials (encryptUserData gets the password): never logged */
        if (strstr(name, ".MSA.") || strstr(name, "Storage.") || strstr(name, "MSAUIHandler")) {
            wlog("invoke %s (arguments not logged)", name);
        } else {
            wlog("invoke %s %.300s", name, text);
        }
        for (i = 0; i < (int)(sizeof g_api / sizeof g_api[0]); i++) {
            if (!strcmp(name, g_api[i].name)) {
                found = 1;
                out[0] = 0;
                g_api[i].fn(args, out, 16384);
                if (*ctx) {
                    reply(ctx, out, 0);
                }
                break;
            }
        }
        if (!found && !strncmp(name, "CloudExperienceHost.Telemetry.", 30)) { /* telemetry: accepted, not kept */
            found = 1;
            if (*ctx) {
                reply(ctx, "null", 0);
            }
        }
        if (!found) {
            wlog("  -> not implemented: %s", name);
            if (*ctx) {
                char e[400], q[300];
                snprintf(e, sizeof e, "%s is not implemented by WXR's sign-in window", name);
                jquote(q, sizeof q, e);
                snprintf(out, 16384, "{\"message\":%s,\"number\":-2147467263}", q);
                reply(ctx, out, 1);
            }
        }
        free(out);
    } else if (!strcmp(type, "event")) {
        wlog("event %s", name);
        if (!strcmp(name, "CloudExperienceHost.done")) {
            /* tokenProviderManager._onDone: the web flow ended without saving anything (PPCRL_REQUEST_E_USER_CANCELED) */
            exec_fail("0x80048842", "0x8000ffff");
        } else if (!strcmp(name, "CloudExperienceHost.postDeviceTicketToUrl") || !strcmp(name, "CloudExperienceHost.registerNGCForUser")) {
            wlog("  (not implemented yet: the device ticket / NGC step of the page's flow)");
        }
    } else {
        wlog("message %s", type);
    }
    jfree(m);
}

/* ------------------------------------------------------------------ delegates: the provider's calls into this window */
typedef struct {
    const void *const *vt;
    LONG ref;
    const GUID *iid;
    int kind; /* 0 LoadUrlInWebView, 1 ShowErrorUX, 2 StopListening */
} Dlg;
static HRESULT __stdcall Dlg_QI(Dlg *d, const GUID *iid, void **out)
{
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, d->iid) || IsEqualGUID(iid, &IID_IAgile)) {
        *out = d;
        InterlockedIncrement(&d->ref);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG __stdcall Dlg_AddRef(Dlg *d)
{
    return InterlockedIncrement(&d->ref);
}
static ULONG __stdcall Dlg_Release(Dlg *d)
{
    return InterlockedDecrement(&d->ref);
}
/* the string pairs of an IPropertySet (IMap<string,object>) as "k\0v\0...\0\0", malloc'd; strings only */
static char *propset_pairs(void *ps, int *count)
{
    void *it = NULL, *iter = NULL;
    char *buf = (char *)calloc(1, 65536);
    int n = 0, len = 0;
    *count = 0;
    if (!ps || !buf) {
        return buf;
    }
    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)ps, &IID_IterableKV, &it)) && it && SUCCEEDED(CALL(it, 6, F1)(it, &iter)) && iter) {
        for (;;) {
            BOOL has = FALSE;
            void *kv = NULL, *key = NULL, *val = NULL, *pv = NULL, *sv = NULL;
            if (FAILED(CALL(iter, 7, F1)(iter, &has)) || !has) {
                break;
            }
            if (SUCCEEDED(CALL(iter, 6, F1)(iter, &kv)) && kv) {
                CALL(kv, 6, F1)(kv, &key);
                CALL(kv, 7, F1)(kv, &val);
                if (key && val && SUCCEEDED(IUnknown_QueryInterface((IUnknown *)val, &IID_PropValue, &pv)) && pv &&
                    SUCCEEDED(CALL(pv, 19, F1)(pv, &sv)) && sv) {
                    char *k = hs_to_utf8(key), *v = hs_to_utf8(sv);
                    int kl = (int)strlen(k) + 1, vl = (int)strlen(v) + 1;
                    if (len + kl + vl < 65000) {
                        memcpy(buf + len, k, kl);
                        len += kl;
                        memcpy(buf + len, v, vl);
                        len += vl;
                        n++;
                    }
                    free(k);
                    free(v);
                }
                hs_free(sv);
                hs_free(key);
                rel(pv);
                rel(val);
                rel(kv);
            }
            {
                BOOL moved = FALSE;
                if (FAILED(CALL(iter, 8, F1)(iter, &moved)) || !moved) {
                    break;
                }
            }
        }
    }
    rel(iter);
    rel(it);
    *count = n;
    return buf;
}
typedef struct {
    char *url;
    char *headers; /* "Name: value\r\n"... */
} NavReq;
static void add_hdr(char **h, int *len, int *cap, const char *k, const char *v)
{
    int need = (int)(strlen(k) + strlen(v) + 8);
    if (*len + need > *cap) {
        *cap = (*len + need) * 2;
        *h = (char *)realloc(*h, *cap);
    }
    *len += sprintf(*h + *len, "%s: %s\r\n", k, v);
}
/* LoadUrlInWebView.Invoke(url, contextParams, privateProperties): tokenProviderManager._loadURLInWebView + _redirectToURL */
static HRESULT __stdcall Dlg_Invoke0(Dlg *d, void *url, void *ctx, void *priv)
{
    NavReq *r = (NavReq *)calloc(1, sizeof *r);
    int cap = 1024, len = 0, n, i;
    char *pairs, *p;
    (void)d;
    r->url = hs_to_utf8(url);
    r->headers = (char *)malloc(cap);
    r->headers[0] = 0;
    wlog("LoadUrlInWebView %s", r->url);
    /* the provider's private properties (the page reads them back with Storage.PrivateData) */
    pairs = propset_pairs(priv, &n);
    for (p = pairs, i = 0; i < n; i++) {
        char *k = p, *v = p + strlen(p) + 1;
        wlog("  private property %s (%u chars)", k, (unsigned)strlen(v));
        store_put(k, v);
        p = v + strlen(v) + 1;
    }
    free(pairs);
    /* Windows' own request headers (_appendCustomHeaders) */
    add_hdr(&r->headers, &len, &cap, "hostApp", "CloudExperienceHost");
    add_hdr(&r->headers, &len, &cap, "cxh-cxid", "TokenBroker");
    add_hdr(&r->headers, &len, &cap, "cxh-osVersionInfo", "{\"platformId\":2,\"majorVersion\":10,\"minorVersion\":0,\"buildNumber\":19041}");
    add_hdr(&r->headers, &len, &cap, "cxh-msaBinaryVersion", "10.0.19041.6033");
    add_hdr(&r->headers, &len, &cap, "cxh-identityClientBinaryVersion", "1");
    add_hdr(&r->headers, &len, &cap, "cxh-host", "TokenBroker");
    add_hdr(&r->headers, &len, &cap, "cxh-protocol", "TokenBroker");
    add_hdr(&r->headers, &len, &cap, "cxh-source", "TokenBroker");
    add_hdr(&r->headers, &len, &cap, "cxh-platform", "CloudExperienceHost.Platform.DESKTOP");
    add_hdr(&r->headers, &len, &cap, "cxh-capabilities",
            "{\"PrivatePropertyBag\":1,\"PasswordlessConnect\":1,\"PreferAssociate\":" WXR_ASSOC ",\"ChromelessUI\":0}");
    pairs = propset_pairs(ctx, &n);
    for (p = pairs, i = 0; i < n; i++) {
        char *k = p, *v = p + strlen(p) + 1;
        wlog("  context header %s (%u chars)", k, (unsigned)strlen(v));
        add_hdr(&r->headers, &len, &cap, k, v);
        p = v + strlen(v) + 1;
    }
    free(pairs);
    /* no auto-verification codes here: the JS sets "-1" ("do not expect a code") when its listener fails */
    {
        void *h = hs_new(L"-1");
        CALL(g_tbo, 27, F1)(g_tbo, h); /* ReceivedVerificationCode */
        hs_free(h);
    }
    PostMessageW(g_hwnd, WM_NAVIGATE, 0, (LPARAM)r);
    return S_OK;
}
/* ShowErrorUX.Invoke(hr, hrInternal, description) */
static HRESULT __stdcall Dlg_Invoke1(Dlg *d, int hr, int hri, void *desc)
{
    char *s = hs_to_utf8(desc), *m = (char *)malloc(strlen(s) + 128);
    (void)d;
    sprintf(m, "0x%08lX 0x%08lX %s", (unsigned long)hr, (unsigned long)hri, s);
    wlog("ShowErrorUX %s", m);
    PostMessageW(g_hwnd, WM_ERRORUX, 0, (LPARAM)m);
    free(s);
    return S_OK;
}
static HRESULT __stdcall Dlg_Invoke2(Dlg *d)
{
    (void)d;
    return S_OK;
}
static const void *const vt_dlg0[] = {(void *)Dlg_QI, (void *)Dlg_AddRef, (void *)Dlg_Release, (void *)Dlg_Invoke0};
static const void *const vt_dlg1[] = {(void *)Dlg_QI, (void *)Dlg_AddRef, (void *)Dlg_Release, (void *)Dlg_Invoke1};
static const void *const vt_dlg2[] = {(void *)Dlg_QI, (void *)Dlg_AddRef, (void *)Dlg_Release, (void *)Dlg_Invoke2};
static Dlg g_dlg[3] = {{vt_dlg0, 1, &IID_DlgLoadUrl, 0}, {vt_dlg1, 1, &IID_DlgShowError, 1}, {vt_dlg2, 1, &IID_DlgStopListen, 2}};

/* ------------------------------------------------------------------ WebView2 */
typedef struct {
    const void *const *vt;
    LONG ref;
    int kind; /* 0 environment, 1 controller, 2 web message, 3 navigation completed */
} Hdl;
static HRESULT __stdcall Hdl_QI(Hdl *h, const GUID *iid, void **out)
{
    (void)iid;
    *out = h;
    InterlockedIncrement(&h->ref);
    return S_OK;
}
static ULONG __stdcall Hdl_AddRef(Hdl *h)
{
    return InterlockedIncrement(&h->ref);
}
static ULONG __stdcall Hdl_Release(Hdl *h)
{
    return InterlockedDecrement(&h->ref);
}
static const WCHAR g_shim[] =
    L"(function(){try{if(!window.setImmediate){window.setImmediate=function(f){var a=[].slice.call(arguments,1);return setTimeout(function(){f.apply(null,a);},0);};window.clearImmediate=function(h){clearTimeout(h);};}}catch(e){}"
    L"try{var n=function(m){window.chrome.webview.postMessage(String(m));};"
    L"if(!window.external){Object.defineProperty(window,'external',{value:{},configurable:true});}"
    L"try{window.external.notify=n;}catch(e){Object.defineProperty(window,'external',{value:{notify:n},configurable:true});}"
    L"}catch(e){}})();";
static void wv_start(void)
{
    ICoreWebView2Settings *st = NULL;
    EventRegistrationToken tk;
    RECT rc;
    extern Hdl g_hdl[5];
    ICoreWebView2Controller_get_CoreWebView2(g_ctl, &g_wv);
    if (!g_wv) {
        wlog("no CoreWebView2");
        return;
    }
    if (SUCCEEDED(ICoreWebView2_get_Settings(g_wv, &st)) && st) {
        ICoreWebView2Settings_put_AreDevToolsEnabled(st, FALSE);
        ICoreWebView2Settings_put_AreDefaultContextMenusEnabled(st, FALSE);
        ICoreWebView2Settings_put_IsStatusBarEnabled(st, FALSE);
        /* the page is built for the app's own web view (EdgeHTML: "Edge/18"): the user agent it would have there, so that the
           server answers as it does to that app (WXR_NOUA=1 keeps WebView2's own) */
        if (!GetEnvironmentVariableA("WXR_NOUA", NULL, 0)) {
            ICoreWebView2Settings2 *s2 = NULL;
            if (SUCCEEDED(ICoreWebView2Settings_QueryInterface(st, &IID_ICoreWebView2Settings2, (void **)&s2)) && s2) {
                ICoreWebView2Settings2_put_UserAgent(s2, L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) "
                                                         L"Chrome/70.0.3538.102 Safari/537.36 Edge/18.19041");
                ICoreWebView2Settings2_Release(s2);
            }
        }
        ICoreWebView2Settings_Release(st);
    }
    GetClientRect(g_hwnd, &rc);
    ICoreWebView2Controller_put_Bounds(g_ctl, rc);
    ICoreWebView2Controller_put_IsVisible(g_ctl, TRUE);
    ICoreWebView2_add_WebMessageReceived(g_wv, (ICoreWebView2WebMessageReceivedEventHandler *)&g_hdl[2], &tk);
    ICoreWebView2_add_NavigationCompleted(g_wv, (ICoreWebView2NavigationCompletedEventHandler *)&g_hdl[3], &tk);
    ICoreWebView2_AddScriptToExecuteOnDocumentCreated(g_wv, g_shim, NULL);
    /* the page's script errors, console messages and failed loads into the log (never what it sends or receives: no
       requests, responses, headers, cookies or form data) */
    {
        static const WCHAR *const ev[] = {L"Runtime.exceptionThrown", L"Runtime.consoleAPICalled", L"Log.entryAdded", L"Network.loadingFailed"};
        int k;
        ICoreWebView2_CallDevToolsProtocolMethod(g_wv, L"Runtime.enable", L"{}", NULL);
        ICoreWebView2_CallDevToolsProtocolMethod(g_wv, L"Log.enable", L"{}", NULL);
        ICoreWebView2_CallDevToolsProtocolMethod(g_wv, L"Network.enable", L"{}", NULL);
        ICoreWebView2_CallDevToolsProtocolMethod(g_wv, L"Page.enable", L"{}", NULL);
        for (k = 0; k < 4; k++) {
            ICoreWebView2DevToolsProtocolEventReceiver *rc2 = NULL;
            if (SUCCEEDED(ICoreWebView2_GetDevToolsProtocolEventReceiver(g_wv, ev[k], &rc2)) && rc2) {
                ICoreWebView2DevToolsProtocolEventReceiver_add_DevToolsProtocolEventReceived(
                    rc2, (ICoreWebView2DevToolsProtocolEventReceivedEventHandler *)&g_hdl[4], &tk);
            }
        }
    }
    PostMessageW(g_hwnd, WM_STARTEXEC, 0, 0);
}
static HRESULT __stdcall Hdl_Invoke(Hdl *h, void *a, void *b)
{
    switch (h->kind) {
    case 0: /* environment created */
        wlog("WebView2 environment: 0x%08lX", (unsigned long)(HRESULT)(INT_PTR)a);
        if (SUCCEEDED((HRESULT)(INT_PTR)a) && b) {
            extern Hdl g_hdl[5];
            g_env = (ICoreWebView2Environment *)b;
            ICoreWebView2Environment_AddRef(g_env);
            ICoreWebView2Environment_CreateCoreWebView2Controller(g_env, g_hwnd,
                                                                  (ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *)&g_hdl[1]);
        } else {
            PostMessageW(g_hwnd, WM_ERRORUX, 0, (LPARAM)_strdup("The WebView2 runtime could not be started."));
        }
        break;
    case 1: /* controller created */
        wlog("WebView2 controller: 0x%08lX", (unsigned long)(HRESULT)(INT_PTR)a);
        if (SUCCEEDED((HRESULT)(INT_PTR)a) && b) {
            g_ctl = (ICoreWebView2Controller *)b;
            ICoreWebView2Controller_AddRef(g_ctl);
            wv_start();
        } else {
            PostMessageW(g_hwnd, WM_ERRORUX, 0, (LPARAM)_strdup("The WebView2 window could not be created."));
        }
        break;
    case 2: { /* a message from the page */
        ICoreWebView2WebMessageReceivedEventArgs *ea = (ICoreWebView2WebMessageReceivedEventArgs *)b;
        WCHAR *w = NULL;
        if (SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(ea, &w)) && w) {
            int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
            char *u = (char *)malloc(n);
            WideCharToMultiByte(CP_UTF8, 0, w, -1, u, n, NULL, NULL);
            on_page_message(u);
            free(u);
            CoTaskMemFree(w);
        }
        break;
    }
    case 4: { /* a DevTools event of the page (exception, console message, log entry) */
        ICoreWebView2DevToolsProtocolEventReceivedEventArgs *ea = (ICoreWebView2DevToolsProtocolEventReceivedEventArgs *)b;
        WCHAR *js = NULL;
        if (SUCCEEDED(ICoreWebView2DevToolsProtocolEventReceivedEventArgs_get_ParameterObjectAsJson(ea, &js)) && js) {
            char u[700];
            WideCharToMultiByte(CP_UTF8, 0, js, -1, u, sizeof u - 1, NULL, NULL);
            u[sizeof u - 1] = 0;
            wlog("page: %s", u);
            CoTaskMemFree(js);
        }
        break;
    }
    case 3: { /* navigation completed */
        ICoreWebView2NavigationCompletedEventArgs *ea = (ICoreWebView2NavigationCompletedEventArgs *)b;
        BOOL ok = FALSE;
        COREWEBVIEW2_WEB_ERROR_STATUS es = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
        WCHAR *src = NULL;
        ICoreWebView2NavigationCompletedEventArgs_get_IsSuccess(ea, &ok);
        ICoreWebView2NavigationCompletedEventArgs_get_WebErrorStatus(ea, &es);
        ICoreWebView2_get_Source(g_wv, &src);
        {
            /* the address without its query string (ids and state travel there) */
            WCHAR shown[200];
            WCHAR *q;
            lstrcpynW(shown, src ? src : L"", 200);
            if ((q = wcschr(shown, L'?')) != NULL) {
                *q = 0;
            }
            wlog("navigation completed: success %d, web error %d, %ls", ok, (int)es, shown);
        }
        if (src) {
            CoTaskMemFree(src);
        }
        break;
    }
    }
    return S_OK;
}
static const void *const vt_hdl[] = {(void *)Hdl_QI, (void *)Hdl_AddRef, (void *)Hdl_Release, (void *)Hdl_Invoke};
Hdl g_hdl[5] = {{vt_hdl, 1, 0}, {vt_hdl, 1, 1}, {vt_hdl, 1, 2}, {vt_hdl, 1, 3}, {vt_hdl, 1, 4}};

static void do_navigate(NavReq *r)
{
    ICoreWebView2Environment2 *e2 = NULL;
    ICoreWebView2_2 *w2 = NULL;
    ICoreWebView2WebResourceRequest *req = NULL;
    WCHAR *wu, *wh;
    int n;
    if (!g_wv || !g_env) {
        return;
    }
    n = MultiByteToWideChar(CP_UTF8, 0, r->url, -1, NULL, 0);
    wu = (WCHAR *)malloc(n * sizeof(WCHAR));
    MultiByteToWideChar(CP_UTF8, 0, r->url, -1, wu, n);
    n = MultiByteToWideChar(CP_UTF8, 0, r->headers, -1, NULL, 0);
    wh = (WCHAR *)malloc(n * sizeof(WCHAR));
    MultiByteToWideChar(CP_UTF8, 0, r->headers, -1, wh, n);
    if (SUCCEEDED(ICoreWebView2Environment_QueryInterface(g_env, &IID_ICoreWebView2Environment2, (void **)&e2)) && e2 &&
        SUCCEEDED(ICoreWebView2_QueryInterface(g_wv, &IID_ICoreWebView2_2, (void **)&w2)) && w2 &&
        SUCCEEDED(ICoreWebView2Environment2_CreateWebResourceRequest(e2, wu, L"GET", NULL, wh, &req)) && req) {
        HRESULT hr = ICoreWebView2_2_NavigateWithWebResourceRequest(w2, req);
        wlog("navigate (with headers) %s -> 0x%08lX", r->url, (unsigned long)hr);
    } else {
        HRESULT hr = ICoreWebView2_Navigate(g_wv, wu);
        wlog("navigate (plain) %s -> 0x%08lX", r->url, (unsigned long)hr);
    }
    if (req) {
        ICoreWebView2WebResourceRequest_Release(req);
    }
    if (w2) {
        ICoreWebView2_2_Release(w2);
    }
    if (e2) {
        ICoreWebView2Environment2_Release(e2);
    }
    free(wu);
    free(wh);
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_SIZE:
        if (g_ctl) {
            RECT rc;
            GetClientRect(h, &rc);
            ICoreWebView2Controller_put_Bounds(g_ctl, rc);
        }
        return 0;
    case WM_NAVIGATE: {
        NavReq *r = (NavReq *)l;
        do_navigate(r);
        free(r->url);
        free(r->headers);
        free(r);
        return 0;
    }
    case WM_SCRIPT:
        if (g_wv) {
            ICoreWebView2_ExecuteScript(g_wv, (WCHAR *)l, NULL);
        }
        free((void *)l);
        return 0;
    case WM_ERRORUX: {
        char *m2 = (char *)l;
        wlog("error: %s", m2);
        MessageBoxA(h, m2, "Microsoft account", MB_OK | MB_ICONERROR);
        free(m2);
        if (g_exec && !g_ended) {
            g_ended = 1;
            exec_fail("0x80048842", "0x8000ffff");
        }
        return 0;
    }
    case WM_STARTEXEC: {
        HRESULT hr = CALL(g_exec, 6, F0)(g_exec); /* TokenProviderExecutor.Execute */
        wlog("Execute -> 0x%08lX", (unsigned long)hr);
        if (FAILED(hr)) {
            PostMessageW(h, WM_ERRORUX, 0, (LPARAM)_strdup("The sign-in could not be started."));
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

/* ------------------------------------------------------------------ the WebView2 runtime */
#define WEBVIEW2_URL L"https://developer.microsoft.com/microsoft-edge/webview2/"
static HMODULE webview2_loader(void)
{
    WCHAR ll[MAX_PATH], *sl;
    MultiByteToWideChar(CP_ACP, 0, g_dir, -1, ll, MAX_PATH);
    if ((sl = wcsrchr(ll, L'\\'))) {
        wcscpy(sl + 1, L"WebView2Loader.dll");
    }
    return LoadLibraryW(ll);
}
static int webview2_installed(void)
{
    typedef HRESULT(WINAPI * PVersion)(PCWSTR, WCHAR **);
    HMODULE m = webview2_loader();
    PVersion fn = m ? (PVersion)GetProcAddress(m, "GetAvailableCoreWebView2BrowserVersionString") : NULL;
    WCHAR *v = NULL;
    HRESULT hr = fn ? fn(NULL, &v) : E_NOTIMPL;
    int ok = SUCCEEDED(hr) && v && v[0];
    wlog("WebView2 runtime: 0x%08lX %ls", (unsigned long)hr, ok ? v : L"(none)");
    CoTaskMemFree(v);
    return ok;
}
static HRESULT CALLBACK webview2_dialog(HWND h, UINT msg, WPARAM wp, LPARAM lp, LONG_PTR ref)
{
    (void)wp;
    (void)ref;
    if (msg == TDN_CREATED) {
        SetForegroundWindow(h);
    } else if (msg == TDN_HYPERLINK_CLICKED) {
        ShellExecuteW(h, L"open", (const WCHAR *)lp, NULL, NULL, SW_SHOWNORMAL);
    }
    return S_OK;
}
/* the runtime is not installed: says so, with a link to Microsoft's download page */
static void webview2_missing(void)
{
    typedef HRESULT(WINAPI * PTaskDialog)(const TASKDIALOGCONFIG *, int *, int *, BOOL *);
    WCHAR shell[MAX_PATH] = L"";
    ACTCTXW ac;
    HANDLE ctx;
    ULONG_PTR cookie = 0;
    BOOL active;
    HMODULE cc;
    PTaskDialog td;
    TASKDIALOGCONFIG c;
    HRESULT hr = E_NOTIMPL;
    /* TaskDialogIndirect is in Common Controls 6: shell32's own manifest (resource 124) selects it */
    GetSystemDirectoryW(shell, MAX_PATH - 12);
    wcscat(shell, L"\\shell32.dll");
    memset(&ac, 0, sizeof ac);
    ac.cbSize = sizeof ac;
    ac.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID;
    ac.lpSource = shell;
    ac.lpResourceName = MAKEINTRESOURCEW(124);
    ctx = CreateActCtxW(&ac);
    active = ctx != INVALID_HANDLE_VALUE && ActivateActCtx(ctx, &cookie);
    cc = LoadLibraryW(L"comctl32.dll");
    td = cc ? (PTaskDialog)GetProcAddress(cc, "TaskDialogIndirect") : NULL;
    memset(&c, 0, sizeof c);
    c.cbSize = sizeof c;
    c.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    c.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    c.pszWindowTitle = L"Microsoft account";
    c.pszMainIcon = TD_WARNING_ICON;
    c.pszMainInstruction = L"Signing in needs Microsoft Edge WebView2";
    c.pszContent = L"The Microsoft account page is shown with the WebView2 runtime, which is not installed on this computer.\n\n"
                   L"<a href=\"" WEBVIEW2_URL L"\">Download WebView2 from Microsoft</a>\n\n"
                   L"Install it, then sign in again.";
    c.pfCallback = webview2_dialog;
    if (td) {
        hr = td(&c, NULL, NULL, NULL);
    }
    if (active) {
        DeactivateActCtx(0, cookie);
    }
    wlog("WebView2 is missing: the user was told (0x%08lX)", (unsigned long)hr);
    if (FAILED(hr) && MessageBoxW(NULL, L"Signing in needs Microsoft's WebView2 runtime, which is not installed on this computer.\n\n"
                                        L"Open Microsoft's download page now? Install it, then sign in again.",
                                  L"Microsoft account", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND) == IDYES) {
        ShellExecuteW(NULL, L"open", WEBVIEW2_URL, NULL, NULL, SW_SHOWNORMAL);
    }
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE pi, LPSTR cmd, int show)
{
    typedef HRESULT(WINAPI * PGetObj)(void **);
    typedef HRESULT(WINAPI * PCreateEnv)(PCWSTR, PCWSTR, void *, void *);
    HMODULE lay, rt, ldr;
    PGetObj getobj;
    void *args = NULL, *ev = NULL, *fac = NULL;
    HRESULT hr;
    WNDCLASSW wc;
    MSG msg;
    WCHAR udf[MAX_PATH], wdir[MAX_PATH], *sl;
    PCreateEnv cenv;
    (void)pi;
    (void)cmd;
    (void)show;
    GetModuleFileNameA(NULL, g_dir, MAX_PATH);
    strcpy(g_logpath, g_dir);
    if ((sl = (WCHAR *)strrchr(g_logpath, '\\'))) {
        strcpy((char *)sl + 1, "wxrmsaui.log");
    }
    wlog("start");
    rt = LoadLibraryA("api-ms-win-core-winrt-string-l1-1-0.dll");
    pHsCreate = rt ? (PHsCreate)GetProcAddress(rt, "WindowsCreateString") : NULL;
    pHsDelete = rt ? (PHsDelete)GetProcAddress(rt, "WindowsDeleteString") : NULL;
    pHsRaw = rt ? (PHsRaw)GetProcAddress(rt, "WindowsGetStringRawBuffer") : NULL;
    rt = LoadLibraryA("api-ms-win-core-winrt-l1-1-0.dll");
    pRoGetAF = rt ? (PRoGetAF)GetProcAddress(rt, "RoGetActivationFactory") : NULL;
    if (!pHsCreate || !pRoGetAF) {
        wlog("no WinRT entry points");
        return 3;
    }
    hr = rt ? ((PRoInit)GetProcAddress(rt, "RoInitialize"))(0 /* single threaded: the UI thread */) : E_FAIL;
    wlog("RoInitialize 0x%08lX", (unsigned long)hr);

    /* the objects the provider's executor gets back from the token broker (the operation's request, responses) are marshaled
       with Web.Core's own marshalers and WinTypes' proxies: bound here first */
    {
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
        typedef HRESULT(WINAPI * PPsf)(const GUID *, IUnknown **);
        static const GUID ibuf = {0x905A0FE0, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
        PPsf psf = GetModuleHandleA("wxrsys.dll") ? (PPsf)GetProcAddress(GetModuleHandleA("wxrsys.dll"), "WxrPSFactory") : NULL;
        IUnknown *pf = NULL;
        int k;
        for (k = 0; k < (int)(sizeof mc / sizeof mc[0]); k++) {
            void *cf = NULL;
            HRESULT h = CoGetClassObject(&mc[k], CLSCTX_INPROC_SERVER, NULL, &IID_IUnknown, &cf);
            wlog("bind marshaler %d: 0x%08lX", k, (unsigned long)h);
            rel(cf);
        }
        wlog("WinTypes proxies: 0x%08lX", (unsigned long)(psf ? psf(&ibuf, &pf) : E_NOTIMPL));
        rel(pf);
    }    /* the caller's args object: the provider's operation */
    lay = GetModuleHandleA("wxrsys.dll");
    getobj = lay ? (PGetObj)GetProcAddress(lay, "WxrGetActivationObject") : NULL;
    hr = getobj ? getobj(&args) : E_NOTIMPL;
    wlog("activation object: 0x%08lX %p", (unsigned long)hr, args);
    if (hr != S_OK || !args) {
        if (!webview2_installed()) {
            webview2_missing();
            return 1;
        }
        MessageBoxA(NULL, "This window is started by the token broker when an app asks for a Microsoft account.", "WXR Microsoft account", MB_OK);
        return 1;
    }
    hr = IUnknown_QueryInterface((IUnknown *)args, &IID_ActArgsWebAcct, &ev);
    wlog("IWebAccountProviderActivatedEventArgs: 0x%08lX", (unsigned long)hr);
    if (SUCCEEDED(hr)) {
        hr = CALL(ev, 6, F1)(ev, &g_op); /* get_Operation */
        wlog("get_Operation: 0x%08lX %p", (unsigned long)hr, g_op);
    }
    if (!g_op) {
        return 1;
    }
    /* what the operation is (a diagnostic): its kind, the request's accounts, prompt type and scope */
    {
        int kind = -1;
        void *tok = NULL, *req = NULL;
        static const GUID iid_tokop = {0x95C613BE, 0x2034, 0x4C38, {0x94, 0x34, 0xD2, 0x6C, 0x14, 0xB2, 0xB4, 0xB2}};
        static const GUID iid_ptr = {0x1E18778B, 0x8805, 0x454B, {0x9F, 0x11, 0x46, 0x8D, 0x2A, 0xF1, 0x09, 0x5A}};
        static const GUID iid_wtr = {0xB77B4D68, 0xADCB, 0x4673, {0xB3, 0x64, 0x0C, 0xF7, 0xB3, 0x5C, 0xAF, 0x97}};
        CALL(g_op, 6, F1)(g_op, &kind);
        wlog("operation kind %d (0 token, 1 silent, 2 add account, 3 manage, 4 delete, 5 cookies, 6 sign out)", kind);
        if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)g_op, &iid_tokop, &tok)) && tok &&
            SUCCEEDED(CALL(tok, 6, F1)(tok, &req)) && req) {
            void *pr = NULL, *accts = NULL, *cr = NULL;
            if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)req, &iid_ptr, &pr)) && pr) {
                UINT32 n = 99;
                CALL(pr, 7, F1)(pr, &accts);
                if (accts) {
                    CALL(accts, 7, F1)(accts, &n);
                }
                wlog("request: %u web account(s)", (unsigned)n);
                if (SUCCEEDED(CALL(pr, 6, F1)(pr, &cr)) && cr) {
                    void *w = NULL, *sc = NULL;
                    int pt = -1;
                    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)cr, &iid_wtr, &w)) && w) {
                        char *c;
                        CALL(w, 7, F1)(w, &sc);
                        CALL(w, 9, F1)(w, &pt);
                        c = hs_to_utf8(sc);
                        wlog("request: scope '%s', prompt type %d", c, pt);
                        free(c);
                        hs_free(sc);
                        rel(w);
                    }
                    rel(cr);
                }
                rel(accts);
                rel(pr);
            }
            rel(req);
        }
        rel(tok);
    }    /* a request that names no account is the user's "add an account" here (no chooser: see wrap_add_account) */
    {
        BOOL none = FALSE;
        void *tok = NULL, *rq = NULL, *pr = NULL, *ac = NULL;
        UINT32 n = 1;
        if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)g_op, &IID_OpTok, &tok)) && tok && SUCCEEDED(CALL(tok, 6, F1)(tok, &rq)) && rq &&
            SUCCEEDED(IUnknown_QueryInterface((IUnknown *)rq, &IID_ProvReq, &pr)) && pr && SUCCEEDED(CALL(pr, 7, F1)(pr, &ac)) && ac) {
            CALL(ac, 7, F1)(ac, &n);
            none = n == 0;
        }
        rel(ac);
        rel(pr);
        rel(rq);
        rel(tok);
        if ((none || GetEnvironmentVariableA("WXR_ADDNEW", NULL, 0)) && !GetEnvironmentVariableA("WXR_NOADDNEW", NULL, 0)) {
            void *w = wrap_add_account(g_op);
            wlog("request names no account: the provider is given an add-account request (%p)", w);
            if (w) {
                g_op = w;
            }
        }
    }    /* the provider's operation and executor */
    if (SUCCEEDED(get_factory(L"MicrosoftAccount.TokenProvider.Core.TokenBrokerOperation", &IID_TboFactory, &fac)) && fac) {
        hr = CALL(fac, 6, F2)(fac, NULL /* user */, &g_tbo); /* CreateInstance(IUser) */
        wlog("TokenBrokerOperation: 0x%08lX %p", (unsigned long)hr, g_tbo);
        rel(fac);
    }
    if (!g_tbo) {
        return 1;
    }
    CALL(g_tbo, 7, F1)(g_tbo, g_op);                        /* set_WebAccountProviderOperation */
    CALL(g_tbo, 9, F1)(g_tbo, &g_dlg[0]);                   /* set_LoadUrlInWebView */
    CALL(g_tbo, 11, F1)(g_tbo, &g_dlg[1]);                  /* set_ShowErrorUX */
    CALL(g_tbo, 13, F1)(g_tbo, &g_dlg[2]);                  /* set_StopListeningForVerificationCode */
    if (GetEnvironmentVariableA("WXR_PROMPTADD", NULL, 0)) {
        CALL(g_tbo, 21, HRESULT(__stdcall *)(void *, BOOL))(g_tbo, TRUE); /* set_PromptUserToAddAccount */
        wlog("PromptUserToAddAccount = true");
    }
    fac = NULL;
    if (SUCCEEDED(get_factory(L"MicrosoftAccount.TokenProvider.Core.TokenProviderExecutor", &IID_ExecFactory, &fac)) && fac) {
        hr = CALL(fac, 6, F2)(fac, g_tbo, &g_exec); /* CreateInstance(TokenBrokerOperation) */
        wlog("TokenProviderExecutor: 0x%08lX %p", (unsigned long)hr, g_exec);
        rel(fac);
    }
    if (!g_exec) {
        return 1;
    }
    if (!webview2_installed()) {
        webview2_missing();
        exec_fail("0x80048842", "0x80070002");
        return 1;
    }
    provider_window();

    /* the window and WebView2 */
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"WxrMsaUi";
    RegisterClassW(&wc);
    g_hwnd = CreateWindowExW(0, L"WxrMsaUi", L"Microsoft account", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 520, 720, NULL,
                             NULL, hi, NULL);
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    /* user data (cookies: the account stays known to the page): <root>\Users\<user>\msa-webview */
    {
        WCHAR user[100] = L"user", *s2;
        DWORD un = 100;
        GetUserNameW(user, &un);
        MultiByteToWideChar(CP_ACP, 0, g_dir, -1, wdir, MAX_PATH);
        if ((s2 = wcsrchr(wdir, L'\\'))) {
            *s2 = 0; /* ...\Layer */
        }
        if ((s2 = wcsrchr(wdir, L'\\'))) {
            *s2 = 0; /* the root */
        }
        _snwprintf(udf, MAX_PATH, L"%ls\\Users\\%ls\\msa-webview", wdir, user);
        CreateDirectoryW(udf, NULL);
    }
    ldr = webview2_loader();
    cenv = ldr ? (PCreateEnv)GetProcAddress(ldr, "CreateCoreWebView2EnvironmentWithOptions") : NULL;
    if (!cenv) {
        wlog("WebView2Loader.dll: not found (%lu)", GetLastError());
        exec_fail("0x80048842", "0x80070002");
        return 1;
    }
    hr = cenv(NULL, udf, NULL, &g_hdl[0]);
    wlog("CreateCoreWebView2EnvironmentWithOptions: 0x%08lX", (unsigned long)hr);
    if (FAILED(hr)) {
        MessageBoxW(g_hwnd, L"The Microsoft account page could not be opened: the WebView2 runtime did not start.\n\n"
                            L"Repair or reinstall Microsoft Edge WebView2, then sign in again.",
                    L"Microsoft account", MB_OK | MB_ICONERROR);
        exec_fail("0x80048842", "0x80070002");
        return 1;
    }
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    wlog("end");
    return 0;
}
