/* dcomp_wallpaper.c - the blurred desktop wallpaper behind Mica: Compositor.TryCreateBlurredWallpaperBackdropBrush
 * (ICompositorWithBlurredWallpaperBackdropBrush, Windows 11). WinUI's Mica (MicaController, BackdropMaterial) asks for it and blends its
 * tint and luminosity layers over it (dcomp_render.c draws that effect graph); apps that do not ask never get it.
 *
 * Win7 has no such brush: the picture is built here the way Windows lays out the wallpaper - the composed file Win7 keeps
 * (SPI_GETDESKWALLPAPER, TranscodedWallpaper.jpg, decoded by WIC), placed on each monitor by WallpaperStyle / TileWallpaper over the
 * desktop colour - at 1/8 of the virtual screen, blurred (three box passes ~ a Gaussian), and drawn back scaled up under the window,
 * aligned to where the window is on the screen. It follows the window when it moves and the wallpaper when it changes (slideshows too). */
#include "dcomp_priv.h"
#include <wincodec.h>

#define WP_SCALE  8 /* the picture is kept at 1/8 of the screen: the blur hides the detail anyway */
#define WP_RADIUS 6 /* box radius in those pixels; three passes ~ a Gaussian of about 50 screen pixels */

/* CompositionBackdropBrush: made by TryCreateBlurredWallpaperBackdropBrush / CreateHostBackdropBrush */
typedef struct BdBrush {
    CObj o;
    BYTE wallpaper, host;
} BdBrush;
BOOL dc_wallpaper_brush(CObj *b)
{
    return b && b->cls == CLS_CompositionBackdropBrush && ((BdBrush *)b)->wallpaper;
}
/* 0 not a backdrop brush, 1 what the app drew behind (CreateBackdropBrush), 2 behind the window (CreateHostBackdropBrush), 3 Mica's wallpaper */
int dc_backdrop_kind(CObj *b)
{
    return !b || b->cls != CLS_CompositionBackdropBrush ? 0
           : ((BdBrush *)b)->wallpaper                  ? 3
           : ((BdBrush *)b)->host                       ? 2
                                                        : 1;
}
void dc_backdrop_set_host(CObj *b)
{
    if (b && b->cls == CLS_CompositionBackdropBrush) {
        ((BdBrush *)b)->host = 1;
    }
}

/* ---- the picture (CPU, shared by every window of the process) ---- */
/* the picture; the settings check (one thread builds) */
static SRWLOCK g_wp_lock = SRWLOCK_INIT, g_wp_check = SRWLOCK_INIT;
/* 1/8-size blurred picture of the virtual screen (BGRA, opaque) */
static DWORD *g_wp_px;
static int g_wp_sw, g_wp_sh;
static RECT g_wp_virt;         /* the virtual screen it covers */
static volatile LONG g_wp_ver; /* bumped whenever the picture changes */
static WCHAR g_wp_key[MAX_PATH + 160];
static DWORD g_wp_checked;

static BOOL CALLBACK wp_mon_key(HMONITOR m, HDC dc, LPRECT r, LPARAM lp)
{
    WCHAR *k = (WCHAR *)lp, s[48];
    (void)m;
    (void)dc;
    wsprintfW(s, L"|%ld,%ld,%ld,%ld", r->left, r->top, r->right, r->bottom);
    if (lstrlenW(k) + lstrlenW(s) < MAX_PATH + 150) {
        lstrcatW(k, s);
    }
    return TRUE;
}
static void wp_reg(const WCHAR *name, WCHAR *out, DWORD cch)
{
    DWORD sz = cch * sizeof(WCHAR);
    out[0] = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", name, RRF_RT_REG_SZ, NULL, out, &sz) !=
        ERROR_SUCCESS) {
        out[0] = 0;
    }
}
/* everything the picture depends on, as one string */
static void wp_make_key(WCHAR *key, WCHAR *path)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    WCHAR style[16], tile[16];
    path[0] = 0;
    SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
    memset(&fa, 0, sizeof fa);
    if (path[0]) {
        GetFileAttributesExW(path, GetFileExInfoStandard, &fa);
    }
    wp_reg(L"WallpaperStyle", style, 16);
    wp_reg(L"TileWallpaper", tile, 16);
    wsprintfW(key, L"%ls|%08lX%08lX|%ls|%ls|%06lX|%d,%d,%d,%d", path, fa.ftLastWriteTime.dwHighDateTime,
              fa.ftLastWriteTime.dwLowDateTime, style, tile, (unsigned long)GetSysColor(COLOR_DESKTOP),
              GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
              GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
    EnumDisplayMonitors(NULL, NULL, wp_mon_key, (LPARAM)key);
}

/* the image scaled to dw x dh (32bpp premultiplied BGRA), caller frees */
static DWORD *wp_scaled(IWICImagingFactory *f, IWICBitmapSource *src, int dw, int dh)
{
    IWICBitmapScaler *sc = NULL;
    DWORD *px = NULL;
    WICRect r;
    if (dw < 1 || dh < 1 || dw > 8192 || dh > 8192) {
        return NULL;
    }
    if (FAILED(IWICImagingFactory_CreateBitmapScaler(f, &sc)) ||
        FAILED(IWICBitmapScaler_Initialize(sc, src, (UINT)dw, (UINT)dh, WICBitmapInterpolationModeFant))) {
        if (sc) {
            IWICBitmapScaler_Release(sc);
        }
        return NULL;
    }
    px = (DWORD *)HeapAlloc(GetProcessHeap(), 0, (size_t)dw * dh * 4);
    r.X = 0;
    r.Y = 0;
    r.Width = dw;
    r.Height = dh;
    if (px && FAILED(IWICBitmapScaler_CopyPixels(sc, &r, (UINT)dw * 4, (UINT)dw * dh * 4, (BYTE *)px))) {
        HeapFree(GetProcessHeap(), 0, px);
        px = NULL;
    }
    IWICBitmapScaler_Release(sc);
    return px;
}
/* copy img (iw x ih, placed with its top-left at (x, y) in picture pixels) into the picture, inside clip */
static void wp_blit(DWORD *dst, int sw, int sh, const DWORD *img, int iw, int ih, int x, int y, const RECT *clip)
{
    int l = x > clip->left ? x : clip->left, t = y > clip->top ? y : clip->top,
        r = x + iw < clip->right ? x + iw : clip->right, b = y + ih < clip->bottom ? y + ih : clip->bottom, j;
    if (l < 0) {
        l = 0;
    }
    if (t < 0) {
        t = 0;
    }
    if (r > sw) {
        r = sw;
    }
    if (b > sh) {
        b = sh;
    }
    for (j = t; j < b; j++) {
        memcpy(dst + (size_t)j * sw + l, img + (size_t)(j - y) * iw + (l - x), (size_t)(r - l) * 4);
    }
}
/* one box pass along rows (step 1) or columns (step = width), edges clamped */
static void wp_box(DWORD *p, DWORD *tmp, int n, int lines, int step, int line_step, int rad)
{
    int L, i;
    for (L = 0; L < lines; L++) {
        DWORD *row = p + (size_t)L * line_step;
        int s[3] = {0, 0, 0}, k, w = 2 * rad + 1;
        for (k = -rad; k <= rad; k++) {
            DWORD c = row[(size_t)(k < 0 ? 0 : k >= n ? n - 1 : k) * step];
            s[0] += c & 255;
            s[1] += (c >> 8) & 255;
            s[2] += (c >> 16) & 255;
        }
        for (i = 0; i < n; i++) {
            DWORD in, out;
            int a = i + rad + 1, o = i - rad;
            tmp[i] = 0xFF000000u | (DWORD)(s[2] / w) << 16 | (DWORD)(s[1] / w) << 8 | (DWORD)(s[0] / w);
            in = row[(size_t)(a >= n ? n - 1 : a) * step];
            out = row[(size_t)(o < 0 ? 0 : o) * step];
            s[0] += (int)(in & 255) - (int)(out & 255);
            s[1] += (int)((in >> 8) & 255) - (int)((out >> 8) & 255);
            s[2] += (int)((in >> 16) & 255) - (int)((out >> 16) & 255);
        }
        for (i = 0; i < n; i++) {
            row[(size_t)i * step] = tmp[i];
        }
    }
}
typedef struct WpLayout {
    IWICImagingFactory *f;
    IWICBitmapSource *src;
    int iw, ih, style, tile;
    DWORD *px;
    int sw, sh;
    RECT virt;
    DWORD *tiled;
    int tw, th;
} WpLayout;
static BOOL CALLBACK wp_place(HMONITOR m, HDC dc, LPRECT mr, LPARAM lp)
{
    WpLayout *L = (WpLayout *)lp;
    RECT clip;
    double k;
    int dx, dy, dw, dh;
    DWORD *img;
    (void)m;
    (void)dc;
    clip.left = (mr->left - L->virt.left) / WP_SCALE;
    clip.top = (mr->top - L->virt.top) / WP_SCALE;
    clip.right = (mr->right - L->virt.left + WP_SCALE - 1) / WP_SCALE;
    clip.bottom = (mr->bottom - L->virt.top + WP_SCALE - 1) / WP_SCALE;
    if (L->tile) { /* tiled from the primary monitor's origin, over the whole desktop */
        int ox, oy, x, y;
        if (!L->tiled) {
            return TRUE;
        }
        ox = ((0 - L->virt.left) / WP_SCALE) % L->tw;
        if (ox > 0) {
            ox -= L->tw;
        }
        oy = ((0 - L->virt.top) / WP_SCALE) % L->th;
        if (oy > 0) {
            oy -= L->th;
        }
        for (y = oy; y < clip.bottom; y += L->th) {
            for (x = ox; x < clip.right; x += L->tw) {
                wp_blit(L->px, L->sw, L->sh, L->tiled, L->tw, L->th, x, y, &clip);
            }
        }
        return TRUE;
    }
    dw = mr->right - mr->left;
    dh = mr->bottom - mr->top;
    switch (L->style) {
    case 2:
        break; /* stretch */
    case 6:
        k = (double)dw / L->iw < (double)dh / L->ih ? (double)dw / L->iw : (double)dh / L->ih;
        dw = (int)(L->iw * k + 0.5);
        /* fit */
        dh = (int)(L->ih * k + 0.5);
        break;
    case 10:
        k = (double)dw / L->iw > (double)dh / L->ih ? (double)dw / L->iw : (double)dh / L->ih;
        dw = (int)(L->iw * k + 0.5);
        /* fill */
        dh = (int)(L->ih * k + 0.5);
        break;
    default:
        dw = L->iw;
        /* center */
        dh = L->ih;
        break;
    }
    dx = mr->left + ((mr->right - mr->left) - dw) / 2;
    dy = mr->top + ((mr->bottom - mr->top) - dh) / 2;
    img = wp_scaled(L->f, L->src, (dw + WP_SCALE / 2) / WP_SCALE, (dh + WP_SCALE / 2) / WP_SCALE);
    if (!img) {
        return TRUE;
    }
    wp_blit(L->px, L->sw, L->sh, img, (dw + WP_SCALE / 2) / WP_SCALE, (dh + WP_SCALE / 2) / WP_SCALE,
            (dx - L->virt.left) / WP_SCALE, (dy - L->virt.top) / WP_SCALE, &clip);
    HeapFree(GetProcessHeap(), 0, img);
    return TRUE;
}
/* builds the picture for the current settings; FALSE leaves the old one */
static BOOL wp_build(const WCHAR *path)
{
    WpLayout L;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *fr = NULL;
    IWICFormatConverter *cv = NULL;
    DWORD bg, *tmp;
    COLORREF c = GetSysColor(COLOR_DESKTOP);
    int i;
    WCHAR v[16];
    UINT iw = 0, ih = 0;
    memset(&L, 0, sizeof L);
    L.virt.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    L.virt.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    L.virt.right = L.virt.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    L.virt.bottom = L.virt.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    L.sw = (L.virt.right - L.virt.left + WP_SCALE - 1) / WP_SCALE;
    L.sh = (L.virt.bottom - L.virt.top + WP_SCALE - 1) / WP_SCALE;
    if (L.sw < 1 || L.sh < 1 || !(L.px = (DWORD *)HeapAlloc(GetProcessHeap(), 0, (size_t)L.sw * L.sh * 4))) {
        return FALSE;
    }
    bg = 0xFF000000u | (DWORD)GetRValue(c) << 16 | (DWORD)GetGValue(c) << 8 | GetBValue(c);
    for (i = 0; i < L.sw * L.sh; i++) {
        L.px[i] = bg;
    }
    wp_reg(L"WallpaperStyle", v, 16);
    L.style = _wtoi(v);
    wp_reg(L"TileWallpaper", v, 16);
    L.tile = _wtoi(v) == 1;
    if (path[0] &&
        SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory,
                                   (void **)&L.f)) &&
        SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(L.f, path, NULL, GENERIC_READ,
                                                               WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &fr)) &&
        SUCCEEDED(IWICImagingFactory_CreateFormatConverter(L.f, &cv)) &&
        SUCCEEDED(IWICFormatConverter_Initialize(cv, (IWICBitmapSource *)fr, &GUID_WICPixelFormat32bppPBGRA,
                                                 WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(IWICFormatConverter_GetSize(cv, &iw, &ih)) && iw && ih) {
        L.src = (IWICBitmapSource *)cv;
        L.iw = (int)iw;
        L.ih = (int)ih;
        if (L.tile) {
            L.tw = ((int)iw + WP_SCALE / 2) / WP_SCALE;
            L.th = ((int)ih + WP_SCALE / 2) / WP_SCALE;
            if (L.tw < 1) {
                L.tw = 1;
            }
            if (L.th < 1) {
                L.th = 1;
            }
            L.tiled = wp_scaled(L.f, L.src, L.tw, L.th);
        }
        EnumDisplayMonitors(NULL, NULL, wp_place, (LPARAM)&L);
        if (L.tiled) {
            HeapFree(GetProcessHeap(), 0, L.tiled);
        }
    } else if (path[0]) {
        comp_log("wallpaper: '%ls' could not be decoded: desktop colour only\n", path);
    }
    if (cv) {
        IWICFormatConverter_Release(cv);
    }
    if (fr) {
        IWICBitmapFrameDecode_Release(fr);
    }
    if (dec) {
        IWICBitmapDecoder_Release(dec);
    }
    if (L.f) {
        IWICImagingFactory_Release(L.f);
    }
    if ((tmp = (DWORD *)HeapAlloc(GetProcessHeap(), 0, (size_t)(L.sw > L.sh ? L.sw : L.sh) * 4)) != NULL) {
        for (i = 0; i < 3; i++) {
            wp_box(L.px, tmp, L.sw, L.sh, 1, L.sw, WP_RADIUS);
            wp_box(L.px, tmp, L.sh, L.sw, L.sw, 1, WP_RADIUS);
        }
        HeapFree(GetProcessHeap(), 0, tmp);
    }
    AcquireSRWLockExclusive(&g_wp_lock);
    if (g_wp_px) {
        HeapFree(GetProcessHeap(), 0, g_wp_px);
    }
    g_wp_px = L.px;
    g_wp_sw = L.sw;
    g_wp_sh = L.sh;
    g_wp_virt = L.virt;
    InterlockedIncrement(&g_wp_ver);
    ReleaseSRWLockExclusive(&g_wp_lock);
    comp_log("wallpaper: '%ls' style %d%s laid out over %ldx%ld at 1/%d (%dx%d), blurred\n", path, L.style,
             L.tile ? " tiled" : "", L.virt.right - L.virt.left, L.virt.bottom - L.virt.top, WP_SCALE, L.sw, L.sh);
    return TRUE;
}
/* rebuilds the picture when a setting changed; force: check now, else at most once a second. TRUE = it changed */
static BOOL wp_refresh(BOOL force)
{
    WCHAR key[MAX_PATH + 160], path[MAX_PATH];
    DWORD now = GetTickCount();
    BOOL r = FALSE;
    if (!force && g_wp_px && now - g_wp_checked < 1000) {
        return FALSE;
    }
    if (!TryAcquireSRWLockExclusive(&g_wp_check)) {
        return FALSE; /* another thread is checking */
    }
    g_wp_checked = now;
    wp_make_key(key, path);
    if (!g_wp_px || lstrcmpW(key, g_wp_key)) {
        lstrcpynW(g_wp_key, key, MAX_PATH + 160);
        r = wp_build(path);
    }
    ReleaseSRWLockExclusive(&g_wp_check);
    return r;
}

/* ---- windows showing it: repainted when they move or the wallpaper changes ---- */
typedef struct WpWin {
    HWND target, top;
} WpWin;
static WpWin g_wp_win[16];
static int g_wp_nwin;
static HWINEVENTHOOK g_wp_hook;
static UINT_PTR g_wp_timer;
static void CALLBACK wp_moved(HWINEVENTHOOK h, DWORD ev, HWND w, LONG obj, LONG child, DWORD tid, DWORD ms)
{
    int i;
    (void)h;
    (void)ev;
    (void)tid;
    (void)ms;
    if (obj != OBJID_WINDOW || child != CHILDID_SELF || !w) {
        return;
    }
    for (i = 0; i < g_wp_nwin; i++) {
        if (g_wp_win[i].top == w && IsWindow(g_wp_win[i].target)) {
            InvalidateRect(g_wp_win[i].target, NULL, FALSE);
        }
    }
}
static void CALLBACK wp_tick(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    int i, n = 0;
    (void)h;
    (void)m;
    (void)id;
    (void)t;
    for (i = 0; i < g_wp_nwin; i++) {
        if (IsWindow(g_wp_win[i].target)) {
            g_wp_win[n++] = g_wp_win[i];
        }
    }
    g_wp_nwin = n;
    if (!n) {
        KillTimer(NULL, g_wp_timer);
        g_wp_timer = 0;
        return;
    }
    if (wp_refresh(TRUE)) {
        for (i = 0; i < n; i++) {
            InvalidateRect(g_wp_win[i].target, NULL, FALSE);
        }
    }
}
static void wp_track(HWND target) /* on the window's (UI) thread: the hook and the timer run there */
{
    int i;
    HWND top = GetAncestor(target, GA_ROOT);
    for (i = 0; i < g_wp_nwin; i++) {
        if (g_wp_win[i].target == target) {
            g_wp_win[i].top = top;
            return;
        }
    }
    if (g_wp_nwin < 16) {
        g_wp_win[g_wp_nwin].target = target;
        g_wp_win[g_wp_nwin].top = top;
        g_wp_nwin++;
    }
    if (!g_wp_hook) {
        g_wp_hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, NULL, wp_moved,
                                    GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
    }
    if (!g_wp_timer) {
        g_wp_timer = SetTimer(NULL, 0, 2000, wp_tick);
    }
}

/* ---- the picture on a device: the D2D bitmap, placed under the window by a 2D affine transform effect ---- */
static ID2D1Bitmap1 *g_wp_bmp;
static ID2D1Device *g_wp_bmpdev;
static LONG g_wp_bmpver;
static const GUID CLSID_D2D12DAffine_ = {0x6AA97485, 0x6354, 0x4CFC, {0x90, 0x8C, 0xE4, 0xA7, 0x4F, 0x62, 0xC9, 0x6C}};
#define FXW(o, k, T) ((T)(*(void ***)(o))[k]) /* ID2D1Effect: 9 SetValue, 14 SetInput, 18 GetOutput */
/* the blurred wallpaper under rt's current transform: rt draws into the client area of `target`, so the picture lands where the desktop
   is behind the window. NULL when it cannot be made. Caller releases. */
ID2D1Image *dc_wallpaper_image(ID2D1DeviceContext *rt, HWND target)
{
    ID2D1Device *dev = NULL;
    ID2D1Bitmap1 *bmp = NULL;
    ID2D1Image *out;
    POINT o = {0, 0};
    D2D1_MATRIX_3X2_F s;
    RECT virt;
    int sw = 0, sh = 0;
    if (!rt || !target) {
        return NULL;
    }
    wp_refresh(FALSE);
    wp_track(target);
    ID2D1DeviceContext_GetDevice(rt, &dev);
    AcquireSRWLockExclusive(&g_wp_lock);
    if (g_wp_px && (!g_wp_bmp || g_wp_bmpdev != dev || g_wp_bmpver != g_wp_ver)) {
        D2D1_BITMAP_PROPERTIES1 bp;
        D2D1_SIZE_U sz;
        ID2D1Bitmap1 *b = NULL;
        HRESULT hr;
        memset(&bp, 0, sizeof bp);
        bp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        bp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        bp.dpiX = bp.dpiY = 96;
        sz.width = (UINT32)g_wp_sw;
        sz.height = (UINT32)g_wp_sh;
        hr = rt->lpVtbl->CreateBitmap(rt, sz, g_wp_px, (UINT32)g_wp_sw * 4, &bp, &b);
        if (SUCCEEDED(hr)) {
            if (g_wp_bmp) {
                UREL(g_wp_bmp);
            }
            if (g_wp_bmpdev) {
                UREL(g_wp_bmpdev);
            }
            g_wp_bmp = b;
            g_wp_bmpdev = dev;
            if (dev) {
                IUnknown_AddRef((IUnknown *)dev);
            }
            g_wp_bmpver = g_wp_ver;
        } else {
            static LONG nl;
            if (InterlockedIncrement(&nl) <= 3) {
                comp_log("wallpaper: bitmap %dx%d failed 0x%08lX\n", g_wp_sw, g_wp_sh, (unsigned long)hr);
            }
        }
    }
    if (g_wp_bmp && g_wp_bmpdev == dev) {
        bmp = g_wp_bmp;
        IUnknown_AddRef((IUnknown *)bmp);
        virt = g_wp_virt;
        sw = g_wp_sw;
        sh = g_wp_sh;
    }
    ReleaseSRWLockExclusive(&g_wp_lock);
    if (dev) {
        UREL(dev);
    }
    if (!bmp || sw < 1 || sh < 1) {
        if (bmp) {
            UREL(bmp);
        }
        return NULL;
    }
    ClientToScreen(target, &o);
    s._11 = (float)(virt.right - virt.left) / sw;
    s._12 = 0;
    s._21 = 0;
    /* picture pixel -> window pixel */
    s._22 = (float)(virt.bottom - virt.top) / sh;
    s._31 = (float)(virt.left - o.x);
    s._32 = (float)(virt.top - o.y);
    out = (ID2D1Image *)dc_place_image(rt, bmp, &s);
    UREL(bmp);
    return out;
}
/* `img` placed in rt's current drawing space, given its pixel -> target pixel matrix `s` (2D affine: s times the inverse of rt's transform) */
void *dc_place_image(ID2D1DeviceContext *rt, void *img, const D2D1_MATRIX_3X2_F *s)
{
    IUnknown *fx = NULL;
    ID2D1Image *out = NULL;
    D2D1_MATRIX_3X2_F w, iw, m;
    UINT32 v;
    float det;
    DCB_(GetTransform, rt, &w);
    det = w._11 * w._22 - w._12 * w._21;
    if (det > -1e-6f && det < 1e-6f) {
        return NULL;
    }
    iw._11 = w._22 / det;
    iw._12 = -w._12 / det;
    iw._21 = -w._21 / det;
    iw._22 = w._11 / det;
    iw._31 = -(w._31 * iw._11 + w._32 * iw._21);
    iw._32 = -(w._31 * iw._12 + w._32 * iw._22);
    m._11 = s->_11 * iw._11 + s->_12 * iw._21;
    m._12 = s->_11 * iw._12 + s->_12 * iw._22;
    m._21 = s->_21 * iw._11 + s->_22 * iw._21;
    m._22 = s->_21 * iw._12 + s->_22 * iw._22;
    m._31 = s->_31 * iw._11 + s->_32 * iw._21 + iw._31;
    m._32 = s->_31 * iw._12 + s->_32 * iw._22 + iw._32;
    if (FAILED(ID2D1DeviceContext_CreateEffect(rt, &CLSID_D2D12DAffine_, (ID2D1Effect **)&fx)) || !fx) {
        return NULL;
    }
    FXW(fx, 14, void(STDMETHODCALLTYPE *)(void *, UINT32, ID2D1Image *, BOOL))(fx, 0, (ID2D1Image *)img, TRUE);
    v = 5;
    /* high quality cubic */
    FXW(fx, 9, HRESULT(STDMETHODCALLTYPE *)(void *, UINT32, D2D1_PROPERTY_TYPE, const BYTE *, UINT32))(
            fx, 0, D2D1_PROPERTY_TYPE_ENUM, (const BYTE *)&v, 4);
    v = 1;
    /* hard border */
    FXW(fx, 9, HRESULT(STDMETHODCALLTYPE *)(void *, UINT32, D2D1_PROPERTY_TYPE, const BYTE *, UINT32))(
            fx, 1, D2D1_PROPERTY_TYPE_ENUM, (const BYTE *)&v, 4);
    FXW(fx, 9, HRESULT(STDMETHODCALLTYPE *)(void *, UINT32, D2D1_PROPERTY_TYPE, const BYTE *, UINT32))(
            fx, 2, D2D1_PROPERTY_TYPE_MATRIX_3X2, (const BYTE *)&m, sizeof m);
    FXW(fx, 18, void(STDMETHODCALLTYPE *)(void *, ID2D1Image **))(fx, &out);
    UREL(fx);
    return out;
}

/* ---- ICompositorWithBlurredWallpaperBackdropBrush {0D8FB190-F122-5B8D-9FDD-543B0D8EB7F3} (IInspectable + one method) ---- */
static volatile LONG g_wp_asked;
static HRESULT STDMETHODCALLTYPE wp_try_create(void *This, void **result)
{
    CObj *c = OBJ_OF(This), *o;
    HRESULT hr;
    if (!result) {
        return E_POINTER;
    }
    *result = NULL;
    o = comp_new(CLS_CompositionBackdropBrush, c);
    if (!o) {
        return E_OUTOFMEMORY;
    }
    g_wp_asked = 1;
    ((BdBrush *)o)->wallpaper = 1;
    hr = comp_qi(o, &IID_Windows_UI_Composition_ICompositionBackdropBrush, result);
    comp_release(o);
    {
        static LONG nl;
        if (InterlockedIncrement(&nl) <= 3) {
            comp_log("TryCreateBlurredWallpaperBackdropBrush -> 0x%08lX (Mica)\n", (unsigned long)hr);
        }
    }
    return hr;
}
BOOL dc_wallpaper_asked(void)
{
    return g_wp_asked;
}
static const void *const VT_WpComp[] = {(void *)cv_QI,
                                        (void *)cv_AddRef,
                                        (void *)cv_Release,
                                        (void *)cv_GetIids,
                                        (void *)cv_GetRuntimeClassName,
                                        (void *)cv_GetTrustLevel,
                                        (void *)wp_try_create};
HRESULT dc_wallpaper_compositor_qi(CObj *o, REFIID r, void **p)
{
    Compositor *c = (Compositor *)o;
    /* the IID of ICompositorWithBlurredWallpaperBackdropBrush */
    if (!IsEqualGUID(r, &DCIID_RefuseMica)) {
        return E_NOINTERFACE;
    }
    c->dcview[17].vt = VT_WpComp;
    c->dcview[17].obj = o;
    comp_addref(o);
    *p = &c->dcview[17];
    return S_OK;
}
/* ---- the system backdrop of a XAML window (ICompositionSupportsSystemBackdrop, asked through wxrsys' wrap of XAML's Window QI) ----
   WinUI 2's MicaController keeps it as a weak reference (IWeakReferenceSource) and sets the Mica brush - or its fallback colour while
   the window is inactive - with put_SystemBackdrop. The brush is drawn under the content of that window's targets (dcomp_render.c). */
typedef struct SbHost {
    CView sb, wrs, wr;
    LONG ref;
    void *window;
    DWORD tid;
    CObj *brush;
} SbHost;
static SbHost *g_sb[8];
static int g_nsb;
static SRWLOCK g_sb_lock = SRWLOCK_INIT;
static const GUID IID_SysBackdrop_ = {0x397DAFE4, 0xB6C2, 0x5BB9, {0x95, 0x1D, 0xF5, 0x70, 0x7D, 0xE8, 0xB7, 0xBC}};
static const GUID IID_WeakRefSource_ = {0x00000038, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID IID_WeakRef_ = {0x00000037, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID IID_Inspectable_ = {0xAF86E2E0, 0xB12D, 0x4C6A, {0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90}};
#define SB_OF(This) ((SbHost *)((CView *)(This))->obj)
static ULONG STDMETHODCALLTYPE sb_AddRef(void *This)
{
    return (ULONG)InterlockedIncrement(&SB_OF(This)->ref);
}
/* lives as long as the process: XAML windows are not torn down before it */
static ULONG STDMETHODCALLTYPE sb_Release(void *This)
{
    return (ULONG)InterlockedDecrement(&SB_OF(This)->ref);
}
static HRESULT STDMETHODCALLTYPE sb_QI(void *This, REFIID r, void **p)
{
    SbHost *h = SB_OF(This);
    if (!p) {
        return E_POINTER;
    }
    *p = NULL;
    if (IsEqualGUID(r, &IID_IUnknown) || IsEqualGUID(r, &IID_Inspectable_) || IsEqualGUID(r, &IID_SysBackdrop_)) {
        *p = &h->sb;
    } else if (IsEqualGUID(r, &IID_WeakRefSource_)) {
        *p = &h->wrs;
    } else {
        return E_NOINTERFACE;
    }
    sb_AddRef(This);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sb_GetIids(void *This, ULONG *n, IID **iids)
{
    (void)This;
    if (!n || !iids) {
        return E_POINTER;
    }
    *iids = (IID *)CoTaskMemAlloc(sizeof(IID));
    if (!*iids) {
        return E_OUTOFMEMORY;
    }
    **iids = IID_SysBackdrop_;
    *n = 1;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sb_GetRuntimeClassName(void *This, HSTRING *s)
{
    (void)This;
    return WindowsCreateString(L"Windows.UI.Xaml.Window", 22, s);
}
static HRESULT STDMETHODCALLTYPE sb_GetTrustLevel(void *This, int *t)
{
    (void)This;
    if (!t) {
        return E_POINTER;
    }
    *t = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sb_get(void *This, void **r)
{
    SbHost *h = SB_OF(This);
    HRESULT hr = S_OK;
    if (!r) {
        return E_POINTER;
    }
    *r = NULL;
    AcquireSRWLockShared(&g_sb_lock);
    if (h->brush) {
        hr = comp_qi(h->brush, &IID_Windows_UI_Composition_ICompositionBrush, r);
    }
    ReleaseSRWLockShared(&g_sb_lock);
    return hr;
}
static BOOL CALLBACK sb_redraw(HWND w, LPARAM lp)
{
    (void)lp;
    RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
    return TRUE;
}
static HRESULT STDMETHODCALLTYPE sb_put(void *This, void *brush)
{
    SbHost *h = SB_OF(This);
    CObj *b = brush ? comp_obj_of_any(brush, "SystemBackdrop") : NULL, *old;
    static LONG nl;
    if (b) {
        comp_addref(b);
    }
    AcquireSRWLockExclusive(&g_sb_lock);
    old = h->brush;
    h->brush = b;
    ReleaseSRWLockExclusive(&g_sb_lock);
    if (old) {
        comp_release(old);
    }
    if (InterlockedIncrement(&nl) <= 20) {
        comp_log("system backdrop of window %p (thread %lu): %s%s\n", h->window, h->tid,
                 b ? g_cd[b->cls].sname : "none", dc_wallpaper_brush(b) ? " (blurred wallpaper)" : "");
    }
    EnumThreadWindows(h->tid, sb_redraw, 0);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE wrs_QI(void *This, REFIID r, void **p)
{
    return sb_QI(This, r, p);
}
static HRESULT STDMETHODCALLTYPE wrs_Get(void *This, void **wr)
{
    SbHost *h = SB_OF(This);
    if (!wr) {
        return E_POINTER;
    }
    sb_AddRef(This);
    *wr = &h->wr;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE wr_QI(void *This, REFIID r, void **p)
{
    SbHost *h = SB_OF(This);
    if (!p) {
        return E_POINTER;
    }
    *p = NULL;
    if (IsEqualGUID(r, &IID_IUnknown) || IsEqualGUID(r, &IID_WeakRef_)) {
        sb_AddRef(This);
        *p = &h->wr;
        return S_OK;
    }
    return E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE wr_Resolve(void *This, REFIID r, void **p)
{
    SbHost *h = SB_OF(This);
    return sb_QI(&h->sb, r, p);
}
static const void *const VT_Sb[] = {(void *)sb_QI,
                                    (void *)sb_AddRef,
                                    (void *)sb_Release,
                                    (void *)sb_GetIids,
                                    (void *)sb_GetRuntimeClassName,
                                    (void *)sb_GetTrustLevel,
                                    (void *)sb_get,
                                    (void *)sb_put};
static const void *const VT_Wrs[] = {(void *)wrs_QI, (void *)sb_AddRef, (void *)sb_Release, (void *)wrs_Get};
static const void *const VT_Wr[] = {(void *)wr_QI, (void *)sb_AddRef, (void *)sb_Release, (void *)wr_Resolve};
/* wxrsys: XAML's Window `window` refused ICompositionSupportsSystemBackdrop; one host per window, made on its UI thread */
__declspec(dllexport) HRESULT WINAPI WxrDcomp_SystemBackdropHost(void *window, void **out)
{
    SbHost *h = NULL;
    int i;
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    AcquireSRWLockExclusive(&g_sb_lock);
    for (i = 0; i < g_nsb; i++) {
        if (g_sb[i]->window == window) {
            h = g_sb[i];
            break;
        }
    }
    if (!h && g_nsb < 8 && (h = (SbHost *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *h)) != NULL) {
        h->sb.vt = VT_Sb;
        h->wrs.vt = VT_Wrs;
        h->wr.vt = VT_Wr;
        h->sb.obj = h->wrs.obj = h->wr.obj = (CObj *)h;
        h->ref = 1;
        h->window = window;
        h->tid = GetCurrentThreadId();
        g_sb[g_nsb++] = h;
        comp_log("system backdrop host for XAML window %p (thread %lu)\n", window, h->tid);
    }
    ReleaseSRWLockExclusive(&g_sb_lock);
    if (!h) {
        return E_NOINTERFACE;
    }
    sb_AddRef(&h->sb);
    *out = &h->sb;
    return S_OK;
}
/* the system backdrop brush for windows of thread `tid`, referenced; NULL when none */
CObj *dc_system_backdrop(DWORD tid)
{
    CObj *b = NULL;
    int i;
    AcquireSRWLockShared(&g_sb_lock);
    for (i = 0; i < g_nsb; i++) {
        if (g_sb[i]->tid == tid && g_sb[i]->brush) {
            b = g_sb[i]->brush;
            comp_addref(b);
            break;
        }
    }
    ReleaseSRWLockShared(&g_sb_lock);
    return b;
}
void dc_wallpaper_register(void)
{
    g_impl[CLS_CompositionBackdropBrush].size = sizeof(BdBrush);
}
