/* wxractivation.inc - WinRT activation: the class catalog of the image and the package graph, a "registry in code".
   Resolution order: built-in stand-ins (wxrbuiltin.inc) -> wxrstub.dll -> the catalog of the image's DLLs that
   export DllGetActivationFactory (and the app's manifests) -> the host's own implementation (VxKex). */
typedef struct {
    WCHAR cls[160];
    int dll;
} CatEnt;
static CatEnt *g_cat;
static int g_ncat, g_capcat;
static WCHAR g_dllname[256][64], g_dllpath[256][MAX_PATH];
static ULONGLONG g_dllsize[256], g_dlltime[256]; /* the image DLLs' size and write time (catalog cache) */
static int g_ndll;
static HMODULE g_dllmod[256];
/* WXR loader layer state (wxrldr.inc) */
static int g_wxr_on;
static WCHAR g_wxr_root[MAX_PATH], g_wxr_img[MAX_PATH], g_wxr_ovr[MAX_PATH];
static HMODULE wxr_module_for(const char *name);
static HMODULE wxr_plain_loadw(const WCHAR *n, HANDLE file, DWORD fl);
static int wxr_forced(const char *n);
static const char *const g_wxr_classic[];
static FARPROC wxr_thunk(const char *dll, const char *name, int ord);
/* this (wxrsys) module */
static WCHAR g_dir[MAX_PATH];
static int g_actinit;
static CRITICAL_SECTION g_acs;
static LONG g_ainit;
static HMODULE g_self;
typedef HRESULT(WINAPI *PGAF)(void *hs, void **f);

static void alock(int on)
{
    if (!g_ainit) {
        if (InterlockedCompareExchange(&g_ainit, 1, 0) == 0) {
            InitializeCriticalSection(&g_acs);
            g_ainit = 2;
        }
        while (g_ainit != 2) {
            Sleep(0);
        }
    }
    if (on) {
        EnterCriticalSection(&g_acs);
    } else {
        LeaveCriticalSection(&g_acs);
    }
}
/* Class names are ASCII: compared and hashed without case. Entries with the same hash are chained in catalog order
   (head/tail/next hold index + 1), so a lookup still tries the DLLs in the order the catalog lists them. */
#define CAT_HBITS 13
static int g_cathead[1 << CAT_HBITS], g_cattail[1 << CAT_HBITS], *g_catnext;
static unsigned cat_hash(const WCHAR *s)
{
    unsigned h = 2166136261u;
    for (; *s; s++) {
        WCHAR c = *s;
        if (c >= 'A' && c <= 'Z') {
            c += 32;
        }
        h = (h ^ c) * 16777619u;
    }
    return h & ((1u << CAT_HBITS) - 1);
}
static int cat_eq(const WCHAR *a, const WCHAR *b)
{
    for (;; a++, b++) {
        WCHAR x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') {
            x += 32;
        }
        if (y >= 'A' && y <= 'Z') {
            y += 32;
        }
        if (x != y) {
            return 0;
        }
        if (!x) {
            return 1;
        }
    }
}
/* the next catalog entry for class c after entry `after` (-1: the first); -1 when there is none */
static int cat_next_match(const WCHAR *c, int after)
{
    int k = after < 0 ? g_cathead[cat_hash(c)] : g_catnext[after];
    for (; k; k = g_catnext[k - 1]) {
        if (cat_eq(g_cat[k - 1].cls, c)) {
            return k - 1;
        }
    }
    return -1;
}
static void cat_add(const WCHAR *c, int dll)
{
    unsigned h = cat_hash(c);
    int k;
    for (k = g_cathead[h]; k; k = g_catnext[k - 1]) {
        if (g_cat[k - 1].dll == dll && cat_eq(g_cat[k - 1].cls, c)) {
            return;
        }
    }
    if (g_ncat == g_capcat) {
        g_capcat = g_capcat ? g_capcat * 2 : 2048;
        g_cat = (CatEnt *)realloc(g_cat, g_capcat * sizeof(CatEnt));
        g_catnext = (int *)realloc(g_catnext, g_capcat * sizeof(int));
    }
    lstrcpynW(g_cat[g_ncat].cls, c, 160);
    g_cat[g_ncat].dll = dll;
    g_catnext[g_ncat] = 0;
    if (g_cattail[h]) {
        g_catnext[g_cattail[h] - 1] = g_ncat + 1;
    } else {
        g_cathead[h] = g_ncat + 1;
    }
    g_cattail[h] = g_ncat + 1;
    g_ncat++;
}
/* 0 for a name a DLL is known to mention without serving it. Windows.ApplicationModel.LockScreen.dll (the lock screen
   and UserProfilePersonalizationSettings) sorts before WinTypes.dll and Windows.UI.dll and mentions PropertyValue and
   CoreWindow: every app would load it. */
static int scan_serves(int dll, const WCHAR *cls)
{
    if (!lstrcmpiW(g_dllname[dll], L"Windows.ApplicationModel.LockScreen.dll")) {
        return !wcsncmp(cls, L"Windows.ApplicationModel.LockScreen.", 36) ||
               !wcscmp(cls, L"Windows.System.UserProfile.UserProfilePersonalizationSettings");
    }
    return 1;
}
static void scan_file(const WCHAR *path, int dll)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD n, got;
    BYTE *b;
    DWORD j;
    if (f == INVALID_HANDLE_VALUE) {
        return;
    }
    n = GetFileSize(f, NULL);
    b = (BYTE *)malloc(n + 4);
    if (!b) {
        CloseHandle(f);
        return;
    }
    if (!ReadFile(f, b, n, &got, NULL)) {
        got = 0;
    }
    CloseHandle(f);
    for (j = 0; j + 40 < got; j += 2) {
        if ((b[j] == 'W' || b[j] == 'M') && !b[j + 1]) {
            const WCHAR *w = (const WCHAR *)(b + j);
            const WCHAR *e;
            WCHAR tmp[160];
            int k = 0, dots = 0;
            if (wcsncmp(w, L"Windows.", 8) && wcsncmp(w, L"Microsoft.", 10) && wcsncmp(w, L"MicrosoftAccount.", 17)) {
                continue;
            }
            for (e = w; (const BYTE *)e + 2 <= b + got && *e && k < 158; e++, k++) {
                WCHAR c = *e;
                if (c == '.') {
                    dots++;
                } else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
                    break;
                }
                tmp[k] = c;
            }
            if (*e == 0 && k > 12 && dots >= 2) {
                tmp[k] = 0;
                if (scan_serves(dll, tmp)) {
                    cat_add(tmp, dll);
                }
                j += (DWORD)(k * 2);
            }
        }
    }
    free(b);
}
/* in-process WinRT servers declared by the app's own manifest: <InProcessServer><Path>X.dll</Path><ActivatableClass
   ActivatableClassId="..."/> wxrpackage.inc: install path of package-graph entry i (>= 1 = dependencies); 0 when
   there is none */
static int pkg_dep_path(int i, WCHAR *out);
static void act_manifest_dir(const WCHAR *dir0)
{
    WCHAR ep[MAX_PATH], dir[MAX_PATH];
    HANDLE f;
    DWORD n, got;
    char *b, *p;
    int count = 0;
    lstrcpyW(dir, dir0);
    _snwprintf(ep, MAX_PATH, L"%s\\AppxManifest.xml", dir);
    f = CreateFileW(ep, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return;
    }
    n = GetFileSize(f, NULL);
    b = (char *)malloc(n + 2);
    if (!b) {
        CloseHandle(f);
        return;
    }
    if (!ReadFile(f, b, n, &got, NULL)) {
        got = 0;
    }
    CloseHandle(f);
    b[got] = 0;
    p = b;
    while ((p = strstr(p, "<InProcessServer>")) != NULL) {
        char *end = strstr(p, "</InProcessServer>"), *path = strstr(p, "<Path>"), *pe;
        char name[160] = {0};
        int d;
        if (!end) {
            break;
        }
        if (!path || path > end) {
            p = end;
            continue;
        }
        path += 6;
        pe = strstr(path, "</Path>");
        if (!pe || pe > end) {
            p = end;
            continue;
        }
        if (pe - path < 150) {
            memcpy(name, path, pe - path);
            name[pe - path] = 0;
        }
        if (g_ndll >= 256 || !name[0]) {
            p = end;
            continue;
        }
        d = g_ndll++;
        MultiByteToWideChar(CP_UTF8, 0, name, -1, g_dllname[d], 64);
        _snwprintf(g_dllpath[d], MAX_PATH, L"%s\\%s", dir, g_dllname[d]);

        {
            char *c = pe;
            while ((c = strstr(c, "ActivatableClassId=\"")) != NULL && c < end) {
                char *q;
                WCHAR w[160];
                c += 20;
                q = strchr(c, '"');
                if (!q || q > end) {
                    break;
                }
                if (q - c < 150) {
                    char tmp[160];
                    memcpy(tmp, c, q - c);
                    tmp[q - c] = 0;
                    MultiByteToWideChar(CP_UTF8, 0, tmp, -1, w, 160);
                    cat_add(w, d);
                    count++;
                }
                c = q;
            }
        }
        p = end;
    }
    free(b);
    slog("[act] manifest %ls: %d activatable classes from in-process servers", dir, count);
}
/* Reg-free WinRT (Win10 1903+): the exe's embedded manifest (RT_MANIFEST #1) lists <asmv3:file
   name="X.dll"><winrtv1:activatableClass name="..."/></asmv3:file>, X.dll relative to the exe. Self-contained
   Windows App SDK apps register Microsoft.UI.* this way. Read before the image scan so these win. */
static void act_sxs_exe(void)
{
    WCHAR dir[MAX_PATH], *s;
    HRSRC r;
    HGLOBAL g;
    DWORD sz;
    const char *m, *p, *e;
    char *b;
    int count = 0, files = 0;
    GetModuleFileNameW(NULL, dir, MAX_PATH);
    s = wcsrchr(dir, '\\');
    if (s) {
        *s = 0;
    }
    r = FindResourceW(NULL, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(24));
    if (!r) {
        return;
    }
    g = LoadResource(NULL, r);
    sz = SizeofResource(NULL, r);
    m = g ? (const char *)LockResource(g) : NULL;
    if (!m || !sz) {
        return;
    }
    b = (char *)malloc(sz + 1);
    if (!b) {
        return;
    }
    memcpy(b, m, sz);
    b[sz] = 0;
    for (p = b; (p = strstr(p, "file name=\"")) != NULL;) {
        const char *lt = p, *nm = p + 11, *q = strchr(nm, '"');
        char name[160];
        int d, ok = 1;
        while (lt > b && lt[-1] != '<') {
            char c = lt[-1];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ':')) {
                ok = 0;
                break;
            }
            lt--;
        }
        if (!q) {
            break;
        }
        p = q;
        if (!ok || lt == b || q - nm >= 150 || g_ndll >= 256) {
            continue;
        }
        memcpy(name, nm, q - nm);
        name[q - nm] = 0;
        e = strstr(q, "file>");
        /* </asmv3:file> */
        if (!e) {
            e = b + sz;
        }
        d = g_ndll++;
        MultiByteToWideChar(CP_UTF8, 0, name, -1, g_dllname[d], 64);
        _snwprintf(g_dllpath[d], MAX_PATH, L"%s\\%s", dir, g_dllname[d]);
        files++;
        {
            const char *c = q;
            while ((c = strstr(c, "activatableClass name=\"")) != NULL && c < e) {
                const char *z;
                WCHAR w[160];
                c += 23;
                z = strchr(c, '"');
                if (!z || z > e) {
                    break;
                }
                if (z - c < 150) {
                    char tmp[160];
                    memcpy(tmp, c, z - c);
                    tmp[z - c] = 0;
                    MultiByteToWideChar(CP_UTF8, 0, tmp, -1, w, 160);
                    cat_add(w, d);
                    count++;
                }
                c = z;
            }
        }
        p = e;
    }
    free(b);
    if (files) {
        slog("[act] exe manifest (reg-free WinRT): %d classes in %d DLLs", count, files);
    }
}
static void act_manifest(void)
{
    WCHAR ep[MAX_PATH], dir[MAX_PATH];
    int i;
    GetModuleFileNameW(NULL, ep, MAX_PATH);
    lstrcpyW(dir, ep);
    {
        WCHAR *s = wcsrchr(dir, '\\');
        if (s) {
            *s = 0;
        }
    }
    act_manifest_dir(dir);
    /* framework packages (Microsoft.UI.Xaml, VCLibs, ...) */
    for (i = 1; pkg_dep_path(i, ep); i++) {
        act_manifest_dir(ep);
    }
}
/* Scanning the image's DLLs reads them whole (about 145 MB, most of a second per start), and they change only when the
   image or the layer is updated. So the class names found per DLL are kept in <root>\Layer\catalog.cache, with each
   DLL's name, size and write time; a DLL that still matches takes its names from there, any other is scanned and the
   cache rewritten (to a temporary file, then moved over the old one). Format: "WXRCAT2", then per DLL: name (64
   WCHARs), size, write time, class count, the names NUL-terminated. */
typedef struct {
    WCHAR name[64];
    ULONGLONG size, time;
    DWORD ncls;
} CatCacheDll;
static const char g_catmagic[8] = "WXRCAT2";
static int g_nimg; /* the first g_nimg DLLs are the image's: the ones the cache holds */
/* writes <root>\Layer\catalog.cache: every image DLL with the names the catalog now holds for it */
static void cat_save(void)
{
    WCHAR path[MAX_PATH], tmp[MAX_PATH];
    HANDLE f;
    int i;
    _snwprintf(path, MAX_PATH, L"%ls\\Layer\\catalog.cache", g_wxr_root);
    _snwprintf(tmp, MAX_PATH, L"%ls.%lu.%lu", path, GetCurrentProcessId(), GetCurrentThreadId());
    f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w;
        BOOL ok = WriteFile(f, g_catmagic, 8, &w, NULL);
        for (i = 0; i < g_nimg && ok; i++) {
            CatCacheDll d;
            int k;
            memset(&d, 0, sizeof d);
            lstrcpynW(d.name, g_dllname[i], 64);
            d.size = g_dllsize[i];
            d.time = g_dlltime[i];
            for (k = 0; k < g_ncat; k++) {
                d.ncls += g_cat[k].dll == i;
            }
            ok = WriteFile(f, &d, sizeof d, &w, NULL);
            for (k = 0; k < g_ncat && ok; k++) {
                if (g_cat[k].dll == i) {
                    ok = WriteFile(f, g_cat[k].cls, (DWORD)(wcslen(g_cat[k].cls) + 1) * sizeof(WCHAR), &w, NULL);
                }
            }
        }
        CloseHandle(f);
        if (!ok || !MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(tmp);
        }
    }
}
/* a DLL the catalog listed for a class (it only mentions the name) answered class-not-registered: it is no candidate
   for that class any more in this process. A DLL with no DllGetActivationFactory at all (TokenBroker.dll, a service)
   can never serve one, so that is kept in the cache for the next processes too (until the DLL changes); a DLL that has
   one may serve the class another time (Windows.AccountsControl.dll refused TokenBrokerHelper once). */
static void cat_drop(int i, int persist)
{
    int d = g_cat[i].dll;
    g_cat[i].dll = -1;
    if (persist && g_wxr_on && d >= 0 && d < g_nimg) {
        alock(1);
        cat_save();
        alock(0);
    }
}
static void act_scan_image(int n0)
{
    WCHAR path[MAX_PATH];
    BYTE *b = NULL;
    DWORD sz = 0, got = 0;
    const BYTE **from = (const BYTE **)calloc(n0 ? n0 : 1, sizeof *from);
    int i, scanned = 0, cached = 0, total = 0;
    HANDLE f;
    _snwprintf(path, MAX_PATH, L"%ls\\Layer\\catalog.cache", g_wxr_root);
    if (!from) {
        return;
    }
    f = g_wxr_on ? CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL)
                 : INVALID_HANDLE_VALUE;
    if (f != INVALID_HANDLE_VALUE) {
        sz = GetFileSize(f, NULL);
        b = sz != INVALID_FILE_SIZE && sz > 8 ? (BYTE *)malloc(sz) : NULL;
        if (!b || !ReadFile(f, b, sz, &got, NULL) || got != sz || memcmp(b, g_catmagic, 8)) {
            got = 0;
        }
        CloseHandle(f);
    }
    /* index the cache by DLL: an entry counts only while its name, size and write time match */
    if (got) {
        const BYTE *p = b + 8, *e = b + got;
        while (p + sizeof(CatCacheDll) <= e) {
            const CatCacheDll *d = (const CatCacheDll *)p;
            const WCHAR *w = (const WCHAR *)(p + sizeof *d);
            DWORD k;
            for (k = 0; k < d->ncls && (const BYTE *)w < e; k++) {
                while ((const BYTE *)w < e && *w) {
                    w++;
                }
                w++;
            }
            if ((const BYTE *)w > e) {
                break;
            }
            total++;
            for (i = 0; i < n0; i++) {
                if (!from[i] && g_dllsize[i] == d->size && g_dlltime[i] == d->time &&
                    !lstrcmpiW(g_dllname[i], d->name)) {
                    from[i] = p;
                }
            }
            p = (const BYTE *)w;
        }
    }
    for (i = 0; i < n0; i++) {
        if (from[i]) {
            const CatCacheDll *d = (const CatCacheDll *)from[i];
            const WCHAR *w = (const WCHAR *)(from[i] + sizeof *d);
            DWORD k;
            for (k = 0; k < d->ncls; k++) {
                cat_add(w, i);
                w += wcslen(w) + 1;
            }
            cached++;
        } else {
            scan_file(g_dllpath[i], i);
            scanned++;
        }
    }
    g_nimg = n0;
    if (g_wxr_on && (scanned || cached != total)) {
        cat_save();
    }
    slog("[act] image DLLs: %d from catalog.cache, %d scanned", cached, scanned);
    free(b);
    free(from);
}
static void act_init(void)
{
    WCHAR p[MAX_PATH];
    HMODULE self = NULL;
    int i;
    if (g_actinit) {
        return;
    }
    g_actinit = 1;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)act_init, &self);
    GetModuleFileNameW(self, g_dir, MAX_PATH);
    {
        WCHAR *s = wcsrchr(g_dir, '\\');
        if (s) {
            *s = 0;
        }
    }
    /* WXR (loader layer): the catalog is the image's own files under their original names - <root>\Layer\override
       first (our dcomp.dll), then <root>\Windows\System32. KernelBase.dll is Win7's. */
    if (g_wxr_on) {
        const WCHAR *dirs[2];
        int k;
        dirs[0] = g_wxr_ovr;
        dirs[1] = g_wxr_img;
        for (k = 0; k < 2; k++) {
            WIN32_FIND_DATAW fd;
            HANDLE h;
            _snwprintf(p, MAX_PATH, L"%ls\\*.dll", dirs[k]);
            h = FindFirstFileW(p, &fd);
            if (h == INVALID_HANDLE_VALUE) {
                continue;
            }
            do {
                int j, dup = 0;
                if (!lstrcmpiW(fd.cFileName, L"KernelBase.dll")) {
                    continue;
                }
                for (j = 0; j < g_ndll; j++) {
                    if (!lstrcmpiW(g_dllname[j], fd.cFileName)) {
                        dup = 1;
                    }
                }
                if (!dup && g_ndll < 256) {
                    lstrcpynW(g_dllname[g_ndll], fd.cFileName, 64);
                    _snwprintf(g_dllpath[g_ndll], MAX_PATH, L"%ls\\%ls", dirs[k], fd.cFileName);
                    g_dllsize[g_ndll] = (ULONGLONG)fd.nFileSizeHigh << 32 | fd.nFileSizeLow;
                    g_dlltime[g_ndll] =
                            (ULONGLONG)fd.ftLastWriteTime.dwHighDateTime << 32 | fd.ftLastWriteTime.dwLowDateTime;
                    g_ndll++;
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    {
        int n0 = g_ndll;
        act_sxs_exe();
        act_scan_image(n0);
    }
    act_manifest();
    slog("[act] catalog: %d dlls, %d class names", g_ndll, g_ncat);
}
static HMODULE act_load(int d)
{
    if (!g_dllmod[d]) {
        g_dllmod[d] = LoadLibraryExW(g_dllpath[d], NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!g_dllmod[d]) {
            slog("[act] LoadLibrary %ls failed %lu", g_dllpath[d], GetLastError());
        }
    }
    return g_dllmod[d];
}
/* DisableThreadLibraryCalls (forced): Win7 refuses it for a DLL with static thread-local storage, which needs the
   thread calls; Win10 answers TRUE and keeps them. Win10 DLLs return the answer from DllMain
   (Windows.ApplicationModel.LockScreen.dll), so a refusal failed their load with ERROR_DLL_INIT_FAILED. */
BOOL WINAPI WxrDisableThreadLibraryCalls(HMODULE m)
{
    BYTE *b = (BYTE *)m;
    if (DisableThreadLibraryCalls(m)) {
        return TRUE;
    }
    if (b && *(WORD *)b == IMAGE_DOS_SIGNATURE) {
        IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
        return nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS].VirtualAddress != 0;
    }
    return FALSE;
}
/* LoadLibraryW (forced; exported as "LoadLibraryW" through wxrsys.def so wxrsys's own calls keep kernel32's): the
   same rules as below */
HMODULE WINAPI WxrLoadLibraryW(LPCWSTR n)
{
    HMODULE m = wxr_plain_loadw(n, NULL, 0);
    return m ? m : LoadLibraryExW(n, NULL, 0);
}
__declspec(dllexport) HMODULE WINAPI LoadLibraryExW(LPCWSTR n, HANDLE file, DWORD fl)
{
    typedef HMODULE(WINAPI * F)(LPCWSTR, HANDLE, DWORD);
    static F f;
    HMODULE m;
    int i;
    void *ra = __builtin_return_address(0);
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryExW");
    }
    /* XAML asks DWriteCreateFactory for IDWriteFactory4, and Win7's dwrite stops at IDWriteFactory1, so dynamic
       loads of dwrite.dll get the image's Win10 copy (Win7's stays loaded under its own name). XAML loads dcomp.dll
       the same way; ours is in <root>\Layer\override. msftedit.dll: XAML's TextBox needs Win10's (RichEdit 8), also
       once something has loaded Win7's by name. */
    if (n && (!lstrcmpiW(n, L"dwrite.dll") || !lstrcmpiW(n, L"dcomp.dll") || !lstrcmpiW(n, L"d2d1.dll") ||
              !lstrcmpiW(n, L"msftedit.dll"))) { /* d2d1: Win7's 6.2 crashes on Win10 DWrite objects */
        alock(1);
        act_init();
        alock(0);
        for (i = 0; i < g_ndll; i++) {
            if (!lstrcmpiW(g_dllname[i], n)) {
                m = f(g_dllpath[i], file, fl & ~0x1F00u);
                {
                    static volatile LONG nl;
                    if (InterlockedIncrement(&nl) <= 6) {
                        slog("[ldr] LoadLibraryExW(%ls) -> %ls %p", n, g_dllpath[i], (void *)m);
                    }
                }
                if (m) {
                    return m;
                }
                break;
            }
        }
    }
    if ((m = wxr_plain_loadw(n, file, fl)) != NULL) {
        return m;
    }
    m = f(n, file, fl);
    /* A dynamic lookup of an absent API contract gets the same wxrsys stand-in as a static import. .NET Native /
       CsWinRT do this for api-ms-win-core-com-l1-1-0.dll before resolving CoIncrementMTAUsage. Only that contract:
       for any other one a failed load is the right answer (callers probe api sets this way). */
    if (!m && n && !file && !(fl & 0x6A) && !_wcsicmp(n, L"api-ms-win-core-com-l1-1-0.dll")) {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 20) {
            slog("[ldr] LoadLibraryExW(%ls) failed; using wxrsys contract stand-in", n);
        }
        SetLastError(ERROR_SUCCESS);
        return g_self;
    }
    /* data-file loads of an image DLL's own name (XAML reads its error strings from
       LoadLibraryExW("windows.ui.xaml.dll", AS_DATAFILE)): Win7 has no such file in System32, so hand out the
       image's en-US\<name>.mui, which carries the string tables */
    if (!m && n && (fl & 0x62) && !wcschr(n, L'\\')) {
        WCHAR p[MAX_PATH];
        int h = 0;
        alock(1);
        act_init();
        alock(0);
        /* an image DLL: its real file (resources XAML reads, e.g. Windows.UI.Xaml.Controls.dll) wins */
        for (i = 0; i < g_ndll; i++) {
            if (!lstrcmpiW(g_dllname[i], n)) {
                h = 1;
            }
        }
        _snwprintf(p, MAX_PATH, L"%ls\\en-US\\%ls.mui", g_wxr_img, n);
        if (!h) {
            if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) {
                m = f(p, file, fl & ~0x1F00u);
                slog("[ldr] LoadLibraryExW(%ls, 0x%lx) -> %ls %p", n, fl, p, (void *)m);
                if (m) {
                    return m;
                }
            }
        }
    }
    /* any other bare name of an image DLL the system cannot find (XAML loads Windows.UI.Xaml.Controls.dll and its
       theme DLLs as data files from System32): the image's file */
    if (m || !n || wcschr(n, L'\\') || wcschr(n, L'/')) {
        return m;
    }
    alock(1);
    act_init();
    alock(0);
    {
        DWORD le = GetLastError();
        for (i = 0; i < g_ndll; i++) {
            if (!lstrcmpiW(g_dllname[i], n)) {
                m = f(g_dllpath[i], file, fl & ~0x1F00u);
                slog("[ldr] LoadLibraryExW(%ls, 0x%lx) -> %ls %p", n, fl, g_dllpath[i], (void *)m);
                return m;
            }
        }
        /* a packaged app's DLL loading a sibling by bare name (WinUI 3 loads Microsoft.UI.Xaml.Resources.19H1.dll as
           a datafile): the package directory is on Windows' DLL search path but not here, so resolve the name
           against the caller module's directory. Only when the normal load failed and the file is there. */
        {
            HMODULE cm = NULL;
            WCHAR cp[MAX_PATH], *sl;
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCWSTR)ra, &cm) &&
                cm != g_self && GetModuleFileNameW(cm, cp, MAX_PATH) && (sl = wcsrchr(cp, L'\\')) &&
                (int)(sl - cp) + lstrlenW(n) + 2 < MAX_PATH) {
                lstrcpyW(sl + 1, n);
                if (GetFileAttributesW(cp) != INVALID_FILE_ATTRIBUTES && (m = f(cp, file, fl & ~0x1F00u))) {
                    slog("[ldr] LoadLibraryExW(%ls, 0x%lx) -> caller dir %ls %p", n, fl, cp, (void *)m);
                    return m;
                }
            }
        }
        {
            static volatile LONG nl;
            if (InterlockedIncrement(&nl) <= 30) {
                slog("[ldr] LoadLibraryExW(%ls, 0x%lx) failed, not in the image", n, fl);
            }
        }
        SetLastError(le);
        return NULL;
    }
}
/* Win10 code probes api-set names with GetModuleHandleW (CoreMessaging ties itself to the thread's message loop only
   when ext-ms-win-rtcore-ntuser-window-ext answers): the module the loader binds that api set to (wxr_module_for). */
__declspec(dllexport) HMODULE WINAPI GetModuleHandleW(LPCWSTR n)
{
    typedef HMODULE(WINAPI * F)(LPCWSTR);
    static F f;
    HMODULE m;
    char a[72];
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetModuleHandleW");
    }
    m = f(n);
    /* win32u.dll (Win10's syscall stubs) does not exist on Win7: wxrsys stands in, so GetProcAddress finds the few
       Nt* we implement (NtCreateCompositionInputSink for WinUI 3's InputStateManager) and returns NULL for the rest,
       as a missing export would */
    if (!m && n && g_wxr_on && !lstrcmpiW(n, L"win32u.dll")) {
        HMODULE self = NULL;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)GetModuleHandleW, &self);
        {
            static volatile LONG nl;
            if (InterlockedIncrement(&nl) <= 5) {
                slog("[ldr] GetModuleHandleW(win32u.dll) -> wxrsys stand-in");
            }
        }
        return self;
    }
    if (m || !n || !g_wxr_on || (_wcsnicmp(n, L"api-", 4) && _wcsnicmp(n, L"ext-", 4))) {
        return m;
    }
    WideCharToMultiByte(CP_ACP, 0, n, -1, a, sizeof a, NULL, NULL);
    m = wxr_module_for(a);
    {
        static volatile LONG nl;
        if (InterlockedIncrement(&nl) <= 20) {
            slog("[ldr] GetModuleHandleW(%ls) -> %p", n, (void *)m);
        }
    }
    if (!m) {
        SetLastError(ERROR_MOD_NOT_FOUND);
    }
    return m;
}
/* Win8 token pseudo-handles: GetCurrentProcessToken() = -4, GetCurrentThreadToken() = -5,
   GetCurrentThreadEffectiveToken() = -6. Win7's kernel rejects them (STATUS_INVALID_HANDLE; ApplicationData.Current
   queries TokenUser on -4). */
static HANDLE token_real(HANDLE h, int *own)
{
    HANDLE t = NULL;
    *own = 0;
    if (h != (HANDLE)-4 && h != (HANDLE)-5 && h != (HANDLE)-6) {
        return h;
    }
    if (h != (HANDLE)-4 && OpenThreadToken(GetCurrentThread(), TOKEN_QUERY | TOKEN_QUERY_SOURCE, TRUE, &t)) {
        *own = 1;
        return t;
    }
    if (h == (HANDLE)-5) {
        return NULL; /* no impersonation token */
    }
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_QUERY_SOURCE, &t)) {
        *own = 1;
        return t;
    }
    return h;
}
static void pkg_account_pane(int open);
static int pkg_appcontainer_for(void *ret_addr);
/* wxrpackage.inc */
static ULONG pkg_appcontainer_sid(const WCHAR *family, BYTE *sid, ULONG cap);
static int pkg_appcontainer_client(HANDLE token, void *ret_addr, WCHAR *family);
/* Win8 token classes Win7 does not know: 29 TokenIsAppContainer, 30 TokenCapabilities, 31 TokenAppContainerSid, 32
   TokenAppContainerNumber. Returns 0 = handled, 1 = buffer too small, -1 = not one of them */
static int token_win8_class(HANDLE token, int cls, void *buf, ULONG len, ULONG *ret, void *caller)
{
    WCHAR family[400];
    ULONG need;
    int ac, client;
    if (cls < 29 || cls > 32) {
        return -1;
    }
    /* the app's own code in a UWP app: AppContainer; so is the token of a UWP app TokenBroker serves (wxrpackage.inc) */
    client = pkg_appcontainer_client(token, caller, family);
    ac = client || pkg_appcontainer_for(caller);
    if (cls == 31 && ac) {
        BYTE s[64];
        ULONG sl = pkg_appcontainer_sid(client ? family : NULL, s, sizeof s);
        need = 16 + sl;
        if (ret) {
            *ret = need;
        }
        if (len < need || !buf) {
            return 1;
        }
        memcpy((BYTE *)buf + 16, s, sl);
        *(void **)buf = (BYTE *)buf + 16;
        /* TOKEN_APPCONTAINER_INFORMATION + the SID behind it */
        return 0;
    }
    need = cls == 29 || cls == 32 ? 4 : 8;
    if (ret) {
        *ret = need;
    }
    if (len < need || !buf) {
        return 1;
    }
    memset(buf, 0, need);
    if ((cls == 29 || cls == 32) && ac) {
        *(DWORD *)buf = 1;
    }
    {
        static LONG n;
        if (cls == 29 && InterlockedIncrement(&n) <= 10) {
            slog("[token] TokenIsAppContainer -> %d", ac);
        }
    }
    return 0;
}
/* CheckTokenCapability (Windows 8): does the token carry this capability SID. Win7 tokens carry no capabilities:
   answered "no", successfully (the UserManager service asks it about its RPC callers; the generated thunk failed the
   call). */
__declspec(dllexport) BOOL WINAPI CheckTokenCapability(HANDLE token, PSID cap, PBOOL has)
{
    (void)token;
    (void)cap;
    if (!has) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *has = FALSE;
    return TRUE;
}
__declspec(dllexport) LONG WINAPI NtQueryInformationToken(HANDLE h, int cls, void *buf, ULONG len, ULONG *ret)
{
    typedef LONG(WINAPI * F)(HANDLE, int, void *, ULONG, ULONG *);
    static F f;
    int own, w;
    HANDLE t;
    LONG st;
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationToken");
    }
    /* STATUS_BUFFER_TOO_SMALL */
    if ((w = token_win8_class(h, cls, buf, len, ret, __builtin_return_address(0))) >= 0) {
        return w ? (LONG)0xC0000023 : 0;
    }
    t = token_real(h, &own);
    /* STATUS_NO_TOKEN */
    if (!t) {
        return (LONG)0xC000007C;
    }
    st = f(t, cls, buf, len, ret);
    if (own) {
        CloseHandle(t);
    }
    return st;
}
__declspec(dllexport) BOOL WINAPI GetTokenInformation(HANDLE h, TOKEN_INFORMATION_CLASS cls, LPVOID buf, DWORD len,
                                                      PDWORD ret)
{
    typedef BOOL(WINAPI * F)(HANDLE, TOKEN_INFORMATION_CLASS, LPVOID, DWORD, PDWORD);
    static F f;
    int own;
    HANDLE t;
    BOOL ok;
    DWORD le;
    if (!f) {
        f = (F)GetProcAddress(GetModuleHandleA("advapi32.dll"), "GetTokenInformation");
    }
    {
        int w = token_win8_class(h, (int)cls, buf, len, (ULONG *)ret, __builtin_return_address(0));
        if (w >= 0) {
            if (w) {
                SetLastError(ERROR_INSUFFICIENT_BUFFER);
            }
            return !w;
        }
    }
    t = token_real(h, &own);
    if (!t) {
        SetLastError(ERROR_NO_TOKEN);
        return FALSE;
    }
    ok = f(t, cls, buf, len, ret);
    le = GetLastError();
    if (own) {
        CloseHandle(t);
    }
    {
        static LONG n;
        if (InterlockedIncrement(&n) <= 40) {
            HMODULE m = NULL;
            WCHAR mn[MAX_PATH] = L"?";
            void *ra = __builtin_return_address(0);
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)ra, &m);
            if (m) {
                GetModuleFileNameW(m, mn, MAX_PATH);
            }
            slog("[token] GetTokenInformation(class %d, len %lu) -> %d from %ls+0x%Ix", (int)cls, len, ok,
                 wcsrchr(mn, L'\\') ? wcsrchr(mn, L'\\') + 1 : mn, (ULONG_PTR)ra - (ULONG_PTR)m);
        }
    }
    SetLastError(le);
    return ok;
}

