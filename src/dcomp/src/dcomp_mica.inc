
/* Win7 wallpaper-backed approximation for WXR's opt-in system Mica. */
#include "wxr_mica.h"
#include <wincodec.h>

#define MICA_MONITORS 16
typedef struct {
    wxr_mica_cache *cache;
    unsigned char *pixels[2];
    unsigned width, height, stride;
} MicaMonitor;
typedef struct {
    WCHAR path[MAX_PATH];
    FILETIME stamp;
    wxr_mica_rect rect[MICA_MONITORS];
    UINT count;
    wxr_mica_layout layout;
    COLORREF desktop;
} MicaKey;
typedef struct {
    MicaMonitor mon[MICA_MONITORS];
    MicaKey key;
    UINT rev;
} MicaFrame;
typedef struct {
    ID2D1Bitmap1 *bitmap[MICA_MONITORS];
    D2D1_RECT_F src[MICA_MONITORS], dst[MICA_MONITORS];
    UINT visible, rev;
    int dark;
} MicaTarget;
static SRWLOCK mica_lock = SRWLOCK_INIT;
static MicaFrame *mica_frame; /* immutable once published */
static volatile LONG mica_running, mica_checked;
static UINT mica_revision;

static BOOL CALLBACK mica_monitor(HMONITOR monitor, HDC ignored, LPRECT bounds, LPARAM arg)
{
    MicaKey *k = (MicaKey *)arg;
    wxr_mica_rect *r;
    (void)monitor; (void)ignored;
    if (k->count >= MICA_MONITORS) return FALSE;
    r = &k->rect[k->count++];
    r->left=bounds->left; r->top=bounds->top; r->right=bounds->right; r->bottom=bounds->bottom;
    return TRUE;
}

static void mica_key(MicaKey *k)
{
    WCHAR val[16] = L"", tile[16] = L"";
    HKEY reg;
    DWORD bytes;
    WIN32_FILE_ATTRIBUTE_DATA f;
    memset(k, 0, sizeof *k);
    k->desktop = GetSysColor(COLOR_DESKTOP);
    EnumDisplayMonitors(NULL,NULL,mica_monitor,(LPARAM)k);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,L"Control Panel\\Desktop",0,KEY_QUERY_VALUE,&reg)==ERROR_SUCCESS) {
        bytes=sizeof(val)-sizeof(WCHAR); RegQueryValueExW(reg,L"WallpaperStyle",NULL,NULL,(BYTE *)val,&bytes);
        bytes=sizeof(tile)-sizeof(WCHAR); RegQueryValueExW(reg,L"TileWallpaper",NULL,NULL,(BYTE *)tile,&bytes);
        RegCloseKey(reg);
    }
    k->layout = tile[0]==L'1' ? WXR_MICA_TILE :
        !lstrcmpW(val,L"10") ? WXR_MICA_FILL :
        !lstrcmpW(val,L"6") ? WXR_MICA_FIT :
        !lstrcmpW(val,L"2") ? WXR_MICA_STRETCH : WXR_MICA_CENTER;
    if (!SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,k->path,0) ||
        !k->path[0] || k->path[1]!=L':' ||
        !GetFileAttributesExW(k->path,GetFileExInfoStandard,&f)) {
        memset(k->path,0,sizeof k->path);
    } else k->stamp=f.ftLastWriteTime;
}

static BYTE *mica_decode(const WCHAR *file, wxr_mica_image *im)
{
    IWICImagingFactory *wic=NULL;
    IWICBitmapDecoder *decoder=NULL;
    IWICBitmapFrameDecode *frame=NULL;
    IWICFormatConverter *convert=NULL;
    UINT w=0,h=0,n=0;
    BYTE *pixels=NULL;
    HRESULT hr=CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,&IID_IWICImagingFactory,(void **)&wic);
    if (SUCCEEDED(hr)) hr=IWICImagingFactory_CreateDecoderFromFilename(wic,file,NULL,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder);
    if (SUCCEEDED(hr)) hr=IWICBitmapDecoder_GetFrame(decoder,0,&frame);
    if (SUCCEEDED(hr)) hr=IWICBitmapFrameDecode_GetSize(frame,&w,&h);
    if (SUCCEEDED(hr) && (!w || !h || w>WXR_MICA_SOURCE_LIMIT || h>WXR_MICA_SOURCE_LIMIT || (UINT64)w*h>16777216)) hr=E_INVALIDARG;
    if (SUCCEEDED(hr)) hr=IWICImagingFactory_CreateFormatConverter(wic,&convert);
    if (SUCCEEDED(hr)) hr=IWICFormatConverter_Initialize(convert,(IWICBitmapSource *)frame,&GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,NULL,0.0,WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) {
        n=w*h*4;
        pixels=malloc(n);
        hr=pixels ? IWICFormatConverter_CopyPixels(convert,NULL,w*4,n,pixels) : E_OUTOFMEMORY;
    }
    if (convert) IWICFormatConverter_Release(convert);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (wic) IWICImagingFactory_Release(wic);
    if (FAILED(hr)) { free(pixels); return NULL; }
    im->bgra=pixels; im->width=w; im->height=h; im->stride=w*4; im->size=n;
    return pixels;
}

static void mica_free(MicaFrame *f)
{
    UINT i;
    if (!f) return;
    for (i=0;i<f->key.count;i++) {
        wxr_mica_destroy(f->mon[i].cache);
        free(f->mon[i].pixels[0]); free(f->mon[i].pixels[1]);
    }
    free(f);
}

static DWORD WINAPI mica_worker(void *unused)
{
    MicaKey k;
    MicaFrame *next=NULL,*prev;
    wxr_mica_image src={0};
    BYTE *original=NULL;
    UINT i, style, revision;
    int same;
    HRESULT ci;
    mica_key(&k);
    AcquireSRWLockShared(&mica_lock);
    /* Compare the wallpaper path as a string: SPI may leave data after its
       terminator. Struct padding is also not part of the cache identity. */
    same=0;
    if (mica_frame) {
        const MicaKey *cached=&mica_frame->key;
        same=cached->count==k.count && cached->layout==k.layout && cached->desktop==k.desktop &&
            !lstrcmpiW(cached->path,k.path) && !CompareFileTime(&cached->stamp,&k.stamp);
        for (i=0;same && i<k.count;i++) {
            const wxr_mica_rect *a=&cached->rect[i], *b=&k.rect[i];
            same=a->left==b->left && a->top==b->top && a->right==b->right && a->bottom==b->bottom;
        }
    }
    ReleaseSRWLockShared(&mica_lock);
    if (same) goto done;
    next=calloc(1,sizeof *next);
    if (!next) goto done;
    next->key=k;
    ci=CoInitializeEx(NULL,COINIT_MULTITHREADED);
    if (k.path[0] && SUCCEEDED(ci)) original=mica_decode(k.path,&src);
    if (SUCCEEDED(ci)) CoUninitialize();
    if (original) for (i=0;i<k.count;i++) {
        MicaMonitor *m=&next->mon[i];
        wxr_mica_bgr desktop={GetBValue(k.desktop),GetGValue(k.desktop),GetRValue(k.desktop)};
        m->cache=wxr_mica_create();
        if (!m->cache) continue;
        for (style=0;style<2;style++) {
            wxr_mica_image out={0};
            /* The backdrop cache is repainted only after a wallpaper or
               display change. Keep geometry identical for the two textures. */
            unsigned radius=style ? 28 : 16;
            if (wxr_mica_update(m->cache,&src,1,k.rect[i],k.layout,desktop,radius)<0 ||
                wxr_mica_texture(m->cache,wxr_mica_style_default(style,1),&out)<0) continue;
            m->pixels[style]=malloc(out.size);
            if (!m->pixels[style]) continue;
            memcpy(m->pixels[style],out.bgra,out.size);
            m->width=out.width; m->height=out.height; m->stride=(UINT)out.stride;
        }
    }
    /* If the replacement is briefly unreadable, the already displayed
       wallpaper material stays in use until the next poll succeeds. */
    {
        BOOL usable=FALSE, previously_usable=FALSE;
        for(i=0;i<k.count;i++) if(next->mon[i].pixels[0] && next->mon[i].pixels[1]) usable=TRUE;
        if(!usable){
            AcquireSRWLockShared(&mica_lock);
            if(mica_frame) for(i=0;i<mica_frame->key.count;i++)
                if(mica_frame->mon[i].pixels[0] && mica_frame->mon[i].pixels[1]) previously_usable=TRUE;
            ReleaseSRWLockShared(&mica_lock);
            if(previously_usable){mica_free(next); free(original); goto done;}
        }
    }
    AcquireSRWLockExclusive(&mica_lock);
    next->rev=revision=++mica_revision;
    prev=mica_frame;
    mica_frame=next;
    ReleaseSRWLockExclusive(&mica_lock);
    comp_log("mica wallpaper snapshot %u: monitors=%u, decoded=%d\n",revision,k.count,original!=NULL);
    { HWND hwnd=(HWND)unused; DWORD pid=0; GetWindowThreadProcessId(hwnd,&pid); if(pid==GetCurrentProcessId()) InvalidateRect(hwnd,NULL,FALSE); }
    mica_free(prev);
    free(original);
done:
    InterlockedExchange(&mica_running,0);
    return 0;
}

static void mica_poll(HWND hwnd)
{
    DWORD now=GetTickCount();
    LONG old=InterlockedCompareExchange(&mica_checked,0,0);
    if (old && now-(DWORD)old<1400) return;
    if (InterlockedCompareExchange(&mica_running,1,0)!=0) return;
    InterlockedExchange(&mica_checked,(LONG)(now?now:1));
    /* Pin the callback's module before handing it to the process thread pool. */
    {
        HMODULE pinned=NULL;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                                (LPCWSTR)mica_worker,&pinned) ||
            !QueueUserWorkItem(mica_worker,hwnd,WT_EXECUTEDEFAULT))
            InterlockedExchange(&mica_running,0);
    }
}

static void mica_reset(MicaTarget *t)
{
    UINT i;
    for (i=0;i<MICA_MONITORS;i++) if(t->bitmap[i]) {
        UREL(t->bitmap[i]); t->bitmap[i]=NULL;
    }
    t->visible=0; t->rev=0;
}

static int mica_enabled(void)
{
    WCHAR enabled[4], ini[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"WXR_MICA", enabled, ARRAYSIZE(enabled));
    static volatile LONG config; /* 0: unread; 1: off; 2: on */
    LONG cached;
    if (n) {
        static LONG logged;
        if(!InterlockedExchange(&logged,1)) comp_log("mica config: process override length=%lu value=%lc\n",(unsigned long)n,n<ARRAYSIZE(enabled)?enabled[0]:L'?');
        return n == 1 && enabled[0] == L'1';
    }
    cached = InterlockedCompareExchange(&config, 0, 0);
    if (!cached) {
        n = GetEnvironmentVariableW(L"WXR_ROOT", ini, ARRAYSIZE(ini));
        cached = 1;
        if (n && n < ARRAYSIZE(ini) - ARRAYSIZE(L"\environment.ini")) {
            lstrcatW(ini, L"\environment.ini");
            if (GetPrivateProfileIntW(L"render", L"Mica", 0, ini) == 1) cached = 2;
        }
        /* Ordinary broker activation may omit WXR_ROOT. Resolve the same
           configuration relative to the installed Layer\override\dcomp.dll. */
        if (cached == 1) {
            HMODULE self=NULL;
            WCHAR *end;
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCWSTR)mica_enabled,&self) &&
                (n=GetModuleFileNameW(self,ini,ARRAYSIZE(ini))) &&
                n<ARRAYSIZE(ini)) {
                end=wcsrchr(ini,L'\\');
                if(end){*end=0; end=wcsrchr(ini,L'\\');}
                if(end){*end=0; end=wcsrchr(ini,L'\\');}
                if(end && (size_t)(end-ini) + ARRAYSIZE(L"\environment.ini") <= ARRAYSIZE(ini)) {
                    lstrcpyW(end,L"\environment.ini");
                    if(GetPrivateProfileIntW(L"render",L"Mica",0,ini)==1) cached=2;
                }
            }
        }
        if (cached == 1) {
            HKEY key;
            DWORD on=0, size=sizeof(on), type=0;
            if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\WXR\\Render",0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS) {
                if(RegQueryValueExW(key,L"Mica",NULL,&type,(BYTE *)&on,&size)==ERROR_SUCCESS &&
                   type==REG_DWORD && size==sizeof(on) && on==1) cached=2;
                RegCloseKey(key);
            }
        }
        if(!InterlockedCompareExchange(&config, cached, 0))
            comp_log("mica config: enabled=%d, WXR_ROOT chars=%lu\n",cached==2,(unsigned long)GetEnvironmentVariableW(L"WXR_ROOT",NULL,0));
    }
    return cached == 2;
}

static UINT mica_current_rev(void)
{
    UINT rev;
    AcquireSRWLockShared(&mica_lock);
    rev=mica_frame?mica_frame->rev:0;
    ReleaseSRWLockShared(&mica_lock);
    return rev;
}

/* Repeat the same wallpaper sampling within an overlay's own clip. The
   frame's rectangles and bitmap references stay valid even if the worker
   publishes a newer wallpaper while a frame is being rendered. */
static void mica_draw_cached(const MicaTarget *t, ID2D1DeviceContext *dc, float opacity)
{
    UINT i;
    for (i=0; i<MICA_MONITORS; ++i)
        if (t->visible & (1u<<i))
            DCB_DrawBitmap(dc,t->bitmap[i],&t->dst[i],opacity,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&t->src[i]);
}

/* Prepare the wallpaper for the target at this frame's desktop position. */
static BOOL mica_draw(MicaTarget *target, ID2D1DeviceContext *dc, HWND window, HWND top,
                      UINT width, UINT height, int dark)
{

    POINT origin={0,0};
    wxr_mica_rect area;
    HIGHCONTRASTW hc={sizeof(hc),0,NULL};
    UINT i;


    target->visible=0;
    if(!IsWindow(top) || !ClientToScreen(window,&origin)) return FALSE;
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0) &&
       (hc.dwFlags&HCF_HIGHCONTRASTON)) return FALSE;

    mica_poll(window);
    area=(wxr_mica_rect){origin.x,origin.y,origin.x+(LONG)width,origin.y+(LONG)height};
    AcquireSRWLockShared(&mica_lock);
    if(mica_frame) {
        if(target->rev!=mica_frame->rev || target->dark!=dark) {
            mica_reset(target); target->rev=mica_frame->rev; target->dark=dark;
        }
        for(i=0;i<mica_frame->key.count;i++) {
            MicaMonitor *m=&mica_frame->mon[i];
            wxr_mica_rectf src,dst;
            if(!m->pixels[dark] || !wxr_mica_map(m->cache,area,&src,&dst)) continue;
            if(!target->bitmap[i]) {
                D2D1_BITMAP_PROPERTIES1 bp;
                D2D1_SIZE_U size={m->width,m->height};
                HRESULT hr;
                memset(&bp,0,sizeof bp);
                bp.pixelFormat.format=DXGI_FORMAT_B8G8R8A8_UNORM;
                bp.pixelFormat.alphaMode=D2D1_ALPHA_MODE_PREMULTIPLIED;
                bp.dpiX=bp.dpiY=96;
                hr=dc->lpVtbl->CreateBitmap(dc,size,m->pixels[dark],m->stride,&bp,&target->bitmap[i]);
                comp_log("mica bitmap %u: %ux%u dark=%d hr=0x%08lX\n",i,m->width,m->height,dark,(unsigned long)hr);
                if(FAILED(hr)) continue;
            }
            target->src[i]=(D2D1_RECT_F){src.left,src.top,src.right,src.bottom};
            target->dst[i]=(D2D1_RECT_F){dst.left,dst.top,dst.right,dst.bottom};
            target->visible |= 1u<<i;
        }
    }
    ReleaseSRWLockShared(&mica_lock);
    mica_draw_cached(target, dc, 1.0f);
    return target->visible != 0;
}
