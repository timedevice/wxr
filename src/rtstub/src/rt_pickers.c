/* rt_pickers.c - Windows.Storage.Pickers stand-ins. Win10's pickers run in a separate broker (PickerHost.exe) we do not have; here they
 * show Win7's own Explorer dialog (IFileOpenDialog) on the caller's thread and turn the chosen paths into real StorageFile / StorageFolder
 * objects through Win10 Windows.Storage (StorageFile.GetFileFromPathAsync / StorageFolder.GetFolderFromPathAsync).
 * The picker keeps what the app set (FileTypeFilter, SuggestedStartLocation, CommitButtonText) and the dialog uses it: the app's file
 * types plus "All files", the start folder as the dialog's default folder (Win7 then remembers the last one, as Win10's picker does),
 * the commit text as the OK button. Cancel gives what Win10 gives: a NULL file / folder, an empty file list.
 * FileSavePicker shows IFileSaveDialog the same way: its FileTypeChoices, suggested name and default extension fill the dialog, and a new
 * file is created empty before the app gets it, as Win10's picker does. */
#define COBJMACROS
#include "rt_core.h"
#include <shobjidl.h>
#include <shlobj.h>
#include <knownfolders.h>

typedef HRESULT(WINAPI *PRGAF)(void *cls, REFIID iid, void **f);
typedef HRESULT(WINAPI *PDEL)(void *s);
static const GUID IID_IStorageFileStatics_ = {
        0x5984C710, 0xDAF2, 0x43C8, {0x8B, 0xB4, 0xA4, 0xD3, 0xEA, 0xCF, 0xD0, 0x3F}};
static const GUID IID_IStorageFolderStatics_ = {
        0x08F327FF, 0x85D5, 0x48B9, {0xAE, 0xE9, 0x28, 0x51, 0x1E, 0x33, 0x9F, 0x9F}};
static const GUID IID_IAsyncInfo_p = {0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

static FARPROC winrt_fn(const char *name)
{
    static const char *const mods[] = {"wxrsys.dll", "combase.dll", "api-ms-win-core-winrt-l1-1-0.dll",
                                       "api-ms-win-core-winrt-string-l1-1-0.dll"};
    int i;
    for (i = 0; i < 4; i++) {
        HMODULE m = GetModuleHandleA(mods[i]);
        FARPROC f = m ? GetProcAddress(m, name) : NULL;
        if (f) {
            return f;
        }
    }
    return NULL;
}
/* statics of a real Windows.Storage class, slot 6 = Get{File,Folder}FromPathAsync(HSTRING path, IAsyncOperation<T>
   **op) also used by rt_accesslist.c */
HRESULT from_path(const WCHAR *cls, const GUID *iid, const WCHAR *path, IUnknown **op)
{
    PRGAF rgaf = (PRGAF)winrt_fn("RoGetActivationFactory");
    PDEL del = (PDEL)winrt_fn("WindowsDeleteString");
    void *hc = rt_hstring(cls), *hp = rt_hstring(path), *st = NULL;
    HRESULT hr = E_FAIL;
    *op = NULL;
    if (rgaf && hc && hp && SUCCEEDED(hr = rgaf(hc, iid, &st)) && st) {
        hr = winrt_storagefile_GetFileFromPathAsync(st, hp, op);
        wxr_Release(st);
    }
    if (del) {
        if (hc) {
            del(hc);
        }
        if (hp) {
            del(hp);
        }
    }
    rt_log("picker: %ls from %ls -> 0x%08lX", cls, path, (unsigned long)hr);
    return hr;
}
/* waits for an IAsyncOperation<T> (T an object) and takes its result. The operation may need this thread, so COM calls
   are taken meanwhile, but no window messages: apps ask in the middle of a CoreMessaging round, and CoreMessaging's
   wake-up messages dispatched inside its own round are lost, after which XAML gets no more timers or events (Photos'
   collection stayed empty). rt_accesslist.c: Win10's pickers add what the user picked to the app's MostRecentlyUsedList */
void rt_mru_add_path(const WCHAR *path, int dir);
IUnknown *await_obj(IUnknown *op)
{
    IUnknown *info = NULL, *r = NULL;
    int st = 0;
    HANDLE never;
    if (!op || FAILED(op->lpVtbl->QueryInterface(op, &IID_IAsyncInfo_p, (void **)&info))) {
        return NULL;
    }
    never = CreateEventW(NULL, TRUE, FALSE, NULL);
    for (;;) {
        DWORD i;
        /* get_Status: 0 = Started */
        if (FAILED(winrt_asyncinfo_get_Status(info, &st)) || st != 0) {
            break;
        }
        if (!never || CoWaitForMultipleHandles(0, 1, 1, &never, &i) != RPC_S_CALLPENDING) {
            Sleep(1);
        }
    }
    if (never) {
        CloseHandle(never);
    }
    if (st != 1) {
        HRESULT e = 0;
        winrt_asyncinfo_get_ErrorCode(info, &e);
        rt_log("picker: storage operation error 0x%08lX", (unsigned long)e);
    }
    info->lpVtbl->Release(info);
    /* GetResults */
    if (st == 1) {
        winrt_asyncop_GetResults(op, &r);
    } else {
        rt_log("picker: storage operation ended with status %d", st);
    }
    return r;
}

static BOOL CALLBACK find_own(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
        *(HWND *)lp = h;
        return FALSE;
    }
    return TRUE;
}
static HWND owner_window(void)
{
    HWND h = GetForegroundWindow();
    DWORD pid = 0;
    if (h) {
        GetWindowThreadProcessId(h, &pid);
    }
    if (!h || pid != GetCurrentProcessId()) {
        h = NULL;
        EnumWindows(find_own, (LPARAM)&h);
    }
    return h;
}

/* ---- what the app set on a picker (per picker object) ---- */
/* start: PickerLocationId + 1 (0 = not set) */
typedef struct {
    int start;
    WCHAR commit[80];
    /* FileSavePicker */
    WCHAR name[MAX_PATH], ext[32], settings[80], enterprise[80];
} PickState;
static PickState *pstate(void *This)
{
    PickState *p = (PickState *)rt_user(This);
    if (!p && (p = (PickState *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *p))) {
        rt_set_user(This, p);
    }
    return p;
}
static const WCHAR *hs_text(void *hs)
{
    static const WCHAR *(WINAPI * raw)(void *, UINT32 *);
    const WCHAR *t;
    if (!raw) {
        raw = (const WCHAR *(WINAPI *)(void *, UINT32 *))winrt_fn("WindowsGetStringRawBuffer");
    }
    t = hs && raw ? raw(hs, NULL) : NULL;
    return t ? t : L"";
}
static HRESULT get_filter(void *This, void **out)
{
    IUnknown *v;
    if (!out) {
        return E_POINTER;
    }
    if (!(v = rt_held(This))) {
        if (!(v = (IUnknown *)rt_new_coll(rt_coll_named("Windows.Foundation.Collections.IVector`1<String>")))) {
            return E_OUTOFMEMORY;
        }
        rt_hold(This, v);
        v->lpVtbl->Release(v);
    }
    v->lpVtbl->AddRef(v);
    *out = v;
    /* the same vector every time: the app appends its file types to it */
    return S_OK;
}
static HRESULT put_start(void *This, void *a0)
{
    PickState *p = pstate(This);
    if (p) {
        p->start = (int)(INT_PTR)a0 + 1;
    }
    rt_log("picker: SuggestedStartLocation %d", (int)(INT_PTR)a0);
    return S_OK;
}
static HRESULT get_start(void *This, void *a0)
{
    PickState *p = (PickState *)rt_user(This);
    if (!a0) {
        return E_POINTER;
    }
    *(int *)a0 = p && p->start ? p->start - 1 : 0;
    return S_OK;
}
static HRESULT put_commit(void *This, void *a0)
{
    PickState *p = pstate(This);
    if (p) {
        lstrcpynW(p->commit, hs_text(a0), 80);
    }
    return S_OK;
}
static HRESULT get_commit(void *This, void *a0)
{
    PickState *p = (PickState *)rt_user(This);
    if (!a0) {
        return E_POINTER;
    }
    *(void **)a0 = p && p->commit[0] ? rt_hstring(p->commit) : NULL;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE S_IFileOpenPicker_get_FileTypeFilter(void *This, void *a0)
{
    return get_filter(This, (void **)a0);
}
HRESULT STDMETHODCALLTYPE S_IFileOpenPicker_put_SuggestedStartLocation(void *This, void *a0)
{
    return put_start(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFileOpenPicker_get_SuggestedStartLocation(void *This, void *a0)
{
    return get_start(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFileOpenPicker_put_CommitButtonText(void *This, void *a0)
{
    return put_commit(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFileOpenPicker_get_CommitButtonText(void *This, void *a0)
{
    return get_commit(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFolderPicker_get_FileTypeFilter(void *This, void *a0)
{
    return get_filter(This, (void **)a0);
}
HRESULT STDMETHODCALLTYPE S_IFolderPicker_put_SuggestedStartLocation(void *This, void *a0)
{
    return put_start(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFolderPicker_get_SuggestedStartLocation(void *This, void *a0)
{
    return get_start(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFolderPicker_put_CommitButtonText(void *This, void *a0)
{
    return put_commit(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFolderPicker_get_CommitButtonText(void *This, void *a0)
{
    return get_commit(This, a0);
}

/* the app's types (".mp3", ".flac", ... or "*") -> "*.mp3;*.flac;..." ; NULL when there is no list or it has "*"
   (then: all files) */
static WCHAR *filter_spec(void *picker)
{
    IUnknown **it = NULL;
    int n = rt_coll_items(rt_held(picker), &it), i;
    size_t len = 1;
    WCHAR *s;
    if (n <= 0) {
        return NULL;
    }
    for (i = 0; i < n; i++) {
        const WCHAR *e = hs_text(it[i]);
        if (!e[0] || !lstrcmpW(e, L"*")) {
            return NULL;
        }
        len += lstrlenW(e) + 3;
    }
    if (!(s = (WCHAR *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, len * sizeof *s))) {
        return NULL;
    }
    for (i = 0; i < n; i++) {
        const WCHAR *e = hs_text(it[i]);
        if (i) {
            lstrcatW(s, L";");
        }
        lstrcatW(s, L"*");
        if (e[0] != L'.') {
            lstrcatW(s, L".");
        }
        lstrcatW(s, e);
    }
    return s;
}
static HRESULT get_text(void *This, void *a0, size_t off)
{
    PickState *p = (PickState *)rt_user(This);
    const WCHAR *t = p ? (const WCHAR *)((char *)p + off) : L"";
    if (!a0) {
        return E_POINTER;
    }
    *(void **)a0 = t[0] ? rt_hstring(t) : NULL;
    return S_OK;
}
static HRESULT put_text(void *This, void *a0, size_t off, int cch)
{
    PickState *p = pstate(This);
    if (p) {
        lstrcpynW((WCHAR *)((char *)p + off), hs_text(a0), cch);
    }
    return S_OK;
}
#define SAVE_TEXT(iface, prop, field)                                                              \
    HRESULT STDMETHODCALLTYPE S_##iface##_get_##prop(void *This, void *a0)                         \
    {                                                                                              \
        return get_text(This, a0, offsetof(PickState, field));                                     \
    }                                                                                              \
    HRESULT STDMETHODCALLTYPE S_##iface##_put_##prop(void *This, void *a0)                         \
    {                                                                                              \
        return put_text(This, a0, offsetof(PickState, field),                                      \
                        sizeof(((PickState *)0)->field) / sizeof(WCHAR));                          \
    }
SAVE_TEXT(IFileSavePicker, CommitButtonText, commit)
SAVE_TEXT(IFileSavePicker, SuggestedFileName, name)
SAVE_TEXT(IFileSavePicker, DefaultFileExtension, ext)
SAVE_TEXT(IFileSavePicker, SettingsIdentifier, settings)
SAVE_TEXT(IFileSavePicker3, EnterpriseId, enterprise)
HRESULT STDMETHODCALLTYPE S_IFileSavePicker_put_SuggestedStartLocation(void *This, void *a0)
{
    return put_start(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFileSavePicker_get_SuggestedStartLocation(void *This, void *a0)
{
    return get_start(This, a0);
}
HRESULT STDMETHODCALLTYPE S_IFileSavePicker_get_FileTypeChoices(void *This, void *a0)
{
    IUnknown *m;
    if (!a0) {
        return E_POINTER;
    }
    if (!(m = rt_held(This))) {
        m = (IUnknown *)rt_new_coll(rt_coll_named(
                "Windows.Foundation.Collections.IMap`2<String,Windows.Foundation.Collections.IVector`1<String>>"));
        if (!m) {
            return E_OUTOFMEMORY;
        }
        rt_hold(This, m);
        m->lpVtbl->Release(m);
    }
    m->lpVtbl->AddRef(m);
    *(void **)a0 = m;
    /* the same map every time: the app inserts its file types into it */
    return S_OK;
}

/* PickerLocationId -> known folder (Objects3D / Unspecified: none) */
static const KNOWNFOLDERID *start_folder(int id)
{
    switch (id) {
    case 0:
        return &FOLDERID_DocumentsLibrary;
    case 1:
        return &FOLDERID_ComputerFolder;
    case 2:
        return &FOLDERID_Desktop;
    case 3:
        return &FOLDERID_Downloads;
    case 4:
        return &FOLDERID_HomeGroup;
    case 5:
        return &FOLDERID_MusicLibrary;
    case 6:
        return &FOLDERID_PicturesLibrary;
    case 7:
        return &FOLDERID_VideosLibrary;
    default:
        return NULL;
    }
}
/* SuggestedStartLocation as the dialog's default folder (Win7 then remembers the last one used) */
static void set_start_folder(IFileDialog *dlg, const PickState *ps)
{
    const KNOWNFOLDERID *kf = ps && ps->start ? start_folder(ps->start - 1) : NULL;
    PIDLIST_ABSOLUTE pidl = NULL;
    IShellItem *si = NULL;
    if (kf && SUCCEEDED(SHGetKnownFolderIDList(kf, 0, NULL, &pidl))) {
        if (SUCCEEDED(SHCreateItemFromIDList(pidl, &IID_IShellItem, (void **)&si))) {
            IFileDialog_SetDefaultFolder(dlg, si);
            IShellItem_Release(si);
        }
        CoTaskMemFree(pidl);
    }
}
/* shows the dialog; returns the number of chosen paths (0: cancelled / failed). paths: CoTaskMemFree each. picker:
   the app's FileOpenPicker / FolderPicker (its settings), or NULL. */
static int run_picker(void *picker, int folders, int multi, WCHAR **paths, int max)
{
    IFileOpenDialog *dlg = NULL;
    HRESULT hr, hrinit;
    FILEOPENDIALOGOPTIONS op = 0;
    int n = 0;
    WCHAR *spec = NULL;
    PickState *ps = picker ? (PickState *)rt_user(picker) : NULL;
    /* normally already initialised (S_FALSE / RPC_E_CHANGED_MODE) */
    hrinit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&dlg);
    rt_log("picker: CoInitializeEx 0x%08lX, FileOpenDialog -> 0x%08lX (thread %lu)", (unsigned long)hrinit,
           (unsigned long)hr, GetCurrentThreadId());
    if (FAILED(hr)) {
        goto out;
    }
    IFileOpenDialog_GetOptions(dlg, &op);
    op |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (folders ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST) |
          (multi ? FOS_ALLOWMULTISELECT : 0);
    IFileOpenDialog_SetOptions(dlg, op);
    if (!folders) {
        COMDLG_FILTERSPEC f[2] = {{L"Supported files", NULL}, {L"All files", L"*.*"}};
        spec = picker ? filter_spec(picker) : NULL;
        if (spec) {
            f[0].pszSpec = spec;
            IFileOpenDialog_SetFileTypes(dlg, 2, f);
        } else {
            IFileOpenDialog_SetFileTypes(dlg, 1, f + 1);
        }
        IFileOpenDialog_SetFileTypeIndex(dlg, 1);
        rt_log("picker: file types %ls", spec ? spec : L"(all)");
    }
    set_start_folder((IFileDialog *)dlg, ps);
    if (ps && ps->commit[0]) {
        IFileOpenDialog_SetOkButtonLabel(dlg, ps->commit);
    }
    {
        HWND ow = owner_window();
        rt_log("picker: showing the dialog, owner %p", (void *)ow);
        hr = IFileOpenDialog_Show(dlg, ow);
    }
    if (FAILED(hr)) {
        rt_log("picker: dialog closed (0x%08lX)", (unsigned long)hr);
        goto out;
    }
    if (multi) {
        IShellItemArray *arr = NULL;
        DWORD c = 0, i;
        if (SUCCEEDED(IFileOpenDialog_GetResults(dlg, &arr))) {
            IShellItemArray_GetCount(arr, &c);
            for (i = 0; i < c && n < max; i++) {
                IShellItem *it = NULL;
                WCHAR *p = NULL;
                if (SUCCEEDED(IShellItemArray_GetItemAt(arr, i, &it))) {
                    if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) {
                        paths[n++] = p;
                    }
                    IShellItem_Release(it);
                }
            }
            IShellItemArray_Release(arr);
        }
    } else {
        IShellItem *it = NULL;
        WCHAR *p = NULL;
        if (SUCCEEDED(IFileOpenDialog_GetResult(dlg, &it))) {
            if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) {
                paths[n++] = p;
            }
            IShellItem_Release(it);
        }
    }
out:
    if (spec) {
        HeapFree(GetProcessHeap(), 0, spec);
    }
    if (dlg) {
        IFileOpenDialog_Release(dlg);
    }
    if (SUCCEEDED(hrinit)) {
        CoUninitialize();
    }
    return n;
}
/* also used by rt_library.c */
int run_dialog(int folders, int multi, WCHAR **paths, int max)
{
    return run_picker(NULL, folders, multi, paths, max);
}
/* cancelled: a completed operation whose result is NULL, as on Win10. A plain rt_new_async would hand out an inert
   stand-in StorageFolder / StorageFile, which the app takes for a real pick (Media Player fail-fast E_POINTER on
   folder cancel). */
static void *null_op(const char *name)
{
    void *op = rt_new_async_pending(rt_async_named(name));
    if (op) {
        rt_async_complete(op, NULL, NULL, 0);
    }
    return op;
}

HRESULT STDMETHODCALLTYPE S_IFileOpenPicker_PickSingleFileAsync(void *This, void *a0)
{
    WCHAR *p[1];
    IUnknown *op = NULL;
    if (!a0) {
        return E_POINTER;
    }
    *(void **)a0 = NULL;
    rt_log("FileOpenPicker.PickSingleFileAsync");
    if (run_picker(This, 0, 0, p, 1) == 1) {
        from_path(L"Windows.Storage.StorageFile", &IID_IStorageFileStatics_, p[0], &op);
        if (op) {
            rt_mru_add_path(p[0], 0);
        }
        CoTaskMemFree(p[0]);
    }
    /* the real operation: same IAsyncOperation<StorageFile> */
    if (op) {
        *(void **)a0 = op;
        return S_OK;
    }
    *(void **)a0 = null_op("Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>");
    return *(void **)a0 ? S_OK : E_OUTOFMEMORY;
}

HRESULT STDMETHODCALLTYPE S_IFileOpenPicker_PickMultipleFilesAsync(void *This, void *a0)
{
    enum {
        MAXF = 4096
    };
    WCHAR **p = (WCHAR **)HeapAlloc(GetProcessHeap(), 0, MAXF * sizeof *p);
    IUnknown **files = NULL;
    int n = 0, k = 0, i;
    void *vec;
    if (!a0) {
        return E_POINTER;
    }
    *(void **)a0 = NULL;
    rt_log("FileOpenPicker.PickMultipleFilesAsync");
    if (p) {
        n = run_picker(This, 0, 1, p, MAXF);
    }
    if (n) {
        files = (IUnknown **)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n * sizeof *files);
    }
    for (i = 0; i < n; i++) {
        IUnknown *op = NULL;
        if (files && SUCCEEDED(from_path(L"Windows.Storage.StorageFile", &IID_IStorageFileStatics_, p[i], &op)) && op) {
            IUnknown *f = await_obj(op);
            if (f) {
                files[k++] = f;
                rt_mru_add_path(p[i], 0);
            }
            op->lpVtbl->Release(op);
        }
        CoTaskMemFree(p[i]);
    }
    if (p) {
        HeapFree(GetProcessHeap(), 0, p);
    }
    vec = rt_new_coll_items(rt_coll_named("Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFile>"),
                            files, k);
    for (i = 0; i < k; i++) {
        files[i]->lpVtbl->Release(files[i]);
    }
    if (files) {
        HeapFree(GetProcessHeap(), 0, files);
    }
    rt_log("picker: %d of %d file(s)", k, n);
    if (!vec) {
        return E_OUTOFMEMORY;
    }
    *(void **)a0 = rt_new_async_result(rt_async_named("Windows.Foundation.IAsyncOperation`1<Windows.Foundation."
                                                      "Collections.IVectorView`1<Windows.Storage.StorageFile>>"),
                                       (IUnknown *)vec);
    wxr_Release(vec);
    return *(void **)a0 ? S_OK : E_OUTOFMEMORY;
}

HRESULT STDMETHODCALLTYPE S_IFolderPicker_PickSingleFolderAsync(void *This, void *a0)
{
    WCHAR *p[1];
    IUnknown *op = NULL;
    if (!a0) {
        return E_POINTER;
    }
    *(void **)a0 = NULL;
    rt_log("FolderPicker.PickSingleFolderAsync");
    if (run_picker(This, 1, 0, p, 1) == 1) {
        from_path(L"Windows.Storage.StorageFolder", &IID_IStorageFolderStatics_, p[0], &op);
        if (op) {
            rt_mru_add_path(p[0], 1);
        }
        CoTaskMemFree(p[0]);
    }
    /* waited here (the app got E_UNEXPECTED from the real operation's result); the app gets a completed operation
       with the folder */
    if (op) {
        IUnknown *fo = await_obj(op);
        op->lpVtbl->Release(op);
        rt_log("picker: folder object %p", (void *)fo);
        if (fo) {
            *(void **)a0 = rt_new_async_result(
                    rt_async_named("Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>"), fo);
            fo->lpVtbl->Release(fo);
            if (*(void **)a0) {
                return S_OK;
            }
        }
    }
    *(void **)a0 = null_op("Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>");
    return *(void **)a0 ? S_OK : E_OUTOFMEMORY;
}

/* the extensions of one FileTypeChoices entry (the app's own IVector<String>) -> "*.png;*.jpg", the first one (with no
   dot) in first; CoTaskMemAlloc'd, NULL if it has none */
static WCHAR *choice_spec(IUnknown *vec, WCHAR *first, int cch)
{
    PDEL del = (PDEL)winrt_fn("WindowsDeleteString");
    UINT32 n = 0, i;
    WCHAR *s = NULL;
    size_t len = 0;
    first[0] = 0;
    if (!vec || FAILED(winrt_vector_get_Size(vec, &n))) {
        return NULL;
    }
    for (i = 0; i < n; i++) {
        void *h = NULL;
        const WCHAR *e;
        WCHAR *t;
        if (FAILED(winrt_vector_GetAt(vec, i, &h))) {
            continue;
        }
        e = hs_text(h);
        if (e[0] == L'.') {
            e++;
        }
        if (e[0] && (t = (WCHAR *)CoTaskMemRealloc(s, (len + lstrlenW(e) + 4) * sizeof *s))) {
            s = t;
            s[len] = 0;
            if (len) {
                lstrcatW(s, L";");
            } else {
                lstrcpynW(first, e, cch);
            }
            lstrcatW(s, L"*.");
            lstrcatW(s, e);
            len = lstrlenW(s);
        }
        if (h && del) {
            del(h);
        }
    }
    return s;
}
/* shows the Save dialog; the chosen path (CoTaskMemFree) or NULL */
static WCHAR *run_save(void *picker)
{
    enum {
        MAXC = 32
    };
    IFileSaveDialog *dlg = NULL;
    COMDLG_FILTERSPEC f[MAXC];
    WCHAR first[MAXC][32], *path = NULL;
    PickState *ps = (PickState *)rt_user(picker);
    IUnknown **vals = NULL, **keys = rt_coll_keys(rt_held(picker));
    int n = rt_coll_items(rt_held(picker), &vals), i, k = 0, sel = 0;
    const WCHAR *want = ps ? ps->ext + (ps->ext[0] == L'.') : L"";
    HRESULT hrinit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED), hr;
    FILEOPENDIALOGOPTIONS op = 0;
    hr = CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileSaveDialog, (void **)&dlg);
    rt_log("picker: FileSaveDialog -> 0x%08lX, %d file type(s)", (unsigned long)hr, n);
    if (SUCCEEDED(hr)) {
        IFileSaveDialog_GetOptions(dlg, &op);
        IFileSaveDialog_SetOptions(dlg, op | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_OVERWRITEPROMPT);
        for (i = 0; i < n && k < MAXC; i++) {
            WCHAR *spec = choice_spec(vals[i], first[k], 32);
            if (spec) {
                if (want[0] && !lstrcmpiW(first[k], want)) {
                    sel = k;
                }
                f[k].pszName = hs_text(keys[i]);
                f[k++].pszSpec = spec;
            }
        }
        if (k) {
            IFileSaveDialog_SetFileTypes(dlg, k, f);
            IFileSaveDialog_SetFileTypeIndex(dlg, sel + 1);
            /* the dialog follows the type the user picks once there is a default extension */
            IFileSaveDialog_SetDefaultExtension(dlg, first[sel]);
        } else if (want[0]) {
            IFileSaveDialog_SetDefaultExtension(dlg, want);
        }
        if (ps && ps->name[0]) {
            IFileSaveDialog_SetFileName(dlg, ps->name);
        }
        if (ps && ps->commit[0]) {
            IFileSaveDialog_SetOkButtonLabel(dlg, ps->commit);
        }
        set_start_folder((IFileDialog *)dlg, ps);
        hr = IFileSaveDialog_Show(dlg, owner_window());
        if (SUCCEEDED(hr)) {
            IShellItem *it = NULL;
            if (SUCCEEDED(hr = IFileSaveDialog_GetResult(dlg, &it))) {
                IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &path);
                IShellItem_Release(it);
            }
        }
        rt_log("picker: Save dialog closed (0x%08lX)", (unsigned long)hr);
        while (k) {
            CoTaskMemFree((void *)f[--k].pszSpec);
        }
        IFileSaveDialog_Release(dlg);
    }
    if (SUCCEEDED(hrinit)) {
        CoUninitialize();
    }
    return path;
}
HRESULT STDMETHODCALLTYPE S_IFileSavePicker_PickSaveFileAsync(void *This, void *a0)
{
    IUnknown *op = NULL;
    WCHAR *p;
    if (!a0) {
        return E_POINTER;
    }
    *(void **)a0 = NULL;
    if ((p = run_save(This))) {
        /* a StorageFile stands for a file that exists: a new one is created empty, an existing one keeps its contents
           until the app writes */
        HANDLE h = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            from_path(L"Windows.Storage.StorageFile", &IID_IStorageFileStatics_, p, &op);
        } else {
            rt_log("picker: cannot create the file (error %lu)", GetLastError());
        }
        if (op) {
            rt_mru_add_path(p, 0);
        }
        CoTaskMemFree(p);
    }
    if (!op) {
        op = (IUnknown *)null_op("Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>");
    }
    *(void **)a0 = op;
    return op ? S_OK : E_OUTOFMEMORY;
}
