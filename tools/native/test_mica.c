#include "wxr_mica.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const wxr_mica_style neutral = {{0,0,0},0,255,0};
static const wxr_mica_bgr base = {8,14,22};

static void basic(void)
{
    uint8_t pixels[32] = {0};
    const wxr_mica_rect mon = {-20,10,-16,14};
    wxr_mica_image in = {pixels,2,2,16,sizeof pixels}, tex, cached;
    wxr_mica_cache *c = wxr_mica_create();
    unsigned i;
    assert(c);
    assert(wxr_mica_texture(c, neutral, &tex) == WXR_MICA_ERROR);
    for (i = 0; i < 4; i++) {
        uint8_t *p = pixels + (i / 2) * 16 + (i % 2) * 4;
        p[0] = 100; p[1] = 200; p[2] = 250; p[3] = 0;
    }
    assert(wxr_mica_update(c,&in,0,mon,WXR_MICA_STRETCH,base,64) == WXR_MICA_REBUILT);
    assert(wxr_mica_texture(c,neutral,&tex) == WXR_MICA_REBUILT);
    for (i = 0; i < 16; ++i) {
        assert(tex.bgra[i*4] == 100 && tex.bgra[i*4+1] == 200);
        assert(tex.bgra[i*4+2] == 250 && tex.bgra[i*4+3] == 255);
    }
    assert(wxr_mica_update(c,&in,0,mon,WXR_MICA_STRETCH,base,64) == WXR_MICA_UNCHANGED);
    assert(wxr_mica_texture(c,neutral,&cached) == WXR_MICA_UNCHANGED);
    assert(tex.bgra == cached.bgra && tex.stride == 16 && tex.size == 64);
    in.size = 23;
    assert(wxr_mica_update(c,&in,1,mon,WXR_MICA_STRETCH,base,64) == WXR_MICA_ERROR);
    assert(wxr_mica_texture(c,neutral,&cached) == WXR_MICA_UNCHANGED);
    assert(cached.bgra == tex.bgra && cached.bgra[0] == 100);
    in.size = sizeof pixels;
    assert(wxr_mica_update(c,&in,1,mon,WXR_MICA_STRETCH,base,64) == WXR_MICA_REBUILT);
    assert(wxr_mica_texture(c,wxr_mica_style_default(0,1),&cached) == WXR_MICA_REBUILT);
    assert(cached.bgra[0] < 243 && cached.bgra[0] > 100);
    assert(wxr_mica_texture(c,wxr_mica_style_default(1,1),&cached) == WXR_MICA_REBUILT);
    assert(cached.bgra[0] < 32 && cached.bgra[2] > 32);
    assert(wxr_mica_texture(c,wxr_mica_style_default(1,0),&cached) == WXR_MICA_REBUILT);
    assert(cached.bgra[0] == 32 && cached.bgra[1] == 32 && cached.bgra[2] == 32);
    assert(wxr_mica_update(c,NULL,0,mon,WXR_MICA_STRETCH,base,0) == WXR_MICA_REBUILT);
    assert(wxr_mica_texture(c,neutral,&cached) == WXR_MICA_REBUILT);
    assert(cached.bgra[0] == 8 && cached.bgra[1] == 14 && cached.bgra[2] == 22);
    wxr_mica_destroy(c);
}

static void material_tones(void)
{
    static const uint8_t colors[3][4] = {{255,0,0,0}, {127,127,127,127}, {0,0,255,255}};
    uint8_t pixels[36];
    wxr_mica_rect rect = {0,0,9,1};
    wxr_mica_image im = {pixels,9,1,36,sizeof pixels}, tex;
    wxr_mica_cache *c = wxr_mica_create();
    int dark, i;
    for (i=0; i<9; ++i) memcpy(pixels+4*i,colors[i/3],4);
    assert(c && wxr_mica_update(c,&im,1,rect,WXR_MICA_STRETCH,base,0) == WXR_MICA_REBUILT);
    for (dark=0; dark<2; ++dark) {
        wxr_mica_style s = wxr_mica_style_default(dark,1);
        uint8_t v = dark ? 32 : 243;
        const uint8_t *blue, *gray, *red;
        assert(wxr_mica_texture(c,s,&tex) == WXR_MICA_REBUILT);
        assert(wxr_mica_texture(c,s,&tex) == WXR_MICA_UNCHANGED);
        blue=tex.bgra+4; gray=tex.bgra+16; red=tex.bgra+28;
        assert(blue[0] > v && blue[2] < v);
        assert(gray[0] == v && gray[1] == v && gray[2] == v);
        assert(red[2] > v && red[0] < v);
        assert(blue[3] == 255 && gray[3] == 255 && red[3] == 255);
        assert(wxr_mica_texture(c,wxr_mica_style_default(dark,0),&tex) == WXR_MICA_REBUILT);
        for (i=0; i<36; ++i) assert(tex.bgra[i] == (i%4==3 ? 255 : v));
    }
    assert(wxr_mica_texture(c,neutral,&tex) == WXR_MICA_REBUILT);
    assert(tex.bgra[0] == 255 && tex.bgra[2] == 0);
    wxr_mica_destroy(c);
}

static void layouts_and_coordinates(void)
{
    uint8_t pixels[8] = {250,250,250,0,250,250,250,1};
    const wxr_mica_rect mon = {-2880,-100,960,2060}, win = {-3200,-200,-960,980};
    const wxr_mica_rect tiny = {0,0,8,8};
    wxr_mica_rectf src = {0,0,0,0}, dest = {0,0,0,0};
    wxr_mica_image in = {pixels,2,1,8,sizeof pixels}, tex;
    wxr_mica_layout layout;
    wxr_mica_cache *c = wxr_mica_create();
    assert(c);
    for (layout = WXR_MICA_FILL; layout <= WXR_MICA_TILE; ++layout) {
        assert(wxr_mica_update(c,&in,0,tiny,layout,base,0) == WXR_MICA_REBUILT);
        assert(wxr_mica_texture(c,neutral,&tex) == WXR_MICA_REBUILT);
        assert(tex.bgra[0] == (layout == WXR_MICA_FIT || layout == WXR_MICA_CENTER ? 8 : 250));
    }
    pixels[0] = pixels[1] = pixels[2] = 10;
    assert(wxr_mica_update(c,&in,1,tiny,WXR_MICA_TILE,base,0) == WXR_MICA_REBUILT);
    assert(wxr_mica_texture(c,neutral,&tex) == WXR_MICA_REBUILT);
    assert(tex.bgra[0] == tex.bgra[8] && tex.bgra[4] == tex.bgra[12]);
    assert(tex.bgra[0] < tex.bgra[4]);
    assert(wxr_mica_update(c,NULL,0,mon,WXR_MICA_FILL,base,0) == WXR_MICA_REBUILT);
    assert(wxr_mica_texture(c,neutral,&tex) == WXR_MICA_REBUILT);
    assert(tex.width == 512 && tex.height == 288);
    assert(wxr_mica_map(c,win,&src,&dest));
    assert(src.left == 0 && src.top == 0 && src.right == 256 && src.bottom == 144);
    assert(dest.left == 320 && dest.top == 100 && dest.right == 2240 && dest.bottom == 1180);
    assert(!wxr_mica_map(c,(wxr_mica_rect){960,0,1000,100},&src,&dest));
    assert(src.right == 256 && dest.left == 320);
    assert(wxr_mica_update(c, &in, 0, (wxr_mica_rect){INT32_MIN,0,INT32_MAX,1},
        WXR_MICA_FILL,base,6) == WXR_MICA_ERROR);
    assert(wxr_mica_update(c, &in, 0, mon, WXR_MICA_FILL,base,65) == WXR_MICA_ERROR);
    in.width = 16385;
    assert(wxr_mica_update(c, &in, 0, mon, WXR_MICA_FILL,base,6) == WXR_MICA_ERROR);
    wxr_mica_destroy(c);
}

static int clamp(int x, int n) { return x < 0 ? 0 : x >= n ? n-1 : x; }
static void reference_box(uint8_t *output, const uint8_t *input,
    int w, int h, int radius, int horizontal)
{
    int x, y, k, i, n = 2*radius+1;
    for (y=0;y<h;++y) for (x=0;x<w;++x) {
        int p = (y*w+x)*4;
        for (k=0;k<3;++k) {
            int val = 0;
            for (i=-radius;i<=radius;++i) {
                int sy = clamp(y+(horizontal?0:i),h), sx = clamp(x+(horizontal?i:0),w);
                val += input[(sy*w+sx)*4+k];
            }
            output[p+k] = (uint8_t)((val+n/2)/n);
        }
        output[p+3] = 255;
    }
}

static void blur_matches_reference(void)
{
    uint8_t pixels[29*31*4], a[sizeof pixels], b[sizeof pixels];
    wxr_mica_cache *c = wxr_mica_create();
    uint32_t state = 7;
    unsigned j;
    int t,i,r,w,h;
    assert(c);
    for (t=0;t<100;++t) {
        w = 1 + t % 29; h = 1 + (t*11) % 31; r = (t*17) % 65;
        wxr_mica_rect mon = {0,0,w,h};
        wxr_mica_image im = {pixels,(unsigned)w,(unsigned)h,(size_t)w*4,(size_t)w*(size_t)h*4}, tex;
        for (j=0;j<im.size;++j) {
            state = state * UINT32_C(1664525) + UINT32_C(1013904223);
            pixels[j] = (uint8_t)(state >> 24);
        }
        assert(wxr_mica_update(c,&im,(uint64_t)t,mon,WXR_MICA_STRETCH,base,0) == WXR_MICA_REBUILT);
        assert(wxr_mica_texture(c,neutral,&tex) == WXR_MICA_REBUILT);
        memcpy(a,tex.bgra,tex.size);
        for (i=0;i<3;++i) {
            reference_box(b,a,w,h,r,1);
            reference_box(a,b,w,h,r,0);
        }
        assert(wxr_mica_update(c,&im,(uint64_t)t,mon,WXR_MICA_STRETCH,base,(unsigned)r)
            == (r ? WXR_MICA_REBUILT : WXR_MICA_UNCHANGED));
        assert(wxr_mica_texture(c,neutral,&tex) >= 0);
        assert(!memcmp(a,tex.bgra,tex.size));
    }
    wxr_mica_destroy(c);
}

int main(void)
{
    basic();
    material_tones();
    layouts_and_coordinates();
    blur_matches_reference();
    puts("PASS: cache, style, alpha, five layouts, monitor mapping, bounds, 100 blur oracles");
    return 0;
}
