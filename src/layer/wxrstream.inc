/* wxrstream.inc - shcore's CreateRandomAccessStreamOverStream (Win8+): a WinRT IRandomAccessStream over a COM
   IStream; Windows.Storage's InMemoryRandomAccessStream is SHCreateMemStream + this. The async operations complete
   synchronously: the work is done when ReadAsync/WriteAsync/FlushAsync return, and a Completed handler is invoked as
   soon as it is set. */

static const GUID RS_IID_IRandomAccessStream = {
        0x905A0FE1, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
static const GUID RS_IID_IInputStream = {0x905A0FE2, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
static const GUID RS_IID_IOutputStream = {0x905A0FE6, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
static const GUID RS_IID_IClosable = {0x30D5A829, 0x7FA4, 0x4026, {0x83, 0xBB, 0xD7, 0x5B, 0xAE, 0x4E, 0xA9, 0x9E}};
static const GUID RS_IID_IBufferByteAccess = {
        0x905A0FEF, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
static const GUID RS_IID_IAsyncInfo = {0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID RS_IID_IUnknown = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID RS_IID_IInspectable = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
static const GUID RS_IID_IAgileObject = {0x94EA2B94, 0xE9CC, 0x49E0, {0xC0, 0xFF, 0xEE, 0x64, 0xCA, 0x8F, 0x5B, 0x90}};
static const GUID RS_IID_IRandomAccessStreamWithContentType = {
        0xCC254827, 0x4B3D, 0x438F, {0x92, 0x32, 0x10, 0xC7, 0x6B, 0xC7, 0xE0, 0x38}};
static const GUID RS_IID_IContentTypeProvider = {
        0x97D098A5, 0x3B99, 0x4DE9, {0x88, 0xA5, 0xE1, 0x1D, 0x2F, 0x50, 0xC7, 0x95}};
#ifndef RO_E_CLOSED
#define RO_E_CLOSED ((HRESULT)0x80000013L)
#endif
/* IIDs of the form {000000xx-0000-0000-C000-000000000046} other than the ones an object names are classic COM
   (IMarshal, ...): refused */
static int rs_classic_com(REFIID iid)
{
    static const BYTE t[8] = {0xC0, 0, 0, 0, 0, 0, 0, 0x46};
    return !memcmp(iid->Data4, t, 8) && !iid->Data2 && !iid->Data3;
}
static HRESULT WINAPI rs_iids(void *t, ULONG *n, GUID **ids)
{
    (void)t;
    if (n) {
        *n = 0;
    }
    if (ids) {
        *ids = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI rs_trust(void *t, int *l)
{
    (void)t;
    if (l) {
        *l = 0;
    }
    return S_OK;
}

/* ---- completed async operation: IAsyncOperation<T> / IAsyncOperationWithProgress<T,P> share the object; IAsyncInfo
   is a second vtable ---- generic interface IIDs are owned by the callers, so any non-classic IID is answered with
   the operation vtable. */
typedef struct {
    const void *vt_op;
    const void *vt_info;
    LONG ref;
    HRESULT hr;
    int kind; /* 0 IBuffer*, 1 UINT32, 2 boolean, 3 UINT64 */
    void *res_ptr;
    UINT32 res_u32;
    UINT64 res_u64;
} RsOp;
#define RSOP_FROM_INFO(i) ((RsOp *)((BYTE *)(i) - offsetof(RsOp, vt_info)))
static HRESULT WINAPI rsop_qi(void *t, REFIID iid, void **o)
{
    RsOp *p = (RsOp *)t;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!memcmp(iid, &RS_IID_IAsyncInfo, 16)) {
        *o = &p->vt_info;
    }
    /* the operation's own interfaces are parameterized, so their IIDs are SHA-1 (version 5) GUIDs; answering every
       non-classic IID handed the Store our vtable for another interface */
    else if (!memcmp(iid, &RS_IID_IUnknown, 16) || !memcmp(iid, &RS_IID_IInspectable, 16) ||
             !memcmp(iid, &RS_IID_IAgileObject, 16) || (!rs_classic_com(iid) && (iid->Data3 >> 12) == 5)) {
        *o = p;
    } else {
        char g[48];
        static LONG n;
        guid_str(iid, g);
        if (InterlockedIncrement(&n) <= 20) {
            slog("[stream] async operation QI %s refused", g);
        }
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&p->ref);
    return S_OK;
}
static ULONG WINAPI rsop_ar(void *t)
{
    return InterlockedIncrement(&((RsOp *)t)->ref);
}
static ULONG WINAPI rsop_rl(void *t)
{
    RsOp *p = (RsOp *)t;
    LONG r = InterlockedDecrement(&p->ref);
    if (!r) {
        if (p->res_ptr) {
            wxr_Release(p->res_ptr);
        }
        free(p);
    }
    return r;
}
static HRESULT WINAPI rsop_name(void *t, void **hs)
{
    (void)t;
    if (hs) {
        *hs = NULL;
    }
    return S_OK;
}
/* handler->Invoke(op, status): Completed 1 / Error 3 */
static HRESULT WINAPI rsop_put_completed(void *t, void *h)
{
    RsOp *p = (RsOp *)t;
    if (h) {
        winrt_completed_Invoke(h, p, SUCCEEDED(p->hr) ? 1 : 3);
    }
    return S_OK;
}
static HRESULT WINAPI rsop_get_null(void *t, void **h)
{
    (void)t;
    if (h) {
        *h = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI rsop_put_progress(void *t, void *h)
{
    (void)t;
    (void)h;
    return S_OK;
}
static HRESULT WINAPI rsop_results(void *t, void *out)
{
    RsOp *p = (RsOp *)t;
    if (!out) {
        return E_POINTER;
    }
    if (FAILED(p->hr)) {
        return p->hr;
    }
    if (p->kind == 0) {
        *(void **)out = p->res_ptr;
        if (p->res_ptr) {
            wxr_AddRef(p->res_ptr);
        }
    } else if (p->kind == 1) {
        *(UINT32 *)out = p->res_u32;
    } else if (p->kind == 3) {
        *(UINT64 *)out = p->res_u64;
    } else {
        *(boolean *)out = (boolean)(p->res_u32 != 0);
    }
    return S_OK;
}
/* IAsyncOperation<T>: put_Completed, get_Completed, GetResults; ...WithProgress<T,P>: put_Progress, get_Progress
   first */
static const void *const rsop_vt_plain[] = {
        rsop_qi, rsop_ar, rsop_rl, rs_iids, rsop_name, rs_trust, rsop_put_completed, rsop_get_null, rsop_results};
static const void *const rsop_vt_prog[] = {rsop_qi,           rsop_ar,       rsop_rl,
                                           rs_iids,           rsop_name,     rs_trust,
                                           rsop_put_progress, rsop_get_null, rsop_put_completed,
                                           rsop_get_null,     rsop_results};
static HRESULT WINAPI rsi_qi(void *t, REFIID iid, void **o)
{
    return rsop_qi(RSOP_FROM_INFO(t), iid, o);
}
static ULONG WINAPI rsi_ar(void *t)
{
    return rsop_ar(RSOP_FROM_INFO(t));
}
static ULONG WINAPI rsi_rl(void *t)
{
    return rsop_rl(RSOP_FROM_INFO(t));
}
static HRESULT WINAPI rsi_id(void *t, UINT32 *v)
{
    (void)t;
    if (v) {
        *v = 1;
    }
    return S_OK;
}
static HRESULT WINAPI rsi_status(void *t, int *v)
{
    if (v) {
        *v = SUCCEEDED(RSOP_FROM_INFO(t)->hr) ? 1 : 3;
    }
    return S_OK;
}
static HRESULT WINAPI rsi_error(void *t, HRESULT *v)
{
    if (v) {
        *v = RSOP_FROM_INFO(t)->hr;
    }
    return S_OK;
}
static HRESULT WINAPI rsi_nop(void *t)
{
    (void)t;
    return S_OK;
}
static const void *const rsop_vt_info[] = {rsi_qi, rsi_ar,     rsi_rl,    rs_iids, rsop_name, rs_trust,
                                           rsi_id, rsi_status, rsi_error, rsi_nop, rsi_nop};
static HRESULT rsop_make(int progress, int kind, HRESULT hr, void *res_ptr, UINT32 res_u32, void **o)
{
    RsOp *p = (RsOp *)calloc(1, sizeof *p);
    if (!p) {
        if (res_ptr) {
            wxr_Release(res_ptr);
        }
        return E_OUTOFMEMORY;
    }
    p->vt_op = progress ? (const void *)rsop_vt_prog : (const void *)rsop_vt_plain;
    p->vt_info = rsop_vt_info;
    p->ref = 1;
    p->hr = hr;
    p->kind = kind;
    p->res_ptr = res_ptr;
    p->res_u32 = res_u32;
    *o = p;
    return S_OK;
}

/* ---- the stream: one object, four vtables (IRandomAccessStream, IInputStream, IOutputStream, IClosable) ---- every
   wrapper keeps its own position over a shared IStream (seek + read under one lock): Win7's file stream Clone is not
   independent, and Media Foundation's reads then ignored their positions. */
typedef struct {
    const void *vt_ras, *vt_in, *vt_out, *vt_cl, *vt_ct;
    LONG ref;
    IStream *s;
    UINT64 pos;
} RsStream;
static SRWLOCK g_rs_lock = SRWLOCK_INIT;
#define RS_FROM(i, f) ((RsStream *)((BYTE *)(i) - offsetof(RsStream, f)))
static HRESULT rs_new(IStream *s, void **o);
static HRESULT rs_qi_(RsStream *r, REFIID iid, void **o)
{
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!memcmp(iid, &RS_IID_IRandomAccessStream, 16) || !memcmp(iid, &RS_IID_IUnknown, 16) ||
        !memcmp(iid, &RS_IID_IInspectable, 16) || !memcmp(iid, &RS_IID_IAgileObject, 16)) {
        *o = &r->vt_ras;
    } else if (!memcmp(iid, &RS_IID_IInputStream, 16)) {
        *o = &r->vt_in;
    } else if (!memcmp(iid, &RS_IID_IOutputStream, 16)) {
        *o = &r->vt_out;
    } else if (!memcmp(iid, &RS_IID_IClosable, 16)) {
        *o = &r->vt_cl;
    }
    /* no methods of its own (requires IRandomAccessStream, IContentTypeProvider ...) */
    else if (!memcmp(iid, &RS_IID_IRandomAccessStreamWithContentType, 16)) {
        *o = &r->vt_ras;
    } else if (!memcmp(iid, &RS_IID_IContentTypeProvider, 16)) {
        *o = &r->vt_ct;
    }
    /* the COM stream underneath (Media Foundation's byte stream reads it directly) */
    else if (!memcmp(iid, "\x0c\0\0\0\0\0\0\0\xC0\0\0\0\0\0\0\x46", 16) && r->s) {
        r->s->lpVtbl->AddRef(r->s);
        *o = r->s;
        return S_OK;
    } else {
        char g[48];
        guid_str(iid, g);
        if ((iid->Data3 >> 12) != 5 && memcmp(&iid->Data2, "\0\0\0\0\xC0\0\0\0\0\0\0\x46", 12)) {
            slog("[stream] RandomAccessStream QI %s refused", g);
        }
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&r->ref);
    return S_OK;
}
static ULONG rs_rl_(RsStream *r)
{
    LONG n = InterlockedDecrement(&r->ref);
    if (!n) {
        if (r->s) {
            r->s->lpVtbl->Release(r->s);
        }
        free(r);
    }
    return n;
}
#define RS_IUNK(f, pre)                                           \
    static HRESULT WINAPI pre##_qi(void *t, REFIID iid, void **o) \
    {                                                             \
        return rs_qi_(RS_FROM(t, f), iid, o);                     \
    }                                                             \
    static ULONG WINAPI pre##_ar(void *t)                         \
    {                                                             \
        return InterlockedIncrement(&RS_FROM(t, f)->ref);         \
    }                                                             \
    static ULONG WINAPI pre##_rl(void *t)                         \
    {                                                             \
        return rs_rl_(RS_FROM(t, f));                             \
    }
RS_IUNK(vt_ras, rsa)
RS_IUNK(vt_in, rsn)
RS_IUNK(vt_out, rso)
RS_IUNK(vt_cl, rsc)
RS_IUNK(vt_ct, rst)
static HRESULT WINAPI rs_name(void *t, void **hs)
{
    (void)t;
    if (!hs || !hs_init()) {
        return E_FAIL;
    }
    return p_create(L"Windows.Storage.Streams.RandomAccessStream", 41, hs);
}
static HRESULT rs_seek(IStream *s, UINT64 pos)
{
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)pos;
    return s ? s->lpVtbl->Seek(s, li, STREAM_SEEK_SET, NULL) : RO_E_CLOSED;
}
static HRESULT WINAPI rsa_get_size(void *t, UINT64 *v)
{
    RsStream *r = RS_FROM(t, vt_ras);
    STATSTG st;
    HRESULT hr;
    if (!v) {
        return E_POINTER;
    }
    if (!r->s) {
        return RO_E_CLOSED;
    }
    memset(&st, 0, sizeof st);
    hr = r->s->lpVtbl->Stat(r->s, &st, STATFLAG_NONAME);
    *v = st.cbSize.QuadPart;
    return hr;
}
static HRESULT WINAPI rsa_put_size(void *t, UINT64 v)
{
    RsStream *r = RS_FROM(t, vt_ras);
    ULARGE_INTEGER u;
    u.QuadPart = v;
    return r->s ? r->s->lpVtbl->SetSize(r->s, u) : RO_E_CLOSED;
}
static HRESULT rs_clone_at(RsStream *r, UINT64 pos, const GUID *iid, void **o)
{
    void *n = NULL;
    HRESULT hr;
    RsStream *c;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!r->s) {
        return RO_E_CLOSED;
    }
    if (FAILED(hr = rs_new(r->s, &n))) {
        return hr; /* same IStream, own position */
    }
    c = (RsStream *)((BYTE *)n - offsetof(RsStream, vt_ras));
    c->pos = pos;
    hr = rs_qi_(c, iid, o);
    rs_rl_(c);
    return hr;
}
static HRESULT WINAPI rsa_input_at(void *t, UINT64 pos, void **o)
{
    return rs_clone_at(RS_FROM(t, vt_ras), pos, &RS_IID_IInputStream, o);
}
static HRESULT WINAPI rsa_output_at(void *t, UINT64 pos, void **o)
{
    return rs_clone_at(RS_FROM(t, vt_ras), pos, &RS_IID_IOutputStream, o);
}
static HRESULT WINAPI rsa_get_pos(void *t, UINT64 *v)
{
    RsStream *r = RS_FROM(t, vt_ras);
    if (!v) {
        return E_POINTER;
    }
    if (!r->s) {
        return RO_E_CLOSED;
    }
    *v = r->pos;
    return S_OK;
}
static HRESULT WINAPI rsa_seek(void *t, UINT64 pos)
{
    RsStream *r = RS_FROM(t, vt_ras);
    if (!r->s) {
        return RO_E_CLOSED;
    }
    r->pos = pos;
    return S_OK;
}
/* clones start at 0 */
static HRESULT WINAPI rsa_clone(void *t, void **o)
{
    return rs_clone_at(RS_FROM(t, vt_ras), 0, &RS_IID_IRandomAccessStream, o);
}
static HRESULT WINAPI rsa_true(void *t, boolean *v)
{
    (void)t;
    if (v) {
        *v = 1;
    }
    return S_OK;
}
/* IInputStream::ReadAsync(buffer, count, options, op): reads straight into the caller's buffer, which is the
   operation's result */
WXR_INLINE HRESULT buffer_get_Capacity(void *buf, UINT32 *capacity)
{
    return WXR_SLOT(buf, 6, HRESULT(WINAPI *)(void *, UINT32 *))(buf, capacity);
}
WXR_INLINE HRESULT buffer_get_Length(void *buf, UINT32 *length)
{
    return WXR_SLOT(buf, 7, HRESULT(WINAPI *)(void *, UINT32 *))(buf, length);
}
WXR_INLINE HRESULT buffer_put_Length(void *buf, UINT32 length)
{
    return WXR_SLOT(buf, 8, HRESULT(WINAPI *)(void *, UINT32))(buf, length);
}
WXR_INLINE HRESULT buffer_access_Buffer(void *acc, BYTE **data)
{
    return WXR_SLOT(acc, 3, HRESULT(WINAPI *)(void *, BYTE **))(acc, data);
}
static HRESULT WINAPI rsn_read(void *t, void *buf, UINT32 count, int opts, void **op)
{
    RsStream *r = RS_FROM(t, vt_in);
    void *acc = NULL;
    BYTE *data = NULL;
    UINT32 cap = 0;
    ULONG got = 0;
    HRESULT hr;
    (void)opts;
    if (!buf || !op) {
        return E_POINTER;
    }
    *op = NULL;
    if (!r->s) {
        return RO_E_CLOSED;
    }
    buffer_get_Capacity(buf, &cap);
    if (count > cap) {
        count = cap;
    }
    if (FAILED(hr = wxr_QueryInterface(buf, &RS_IID_IBufferByteAccess, &acc))) {
        slog("[stream] ReadAsync: buffer has no IBufferByteAccess 0x%08lX", (unsigned long)hr);
        return hr;
    }
    hr = buffer_access_Buffer(acc, &data);
    wxr_Release(acc);
    if (SUCCEEDED(hr) && count) {
        AcquireSRWLockExclusive(&g_rs_lock);
        hr = rs_seek(r->s, r->pos);
        if (SUCCEEDED(hr)) {
            hr = r->s->lpVtbl->Read(r->s, data, count, &got);
        }
        if (hr == S_FALSE) {
            hr = S_OK;
        }
        if (SUCCEEDED(hr)) {
            r->pos += got;
        }
        ReleaseSRWLockExclusive(&g_rs_lock);
    } else if (FAILED(hr)) {
        slog("[stream] ReadAsync: IBufferByteAccess::Buffer 0x%08lX", (unsigned long)hr);
    }
    /* IBuffer::put_Length */
    if (SUCCEEDED(hr)) {
        buffer_put_Length(buf, (UINT32)got);
    }
    {
        static LONG n;
        if (InterlockedIncrement(&n) <= 400) {
            LARGE_INTEGER z;
            ULARGE_INTEGER p;
            z.QuadPart = 0;
            p.QuadPart = 0;
            r->s->lpVtbl->Seek(r->s, z, STREAM_SEEK_CUR, &p);
            slog("[stream] ReadAsync(count %u, cap %u) -> got %lu hr 0x%08lX, now at %llu, first %02X %02X %02X %02X",
                 count, cap, got, (unsigned long)hr, (unsigned long long)p.QuadPart, got > 0 ? data[0] : 0,
                 got > 1 ? data[1] : 0, got > 2 ? data[2] : 0, got > 3 ? data[3] : 0);
        }
    }
    wxr_AddRef(buf);
    return rsop_make(1, 0, hr, buf, 0, op);
}
/* IOutputStream::WriteAsync(buffer, op) -> bytes written; FlushAsync(op) -> true */
static HRESULT WINAPI rso_write(void *t, void *buf, void **op)
{
    RsStream *r = RS_FROM(t, vt_out);
    void *acc = NULL;
    BYTE *data = NULL;
    UINT32 len = 0;
    ULONG put = 0;
    HRESULT hr;
    if (!buf || !op) {
        return E_POINTER;
    }
    *op = NULL;
    if (!r->s) {
        return RO_E_CLOSED;
    }
    buffer_get_Length(buf, &len);
    if (FAILED(hr = wxr_QueryInterface(buf, &RS_IID_IBufferByteAccess, &acc))) {
        return hr;
    }
    hr = buffer_access_Buffer(acc, &data);
    wxr_Release(acc);
    if (SUCCEEDED(hr) && len) {
        AcquireSRWLockExclusive(&g_rs_lock);
        hr = rs_seek(r->s, r->pos);
        if (SUCCEEDED(hr)) {
            hr = r->s->lpVtbl->Write(r->s, data, len, &put);
        }
        if (SUCCEEDED(hr)) {
            r->pos += put;
        }
        ReleaseSRWLockExclusive(&g_rs_lock);
    }
    return rsop_make(1, 1, hr, NULL, (UINT32)put, op);
}
static HRESULT WINAPI rso_flush(void *t, void **op)
{
    RsStream *r = RS_FROM(t, vt_out);
    HRESULT hr;
    if (!op) {
        return E_POINTER;
    }
    *op = NULL;
    if (!r->s) {
        return RO_E_CLOSED;
    }
    hr = r->s->lpVtbl->Commit(r->s, STGC_DEFAULT);
    if (hr == E_NOTIMPL) {
        hr = S_OK;
    }
    return rsop_make(0, 2, hr, NULL, SUCCEEDED(hr), op);
}
static HRESULT WINAPI rsc_close(void *t)
{
    RsStream *r = RS_FROM(t, vt_cl);
    IStream *s = (IStream *)InterlockedExchangePointer((void **)&r->s, NULL);
    if (s) {
        s->lpVtbl->Release(s);
    }
    return S_OK;
}
static const void *const rs_vt_ras[] = {rsa_qi,      rsa_ar,       rsa_rl,       rs_iids,      rs_name,
                                        rs_trust,    rsa_get_size, rsa_put_size, rsa_input_at, rsa_output_at,
                                        rsa_get_pos, rsa_seek,     rsa_clone,    rsa_true,     rsa_true};
static const void *const rs_vt_in[] = {rsn_qi, rsn_ar, rsn_rl, rs_iids, rs_name, rs_trust, rsn_read};
static const void *const rs_vt_out[] = {rso_qi, rso_ar, rso_rl, rs_iids, rs_name, rs_trust, rso_write, rso_flush};
static const void *const rs_vt_cl[] = {rsc_qi, rsc_ar, rsc_rl, rs_iids, rs_name, rs_trust, rsc_close};
/* IContentTypeProvider::get_ContentType: from the file name's extension (registry "Content Type", then a short list
   Win7 lacks), else application/octet-stream. StorageFile.OpenReadAsync promises an
   IRandomAccessStreamWithContentType. */
static HRESULT WINAPI rst_type(void *t, void **hs)
{
    RsStream *r = RS_FROM(t, vt_ct);
    STATSTG st;
    WCHAR ct[96] = L"application/octet-stream";
    const WCHAR *ext = NULL;
    static const WCHAR *const known[][2] = {{L".flac", L"audio/flac"},      {L".ogg", L"audio/ogg"},
                                            {L".opus", L"audio/ogg"},       {L".m4a", L"audio/mp4"},
                                            {L".mka", L"audio/x-matroska"}, {L".mkv", L"video/x-matroska"}};
    if (!hs || !hs_init()) {
        return E_POINTER;
    }
    *hs = NULL;
    memset(&st, 0, sizeof st);
    if (r->s && SUCCEEDED(r->s->lpVtbl->Stat(r->s, &st, STATFLAG_DEFAULT)) && st.pwcsName) {
        ext = wcsrchr(st.pwcsName, L'.');
    }
    if (ext) {
        DWORD cb = sizeof ct;
        unsigned k;
        int got = 0;
        WCHAR tmp[96];
        for (k = 0; k < sizeof known / sizeof known[0]; k++) {
            if (!lstrcmpiW(ext, known[k][0])) {
                lstrcpynW(ct, known[k][1], 96);
                got = 1;
                break;
            }
        }
        if (!got &&
            RegGetValueW(HKEY_CLASSES_ROOT, ext, L"Content Type", RRF_RT_REG_SZ, NULL, tmp, &cb) == ERROR_SUCCESS) {
            lstrcpynW(ct, tmp, 96);
        }
    }
    if (st.pwcsName) {
        CoTaskMemFree(st.pwcsName);
    }
    return p_create(ct, (UINT32)lstrlenW(ct), hs);
}
static const void *const rs_vt_ct[] = {rst_qi, rst_ar, rst_rl, rs_iids, rs_name, rs_trust, rst_type};
/* returns the IRandomAccessStream face with one reference */
static HRESULT rs_new(IStream *s, void **o)
{
    RsStream *r = (RsStream *)calloc(1, sizeof *r);
    if (!r) {
        return E_OUTOFMEMORY;
    }
    r->vt_ras = rs_vt_ras;
    r->vt_in = rs_vt_in;
    r->vt_out = rs_vt_out;
    r->vt_cl = rs_vt_cl;
    r->vt_ct = rs_vt_ct;
    r->ref = 1;
    r->s = s;
    s->lpVtbl->AddRef(s);
    /* starts where the stream is */
    {
        LARGE_INTEGER z;
        ULARGE_INTEGER p;
        z.QuadPart = 0;
        p.QuadPart = 0;
        if (SUCCEEDED(s->lpVtbl->Seek(s, z, STREAM_SEEK_CUR, &p))) {
            r->pos = p.QuadPart;
        }
    }
    *o = &r->vt_ras;
    return S_OK;
}
/* HRESULT CreateRandomAccessStreamOverStream(IStream *, BSOS_OPTIONS, REFIID, void **): options
   (BSOS_PREFERDESTINATIONSTREAM) do not matter here */
__declspec(dllexport) HRESULT WINAPI CreateRandomAccessStreamOverStream(IStream *s, int opts, REFIID iid, void **o)
{
    void *n = NULL;
    HRESULT hr;
    (void)opts;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!s) {
        return E_INVALIDARG;
    }
    if (FAILED(hr = rs_new(s, &n))) {
        return hr;
    }
    hr = rs_qi_(RS_FROM(n, vt_ras), iid, o);
    rs_rl_(RS_FROM(n, vt_ras));
    return hr;
}
/* HRESULT CreateRandomAccessStreamOnFile(PCWSTR path, FileAccessMode mode, REFIID, void **): mode 0 Read, 1
   ReadWrite (opens or creates, no truncation - Windows.Storage sets Size itself). A Win7 shlwapi file stream wrapped
   like any other IStream. */
__declspec(dllexport) HRESULT WINAPI CreateRandomAccessStreamOnFile(LPCWSTR path, DWORD mode, REFIID iid, void **o)
{
    typedef HRESULT(WINAPI * PSF)(LPCWSTR, DWORD, DWORD, BOOL, IStream *, IStream **);
    static PSF sf;
    IStream *st = NULL;
    HRESULT hr;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!path) {
        return E_INVALIDARG;
    }
    if (!sf) {
        sf = (PSF)GetProcAddress(LoadLibraryA("shlwapi.dll"), "SHCreateStreamOnFileEx");
    }
    if (!sf) {
        return E_NOTIMPL;
    }
    /* ReadWrite: open the existing file, else create it (fCreate=TRUE without STGM_CREATE fails on an existing file:
       0x80070050) */
    if (mode) {
        hr = sf(path, STGM_READWRITE | STGM_SHARE_DENY_NONE, FILE_ATTRIBUTE_NORMAL, FALSE, NULL, &st);
        if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) {
            hr = sf(path, STGM_READWRITE | STGM_SHARE_DENY_NONE, FILE_ATTRIBUTE_NORMAL, TRUE, NULL, &st);
        }
    } else {
        hr = sf(path, STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, NULL, &st);
    }
    if (SUCCEEDED(hr)) {
        hr = CreateRandomAccessStreamOverStream(st, 0, iid, o);
        st->lpVtbl->Release(st);
    }
    slog("[stream] CreateRandomAccessStreamOnFile(%ls, mode %lu) -> 0x%08lX", path, (unsigned long)mode,
         (unsigned long)hr);
    return hr;
}
/* shcore #100 SHManagedCreateStreamOnFile(path, grfMode, attributes, fCreate, IStream *template, DWORD flags,
   IStream **out): SHCreateStreamOnFileEx plus a flags DWORD (windows.storage passes 7 arguments). Win10 shcore's own
   needs an oplock provider Win7 lacks, so the loader binds this one (forced list). */
__declspec(dllexport) HRESULT WINAPI SHManagedCreateStreamOnFile(LPCWSTR path, DWORD mode, DWORD attrs, BOOL create,
                                                                 IStream *tmpl, DWORD flags, IStream **out)
{
    typedef HRESULT(WINAPI * PSF)(LPCWSTR, DWORD, DWORD, BOOL, IStream *, IStream **);
    static PSF sf;
    HRESULT hr;
    (void)flags;
    (void)tmpl;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!sf) {
        sf = (PSF)GetProcAddress(LoadLibraryA("shlwapi.dll"), "SHCreateStreamOnFileEx");
    }
    if (!sf) {
        return E_NOTIMPL;
    }
    /* read-only opens share everything: Win10 asks "deny write" and relies on oplocks to step aside, which Win7 has
       no provider for here (reading tags of the playing track failed) */
    if ((mode & 3) == STGM_READ && !create) {
        mode = (mode & ~0x70u) | STGM_SHARE_DENY_NONE;
    }
    /* STGM_TRANSACTED (property handlers writing tags): Win7's SHCreateStreamOnFileEx accepts the flag and then
       refuses Commit (STG_E_ACCESSDENIED). Writes go straight to the file instead (the FLAC handler rewrites in
       place). */
    else if ((mode & 3) != STGM_READ && (mode & STGM_TRANSACTED)) {
        mode &= ~(DWORD)STGM_TRANSACTED;
        {
            static LONG n;
            if (InterlockedIncrement(&n) <= 5) {
                slog("[stream] SHManagedCreateStreamOnFile(%ls): transacted write -> direct", path ? path : L"?");
            }
        }
    }
    hr = sf(path, mode, attrs, create, NULL, out);
    {
        static LONG n;
        if (InterlockedIncrement(&n) <= 20 || FAILED(hr)) {
            slog("[stream] SHManagedCreateStreamOnFile(%ls, mode 0x%lx) -> 0x%08lX", path ? path : L"?", mode,
                 (unsigned long)hr);
        }
    }
    return hr;
}
/* shcore #115 (named via ordmap): as above, with the access mode as the first DWORD of an options struct (the rest
   is ignored here) */
__declspec(dllexport) HRESULT WINAPI CreateRandomAccessStreamOnFileWithOptions(LPCWSTR path, const DWORD *opts,
                                                                               REFIID iid, void **o)
{
    return CreateRandomAccessStreamOnFile(path, opts ? opts[0] : 0, iid, o);
}
/* A COM IStream over a foreign WinRT IRandomAccessStream (App Installer's HTTP range stream for a remote bundle,
   handed to AppxPackaging; the in-memory streams Photos copies its thumbnails into): Read is IInputStream::ReadAsync at
   the stream's position, waited for with COM pumping, and Write is IOutputStream::WriteAsync; Seek, Stat and SetSize go
   to the stream; Clone wraps CloneStream. Buffers are Win10's Windows.Storage.Streams.Buffer. Each adapter keeps its own position and seeks the stream to it before reading (OPC
   clones the stream per range and relies on the clone keeping the position it was cloned at). */
__declspec(dllexport) HRESULT WINAPI RoGetActivationFactory(void *hs, const GUID *iid, void **out);
static const GUID FS_IID_IStream = {0x0000000C, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID FS_IID_ISequentialStream = {0x0C733A30, 0x2A1C, 0x11CE, {0xAD, 0xE5, 0x00, 0xAA, 0x00, 0x44, 0x77, 0x3D}};
static const GUID FS_IID_IBufferFactory = {0x71AF914D, 0xC10F, 0x484B, {0xBC, 0x50, 0x14, 0xBC, 0x62, 0x3B, 0x3A, 0x27}};
typedef struct {
    IStreamVtbl *lpVtbl;
    LONG ref;
    IUnknown *ras; /* IRandomAccessStream */
    IUnknown *in;  /* its IInputStream */
    IUnknown *bf;  /* IBufferFactory */
    UINT64 pos;    /* this IStream's own seek pointer: App Installer's CloneStream shares the position */
    SRWLOCK lk;
} FsStream;
static HRESULT fs_wrap(IUnknown *ras, REFIID iid, void **o);
/* waits for a WinRT async operation; COM calls are pumped meanwhile (the stream may complete on this apartment) */
static HRESULT fs_wait(void *op)
{
    void *info = NULL;
    HANDLE ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    HRESULT hr = wxr_QueryInterface(op, &RS_IID_IAsyncInfo, &info);
    int status = 0;
    DWORD idx, t0 = GetTickCount();
    if (FAILED(hr)) {
        if (ev) {
            CloseHandle(ev);
        }
        return hr;
    }
    for (;;) {
        /* IAsyncInfo::get_Status: 0 started, 1 completed, 2 canceled, 3 error */
        if (FAILED(hr = WXR_SLOT(info, 7, HRESULT(WINAPI *)(void *, int *))(info, &status)) || status) {
            break;
        }
        if (ev) {
            CoWaitForMultipleHandles(0, GetTickCount() - t0 < 50 ? 0 : 1, 1, &ev, &idx);
        } else {
            Sleep(1);
        }
    }
    if (SUCCEEDED(hr) && status != 1) {
        HRESULT e = E_FAIL;
        WXR_SLOT(info, 8, HRESULT(WINAPI *)(void *, HRESULT *))(info, &e);
        hr = status == 2 ? HRESULT_FROM_WIN32(ERROR_CANCELLED) : (FAILED(e) ? e : E_FAIL);
    }
    wxr_Release(info);
    if (ev) {
        CloseHandle(ev);
    }
    return hr;
}
/* Windows.Storage.Streams.Buffer's IBufferFactory */
static HRESULT buffer_factory(void **bf)
{
    typedef HRESULT(WINAPI * PCreate)(const WCHAR *, UINT32, void **);
    typedef HRESULT(WINAPI * PDelete)(void *);
    static PCreate cs;
    static PDelete ds;
    static const WCHAR cls[] = L"Windows.Storage.Streams.Buffer";
    void *hs = NULL;
    HRESULT hr;
    *bf = NULL;
    if (!cs) {
        HMODULE m = LoadLibraryA("api-ms-win-core-winrt-string-l1-1-0.dll");
        ds = m ? (PDelete)GetProcAddress(m, "WindowsDeleteString") : NULL;
        cs = m ? (PCreate)GetProcAddress(m, "WindowsCreateString") : NULL;
    }
    if (!cs || !ds) {
        return E_NOTIMPL;
    }
    if (SUCCEEDED(hr = cs(cls, (UINT32)(sizeof cls / sizeof cls[0] - 1), &hs))) {
        hr = RoGetActivationFactory(hs, &FS_IID_IBufferFactory, bf);
        ds(hs);
    }
    return hr;
}
/* one IInputStream::ReadAsync of up to want bytes, waited for (bf: buffer_factory); *got = 0 at the end */
static HRESULT in_read(void *in, void *bf, void *pv, UINT32 want, UINT32 *got)
{
    void *buf = NULL, *op = NULL, *res = NULL, *acc = NULL;
    BYTE *data = NULL;
    UINT32 len = 0;
    HRESULT hr;
    *got = 0;
    /* IBufferFactory::Create(capacity) */
    if (FAILED(hr = WXR_SLOT(bf, 6, HRESULT(WINAPI *)(void *, UINT32, void **))(bf, want, &buf))) {
        return hr;
    }
    /* IInputStream::ReadAsync(buffer, count, InputStreamOptions.None) */
    hr = WXR_SLOT(in, 6, HRESULT(WINAPI *)(void *, void *, UINT32, int, void **))(in, buf, want, 0, &op);
    if (SUCCEEDED(hr) && SUCCEEDED(hr = fs_wait(op))) {
        /* IAsyncOperationWithProgress<IBuffer, UINT32>::GetResults */
        hr = WXR_SLOT(op, 10, HRESULT(WINAPI *)(void *, void **))(op, &res);
    }
    if (SUCCEEDED(hr) && res && SUCCEEDED(hr = buffer_get_Length(res, &len)) && len &&
        SUCCEEDED(hr = wxr_QueryInterface(res, &RS_IID_IBufferByteAccess, &acc)) &&
        SUCCEEDED(hr = buffer_access_Buffer(acc, &data))) {
        *got = len > want ? want : len;
        memcpy(pv, data, *got);
    }
    if (acc) {
        wxr_Release(acc);
    }
    if (res) {
        wxr_Release(res);
    }
    if (op) {
        wxr_Release(op);
    }
    wxr_Release(buf);
    return hr;
}
/* one IOutputStream::WriteAsync of cb bytes, waited for (bf: buffer_factory) */
static HRESULT out_write(void *out, void *bf, const void *pv, UINT32 cb, UINT32 *put)
{
    void *buf = NULL, *op = NULL, *acc = NULL;
    BYTE *data = NULL;
    HRESULT hr;
    *put = 0;
    /* IBufferFactory::Create(capacity) */
    if (FAILED(hr = WXR_SLOT(bf, 6, HRESULT(WINAPI *)(void *, UINT32, void **))(bf, cb, &buf))) {
        return hr;
    }
    if (SUCCEEDED(hr = wxr_QueryInterface(buf, &RS_IID_IBufferByteAccess, &acc)) &&
        SUCCEEDED(hr = buffer_access_Buffer(acc, &data))) {
        memcpy(data, pv, cb);
        hr = buffer_put_Length(buf, cb);
    }
    /* IOutputStream::WriteAsync(buffer) */
    if (SUCCEEDED(hr) && SUCCEEDED(hr = WXR_SLOT(out, 6, HRESULT(WINAPI *)(void *, void *, void **))(out, buf, &op)) &&
        SUCCEEDED(hr = fs_wait(op))) {
        /* IAsyncOperationWithProgress<UINT32, UINT32>::GetResults */
        hr = WXR_SLOT(op, 10, HRESULT(WINAPI *)(void *, UINT32 *))(op, put);
    }
    if (*put > cb) {
        *put = cb;
    }
    if (op) {
        wxr_Release(op);
    }
    if (acc) {
        wxr_Release(acc);
    }
    wxr_Release(buf);
    return hr;
}
static HRESULT STDMETHODCALLTYPE fs_qi(IStream *t, REFIID iid, void **o)
{
    if (!o) {
        return E_POINTER;
    }
    if (IsEqualGUID(iid, &RS_IID_IUnknown) || IsEqualGUID(iid, &FS_IID_IStream) ||
        IsEqualGUID(iid, &FS_IID_ISequentialStream)) {
        *o = t;
        t->lpVtbl->AddRef(t);
        return S_OK;
    }
    *o = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE fs_ar(IStream *t)
{
    return (ULONG)InterlockedIncrement(&((FsStream *)t)->ref);
}
static ULONG STDMETHODCALLTYPE fs_rl(IStream *t)
{
    FsStream *f = (FsStream *)t;
    LONG r = InterlockedDecrement(&f->ref);
    if (!r) {
        f->bf->lpVtbl->Release(f->bf);
        f->in->lpVtbl->Release(f->in);
        f->ras->lpVtbl->Release(f->ras);
        free(f);
    }
    return (ULONG)r;
}
static HRESULT STDMETHODCALLTYPE fs_read(IStream *t, void *pv, ULONG cb, ULONG *pcb)
{
    FsStream *f = (FsStream *)t;
    ULONG done = 0;
    HRESULT hr = S_OK;
    if (!pv && cb) {
        return STG_E_INVALIDPOINTER;
    }
    AcquireSRWLockExclusive(&f->lk);
    /* IRandomAccessStream::Seek */
    hr = WXR_SLOT(f->ras, 11, HRESULT(WINAPI *)(void *, UINT64))(f->ras, f->pos);
    while (SUCCEEDED(hr) && done < cb) {
        UINT32 want = cb - done > 0x100000 ? 0x100000 : cb - done, got = 0;
        hr = in_read(f->in, f->bf, (BYTE *)pv + done, want, &got);
        done += got;
        if (!got) {
            break;
        }
    }
    f->pos += done;
    ReleaseSRWLockExclusive(&f->lk);
    if (pcb) {
        *pcb = done;
    }
    if (FAILED(hr)) {
        slog("[stream] foreign stream Read(%lu) -> %lu bytes 0x%08lX, now at %llu", cb, done, (unsigned long)hr,
             (unsigned long long)f->pos);
    }
    if (FAILED(hr)) {
        return done ? S_OK : hr;
    }
    return done < cb ? S_FALSE : S_OK;
}
static int fs_can_write(FsStream *f)
{
    BYTE can = 0;
    /* IRandomAccessStream::get_CanWrite */
    return SUCCEEDED(WXR_SLOT(f->ras, 14, HRESULT(WINAPI *)(void *, BYTE *))(f->ras, &can)) && can;
}
static HRESULT STDMETHODCALLTYPE fs_write(IStream *t, const void *pv, ULONG cb, ULONG *pcb)
{
    FsStream *f = (FsStream *)t;
    ULONG done = 0;
    void *out = NULL;
    HRESULT hr;
    if (pcb) {
        *pcb = 0;
    }
    if (!pv && cb) {
        return STG_E_INVALIDPOINTER;
    }
    if (!fs_can_write(f)) {
        return STG_E_ACCESSDENIED;
    }
    AcquireSRWLockExclusive(&f->lk);
    /* IRandomAccessStream::GetOutputStreamAt */
    hr = WXR_SLOT(f->ras, 9, HRESULT(WINAPI *)(void *, UINT64, void **))(f->ras, f->pos, &out);
    while (SUCCEEDED(hr) && done < cb) {
        UINT32 want = cb - done > 0x100000 ? 0x100000 : cb - done, put = 0;
        hr = out_write(out, f->bf, (const BYTE *)pv + done, want, &put);
        done += put;
        if (SUCCEEDED(hr) && !put) {
            hr = STG_E_MEDIUMFULL;
        }
    }
    if (out) {
        wxr_Release(out);
    }
    f->pos += done;
    ReleaseSRWLockExclusive(&f->lk);
    if (pcb) {
        *pcb = done;
    }
    if (FAILED(hr)) {
        slog("[stream] foreign stream Write(%lu) -> %lu bytes 0x%08lX, now at %llu", cb, done, (unsigned long)hr,
             (unsigned long long)f->pos);
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE fs_seek(IStream *t, LARGE_INTEGER move, DWORD origin, ULARGE_INTEGER *np)
{
    FsStream *f = (FsStream *)t;
    UINT64 base = 0, size = 0;
    LONGLONG to;
    HRESULT hr = S_OK;
    AcquireSRWLockExclusive(&f->lk);
    if (origin == STREAM_SEEK_CUR) {
        base = f->pos;
    } else if (origin == STREAM_SEEK_END) {
        /* get_Size */
        hr = WXR_SLOT(f->ras, 6, HRESULT(WINAPI *)(void *, UINT64 *))(f->ras, &size);
        base = size;
    } else if (origin != STREAM_SEEK_SET) {
        hr = STG_E_INVALIDFUNCTION;
    }
    to = (LONGLONG)base + move.QuadPart;
    if (SUCCEEDED(hr) && to < 0) {
        hr = STG_E_INVALIDFUNCTION;
    }
    if (SUCCEEDED(hr)) {
        f->pos = (UINT64)to;
    }
    ReleaseSRWLockExclusive(&f->lk);
    if (FAILED(hr)) {
        slog("[stream] foreign stream Seek(%lld, origin %lu) base %llu -> %lld 0x%08lX", move.QuadPart, origin,
             (unsigned long long)base, to, (unsigned long)hr);
    }
    if (SUCCEEDED(hr) && np) {
        np->QuadPart = (ULONGLONG)to;
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE fs_setsize(IStream *t, ULARGE_INTEGER size)
{
    FsStream *f = (FsStream *)t;
    return WXR_SLOT(f->ras, 7, HRESULT(WINAPI *)(void *, UINT64))(f->ras, size.QuadPart);
}
static HRESULT STDMETHODCALLTYPE fs_copyto(IStream *t, IStream *dst, ULARGE_INTEGER cb, ULARGE_INTEGER *pr,
                                           ULARGE_INTEGER *pw)
{
    BYTE buf[65536];
    ULONGLONG total = 0, written = 0;
    HRESULT hr = S_OK;
    while (total < cb.QuadPart) {
        ULONG want = (ULONG)(cb.QuadPart - total < sizeof buf ? cb.QuadPart - total : sizeof buf), got = 0, put = 0;
        if (FAILED(hr = fs_read(t, buf, want, &got)) || !got) {
            break;
        }
        total += got;
        if (FAILED(hr = dst->lpVtbl->Write(dst, buf, got, &put))) {
            break;
        }
        written += put;
    }
    if (pr) {
        pr->QuadPart = total;
    }
    if (pw) {
        pw->QuadPart = written;
    }
    return FAILED(hr) ? hr : S_OK;
}
static HRESULT STDMETHODCALLTYPE fs_commit(IStream *t, DWORD flags)
{
    FsStream *f = (FsStream *)t;
    void *out = NULL, *op = NULL;
    BYTE ok = 0;
    HRESULT hr;
    (void)flags;
    if (!fs_can_write(f)) {
        return S_OK;
    }
    if (SUCCEEDED(hr = wxr_QueryInterface(f->ras, &RS_IID_IOutputStream, &out)) &&
        /* IOutputStream::FlushAsync */
        SUCCEEDED(hr = WXR_SLOT(out, 7, HRESULT(WINAPI *)(void *, void **))(out, &op)) &&
        SUCCEEDED(hr = fs_wait(op))) {
        /* IAsyncOperation<bool>::GetResults */
        hr = WXR_SLOT(op, 8, HRESULT(WINAPI *)(void *, BYTE *))(op, &ok);
    }
    if (op) {
        wxr_Release(op);
    }
    if (out) {
        wxr_Release(out);
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE fs_revert(IStream *t)
{
    (void)t;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE fs_lock(IStream *t, ULARGE_INTEGER o, ULARGE_INTEGER cb, DWORD type)
{
    (void)t, (void)o, (void)cb, (void)type;
    return STG_E_INVALIDFUNCTION;
}
static HRESULT STDMETHODCALLTYPE fs_stat(IStream *t, STATSTG *st, DWORD flags)
{
    FsStream *f = (FsStream *)t;
    UINT64 size = 0;
    HRESULT hr;
    (void)flags;
    if (!st) {
        return STG_E_INVALIDPOINTER;
    }
    memset(st, 0, sizeof *st);
    hr = WXR_SLOT(f->ras, 6, HRESULT(WINAPI *)(void *, UINT64 *))(f->ras, &size);
    st->type = STGTY_STREAM;
    st->cbSize.QuadPart = size;
    st->grfMode = fs_can_write(f) ? STGM_READWRITE : STGM_READ;
    return hr;
}
static HRESULT STDMETHODCALLTYPE fs_clone(IStream *t, IStream **o)
{
    FsStream *f = (FsStream *)t;
    IUnknown *c = NULL;
    HRESULT hr;
    if (!o) {
        return STG_E_INVALIDPOINTER;
    }
    *o = NULL;
    /* IRandomAccessStream::CloneStream; the new IStream starts at this one's position */
    if (FAILED(hr = WXR_SLOT(f->ras, 12, HRESULT(WINAPI *)(void *, IUnknown **))(f->ras, &c))) {
        return hr;
    }
    hr = fs_wrap(c, &FS_IID_IStream, (void **)o);
    c->lpVtbl->Release(c);
    if (SUCCEEDED(hr)) {
        ((FsStream *)*o)->pos = f->pos;
    }
    return hr;
}
static IStreamVtbl fs_vt = {fs_qi,   fs_ar,     fs_rl,   fs_read, fs_write, fs_seek, fs_setsize,
                            fs_copyto, fs_commit, fs_revert, fs_lock, fs_lock,  fs_stat, fs_clone};
static HRESULT fs_wrap(IUnknown *ras, REFIID iid, void **o)
{
    FsStream *f;
    IUnknown *r = NULL, *in = NULL, *bf = NULL;
    HRESULT hr;
    if (FAILED(hr = ras->lpVtbl->QueryInterface(ras, &RS_IID_IRandomAccessStream, (void **)&r)) ||
        FAILED(hr = ras->lpVtbl->QueryInterface(ras, &RS_IID_IInputStream, (void **)&in)) ||
        FAILED(hr = buffer_factory((void **)&bf)) ||
        !(f = (FsStream *)calloc(1, sizeof *f))) {
        hr = FAILED(hr) ? hr : E_OUTOFMEMORY;
        if (bf) {
            bf->lpVtbl->Release(bf);
        }
        if (in) {
            in->lpVtbl->Release(in);
        }
        if (r) {
            r->lpVtbl->Release(r);
        }
        return hr;
    }
    f->lpVtbl = &fs_vt;
    f->ref = 1;
    f->ras = r;
    f->in = in;
    f->bf = bf;
    InitializeSRWLock(&f->lk);
    hr = fs_qi((IStream *)f, iid, o);
    fs_rl((IStream *)f);
    return hr;
}
/* CreateStreamOverRandomAccessStream(IUnknown *ras, REFIID, void **): the reverse, a COM IStream over a WinRT
   IRandomAccessStream (App Installer hands one to AppxPackaging's bundle reader). The IStream
   starts at 0 whatever the stream's position, as on Win10 (Photos copies a picture into an in-memory stream and hands
   it to the decoder without rewinding). Our streams, and Win10's own, carry the IStream they were made over: that one
   is returned. Others get the adapter above. */
__declspec(dllexport) HRESULT WINAPI CreateStreamOverRandomAccessStream(IUnknown *ras, REFIID iid, void **o)
{
    /* slot 3: the IStream behind a Win10 stream */
    static const GUID stream_access = {0xCAD51EF4, 0xA93A, 0x4CB6, {0xB5, 0x31, 0x32, 0x2D, 0x67, 0xA7, 0x92, 0x0B}};
    IStream *s = NULL;
    void *access = NULL;
    LARGE_INTEGER zero;
    HRESULT hr;
    if (!o) {
        return E_POINTER;
    }
    *o = NULL;
    if (!ras) {
        return E_INVALIDARG;
    }
    zero.QuadPart = 0;
    if (*(const void **)ras == (const void *)rs_vt_ras) {
        RsStream *r = RS_FROM(ras, vt_ras);
        if (!r->s) {
            return RO_E_CLOSED;
        }
        AcquireSRWLockExclusive(&g_rs_lock);
        r->s->lpVtbl->Seek(r->s, zero, STREAM_SEEK_SET, NULL);
        ReleaseSRWLockExclusive(&g_rs_lock);
        hr = r->s->lpVtbl->QueryInterface(r->s, iid, o);
    } else {
        if (SUCCEEDED(ras->lpVtbl->QueryInterface(ras, &stream_access, &access)) && access) {
            hr = WXR_SLOT(access, 3, HRESULT(WINAPI *)(void *, IStream **))(access, &s);
            wxr_Release(access);
            if (SUCCEEDED(hr) && s && SUCCEEDED(hr = s->lpVtbl->Seek(s, zero, STREAM_SEEK_SET, NULL))) {
                hr = s->lpVtbl->QueryInterface(s, iid, o);
            }
            if (s) {
                s->lpVtbl->Release(s);
            }
        }
        if (!*o) {
            hr = fs_wrap(ras, iid, o);
        }
    }
    {
        HMODULE vm = NULL;
        char mn[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               *(const char **)ras, &vm)) {
            GetModuleFileNameA(vm, mn, MAX_PATH);
        }
        slog("[stream] CreateStreamOverRandomAccessStream(%s, vtable in %s) -> 0x%08lX",
             *(const void **)ras == (const void *)rs_vt_ras ? "WXR stream" : "foreign stream", mn, (unsigned long)hr);
    }
    return hr;
}
/* the WXR stream behind any of its interface pointers (IRandomAccessStream, IInputStream, IOutputStream, IClosable,
   IContentTypeProvider) */
static RsStream *rs_of(void *p)
{
    const void *vt = p ? *(const void **)p : NULL;
    if (vt == (const void *)rs_vt_ras) {
        return RS_FROM(p, vt_ras);
    }
    if (vt == (const void *)rs_vt_in) {
        return RS_FROM(p, vt_in);
    }
    if (vt == (const void *)rs_vt_out) {
        return RS_FROM(p, vt_out);
    }
    if (vt == (const void *)rs_vt_cl) {
        return RS_FROM(p, vt_cl);
    }
    if (vt == (const void *)rs_vt_ct) {
        return RS_FROM(p, vt_ct);
    }
    return NULL;
}
enum { RS_COPY_CHUNK = 0x40000 }; /* RandomAccessStreamCopyAsync */
/* IClosable::Close of a WXR or a foreign stream */
static void stream_close(IUnknown *u, RsStream *r)
{
    void *c = NULL;
    if (r) {
        rsc_close(&r->vt_cl);
    } else if (SUCCEEDED(u->lpVtbl->QueryInterface(u, &RS_IID_IClosable, &c)) && c) {
        WXR_SLOT(c, 6, HRESULT(WINAPI *)(void *))(c);
        wxr_Release(c);
    }
}
/* shcore #116 RandomAccessStreamCopyAsync(IInputStream *src, IOutputStream *dst, UINT64 bytes, DWORD options,
   REFIID, void **op): RandomAccessStream.CopyAsync / CopySizeAsync (options 0) / CopyAndCloseAsync (3 = close source
   1 | destination 2). Done synchronously; the operation is born completed with the byte count (UINT64). A stream that
   is not WXR's (an InMemoryRandomAccessStream) is read and written through its own IInputStream / IOutputStream. */
__declspec(dllexport) HRESULT WINAPI RandomAccessStreamCopyAsync(IUnknown *src, IUnknown *dst, UINT64 bytes,
                                                                 DWORD options, REFIID iid, void **op)
{
    RsStream *a = rs_of(src), *b = rs_of(dst);
    void *in = NULL, *out = NULL, *bf = NULL;
    UINT64 total = 0;
    HRESULT hr = S_OK;
    BYTE *buf;
    RsOp *p;
    (void)iid;
    if (!op) {
        return E_POINTER;
    }
    *op = NULL;
    if (!src || !dst) {
        return E_INVALIDARG;
    }
    if (!(buf = (BYTE *)malloc(RS_COPY_CHUNK))) {
        return E_OUTOFMEMORY;
    }
    if (!a || !b) {
        hr = buffer_factory(&bf);
    }
    if (SUCCEEDED(hr) && !a) {
        hr = src->lpVtbl->QueryInterface(src, &RS_IID_IInputStream, &in);
    }
    if (SUCCEEDED(hr) && !b) {
        hr = dst->lpVtbl->QueryInterface(dst, &RS_IID_IOutputStream, &out);
    }
    while (SUCCEEDED(hr) && total < bytes) {
        UINT32 want = (UINT32)((bytes - total) < RS_COPY_CHUNK ? (bytes - total) : RS_COPY_CHUNK), got = 0, put = 0;
        if (a) {
            ULONG n = 0;
            AcquireSRWLockExclusive(&g_rs_lock);
            hr = !a->s ? RO_E_CLOSED : rs_seek(a->s, a->pos);
            if (SUCCEEDED(hr) && SUCCEEDED(hr = a->s->lpVtbl->Read(a->s, buf, want, &n))) {
                a->pos += n;
            }
            ReleaseSRWLockExclusive(&g_rs_lock);
            got = n;
        } else {
            hr = in_read(in, bf, buf, want, &got);
        }
        /* end of the source (bytes = all: UINT64 max) */
        if (FAILED(hr) || !got) {
            break;
        }
        if (b) {
            ULONG n = 0;
            AcquireSRWLockExclusive(&g_rs_lock);
            hr = !b->s ? RO_E_CLOSED : rs_seek(b->s, b->pos);
            if (SUCCEEDED(hr) && SUCCEEDED(hr = b->s->lpVtbl->Write(b->s, buf, got, &n))) {
                b->pos += n;
            }
            ReleaseSRWLockExclusive(&g_rs_lock);
            put = n;
        } else {
            hr = out_write(out, bf, buf, got, &put);
        }
        total += put;
        if (SUCCEEDED(hr) && put < got) {
            hr = STG_E_MEDIUMFULL;
        }
    }
    free(buf);
    if (in) {
        wxr_Release(in);
    }
    if (out) {
        wxr_Release(out);
    }
    if (bf) {
        wxr_Release(bf);
    }
    if (SUCCEEDED(hr)) {
        hr = S_OK; /* the last read's S_FALSE */
        if (options & 1) {
            stream_close(src, a);
        }
        if (options & 2) {
            stream_close(dst, b);
        }
    }
    slog("[stream] RandomAccessStreamCopyAsync(options %lu) -> %llu bytes, 0x%08lX", (unsigned long)options,
         (unsigned long long)total, (unsigned long)hr);
    if (FAILED(rsop_make(1, 3, hr, NULL, 0, op))) {
        return E_OUTOFMEMORY;
    }
    p = (RsOp *)*op;
    p->res_u64 = total;
    return S_OK;
}
