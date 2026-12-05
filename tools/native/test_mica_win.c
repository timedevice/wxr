
/* Native smoke test; writes only a temporary synthetic BMP. */
#include "dcomp_priv.h"
#include "dcomp_mica.inc"
#include <stdio.h>
#include <stdarg.h>
void comp_log(const char *fmt, ...) { (void)fmt; }

int wmain(void)
{
    WCHAR dir[MAX_PATH],file[MAX_PATH];
    BITMAPFILEHEADER f={0};
    BITMAPINFOHEADER i={0};
    const BYTE pixels[16]={15,40,220,14,40,200,0,0,45,90,80,42,91,70,0,0};
    FILE *out;
    HRESULT hr;
    BYTE *decoded;
    int ok=0;
    wxr_mica_image src={0},tex={0};
    wxr_mica_rect desk={0,0,640,480}, rect={50,30,230,185};
    wxr_mica_rectf a,b;
    wxr_mica_cache *c;
    if(!GetTempPathW(MAX_PATH,dir) || !GetTempFileNameW(dir,L"wmi",0,file)) return 1;
    f.bfType=0x4d42; f.bfOffBits=sizeof f+sizeof i; f.bfSize=f.bfOffBits+sizeof pixels;
    i.biSize=sizeof i; i.biWidth=2;i.biHeight=2;i.biPlanes=1;i.biBitCount=24;i.biSizeImage=sizeof pixels;
    out=_wfopen(file,L"wb");
    if(!out){DeleteFileW(file);return 2;}
    ok=fwrite(&f,sizeof f,1,out)==1 && fwrite(&i,sizeof i,1,out)==1 &&
       fwrite(pixels,sizeof pixels,1,out)==1;
    fclose(out);
    if(!ok){DeleteFileW(file);return 3;}
    hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);
    if(FAILED(hr)){DeleteFileW(file);return 4;}
    decoded=mica_decode(file,&src);
    CoUninitialize(); DeleteFileW(file);
    if(!decoded || src.width!=2 || src.height!=2 || src.stride!=8) {free(decoded);return 5;}
    c=wxr_mica_create();
    ok=c && wxr_mica_update(c,&src,1,desk,WXR_MICA_FILL,(wxr_mica_bgr){0,0,0},16)==WXR_MICA_REBUILT &&
       wxr_mica_texture(c,wxr_mica_style_default(1,1),&tex)==WXR_MICA_REBUILT &&
       tex.width>0 && tex.bgra[3]==255 && wxr_mica_map(c,rect,&a,&b) &&
       b.left==0 && b.top==0 && b.right==180 && b.bottom==155;
    wxr_mica_destroy(c);free(decoded);
    if(!ok) return 6;
    puts("PASS: Win32 WIC BMP decode -> Mica cache -> opaque screen-coordinate texture");
    return 0;
}
