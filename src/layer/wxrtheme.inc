/* wxrtheme.inc - Windows 8+ theme animations (uxtheme GetThemeAnimationProperty and relatives). Included by wxrsys.c.
 *
 * XAML builds its theme animations (FadeOutThemeAnimation, popups opening, list items moving) from uxtheme's "Animations"
 * and "timingfunction" classes. Win7's uxtheme has neither, so those storyboards were empty: SemanticZoom's letter grid,
 * hidden by a FadeOutThemeAnimation, stayed over the list. Win10's uxtheme cannot open a theme file itself (its logon
 * service does), but the records are plain data in Win10's own aero.msstyles, resource AMAP. They are read from there. */
#include <uxtheme.h>

/* one AMAP record (Win10's VSRECORD): cb bytes of data follow, padded to 8 */
typedef struct {
    int symbol, type, cls, part, state, res, reserved, cb;
} ThmRec;
#define THM_ANIMATION 20000 /* part = storyboard, state = target */
#define THM_TIMING    20100 /* part = timing function */
/* the two theme handles: never valid ones of Win7's uxtheme */
#define THM_H_ANIMATION ((HTHEME)(ULONG_PTR)0x57585231)
#define THM_H_TIMING    ((HTHEME)(ULONG_PTR)0x57585232)
static const BYTE *g_thm;
static DWORD g_thm_cb;
static INIT_ONCE g_thm_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK thm_load(PINIT_ONCE once, PVOID arg, PVOID *ctx)
{
    WCHAR p[MAX_PATH];
    HMODULE m;
    HRSRC r;
    (void)once;
    (void)arg;
    (void)ctx;
    _snwprintf(p, MAX_PATH, L"%ls\\Windows\\Resources\\Themes\\aero\\aero.msstyles", g_wxr_root);
    p[MAX_PATH - 1] = 0;
    m = LoadLibraryExW(p, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (m && (r = FindResourceW(m, L"AMAP", L"AMAP")) != NULL) {
        g_thm_cb = SizeofResource(m, r);
        g_thm = (const BYTE *)LockResource(LoadResource(m, r));
    }
    slog("[theme] animations: %ls -> %lu bytes%s", p, g_thm ? g_thm_cb : 0, g_thm ? "" : " (theme animations stay empty)");
    return TRUE;
}
static const BYTE *thm_find(int type, int part, int state, DWORD *cb)
{
    DWORD o = 0;
    InitOnceExecuteOnce(&g_thm_once, thm_load, NULL, NULL);
    while (g_thm && o + sizeof(ThmRec) <= g_thm_cb) {
        const ThmRec *r = (const ThmRec *)(g_thm + o);
        if (r->cb < 0 || (DWORD)r->cb > g_thm_cb - o - sizeof *r) {
            break;
        }
        if (r->type == 241 + (type == THM_TIMING) && r->symbol == type && r->part == part && r->state == state) {
            *cb = (DWORD)r->cb;
            return (const BYTE *)(r + 1);
        }
        o = (o + (DWORD)sizeof *r + (DWORD)r->cb + 7) & ~7u;
    }
    return NULL;
}
static HRESULT thm_copy(const void *src, DWORD n, void *out, DWORD cb, DWORD *need)
{
    *need = n;
    if (!out || cb < n) {
        return HRESULT_FROM_WIN32(ERROR_MORE_DATA);
    }
    memcpy(out, src, n);
    return S_OK;
}
/* an animation record: size, offset of its properties, offset of its first transform; the transforms follow each
   other, padded to 8 */
static const DWORD *thm_animation(HTHEME h, int storyboard, int target, DWORD *cb)
{
    const DWORD *a = h == THM_H_ANIMATION ? (const DWORD *)thm_find(THM_ANIMATION, storyboard, target, cb) : NULL;
    if (!a || *cb < 12 || a[1] > *cb || *cb - a[1] < 36 || a[2] > *cb) {
        return NULL;
    }
    return a;
}

typedef HTHEME(WINAPI *OpenThemeData_)(HWND, LPCWSTR);
typedef HRESULT(WINAPI *CloseThemeData_)(HTHEME);
static FARPROC thm_win7(const char *name)
{
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    if (!ux) {
        ux = LoadLibraryW(L"uxtheme.dll");
    }
    return ux ? GetProcAddress(ux, name) : NULL;
}
__declspec(dllexport) HTHEME WINAPI WxrOpenThemeData(HWND w, LPCWSTR classes)
{
    static OpenThemeData_ real;
    if (classes && (!lstrcmpiW(classes, L"Animations") || !lstrcmpiW(classes, L"timingfunction"))) {
        InitOnceExecuteOnce(&g_thm_once, thm_load, NULL, NULL);
        if (g_thm) {
            return (classes[0] | 32) == 'a' ? THM_H_ANIMATION : THM_H_TIMING;
        }
    }
    if (!real) {
        real = (OpenThemeData_)thm_win7("OpenThemeData");
    }
    return real ? real(w, classes) : NULL;
}
__declspec(dllexport) HRESULT WINAPI WxrCloseThemeData(HTHEME h)
{
    static CloseThemeData_ real;
    if (h == THM_H_ANIMATION || h == THM_H_TIMING) {
        return S_OK;
    }
    if (!real) {
        real = (CloseThemeData_)thm_win7("CloseThemeData");
    }
    return real ? real(h) : E_HANDLE;
}
__declspec(dllexport) HRESULT WINAPI WxrGetThemeAnimationProperty(HTHEME h, int storyboard, int target, int prop, void *out,
                                                                  DWORD cb, DWORD *need)
{
    DWORD n, k = prop >= 256 ? prop - 250 : prop; /* TAP_FLAGS .. TAP_ZORDER, then 256 .. 258: nine DWORDs */
    const DWORD *a;
    if (!out || !need || k > 8) {
        return E_INVALIDARG;
    }
    *need = 0;
    if (!(a = thm_animation(h, storyboard, target, &n))) {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    return thm_copy((const BYTE *)a + a[1] + k * 4, 4, out, cb, need);
}
__declspec(dllexport) HRESULT WINAPI WxrGetThemeAnimationTransform(HTHEME h, int storyboard, int target, DWORD index,
                                                                   void *out, DWORD cb, DWORD *need)
{
    /* TA_TRANSFORM_TYPE -> size, from Win10 uxtheme's typeConvertTbl */
    static const struct {
        DWORD type, size;
    } sizes[] = {{0, 44}, {1, 44}, {2, 28}, {3, 52}, {256, 44}, {257, 44}, {258, 56}, {259, 56}, {260, 56}};
    DWORD n, o, i, k;
    const DWORD *a;
    if (!need) {
        return E_INVALIDARG;
    }
    *need = 0;
    if (!(a = thm_animation(h, storyboard, target, &n))) {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    if (index >= *(const DWORD *)((const BYTE *)a + a[1] + 4)) {
        return E_INVALIDARG;
    }
    for (i = 0, o = a[2]; n >= 4 && o <= n - 4; i++) {
        const BYTE *t = (const BYTE *)a + o;
        for (k = 0; k < ARRAYSIZE(sizes) && sizes[k].type != *(const DWORD *)t; k++) {
        }
        if (k == ARRAYSIZE(sizes) || sizes[k].size > n - o) {
            break;
        }
        if (i == index) {
            return thm_copy(t, sizes[k].size, out, cb, need);
        }
        o += (sizes[k].size + 7) & ~7u;
    }
    return E_INVALIDARG;
}
__declspec(dllexport) HRESULT WINAPI WxrGetThemeTimingFunction(HTHEME h, int id, void *out, DWORD cb, DWORD *need)
{
    DWORD n;
    const BYTE *t;
    if (!need) {
        return E_INVALIDARG;
    }
    *need = 0;
    t = h == THM_H_TIMING ? thm_find(THM_TIMING, id, 0, &n) : NULL;
    return t ? thm_copy(t, n, out, cb, need) : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
