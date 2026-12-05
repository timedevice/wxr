#include "wxr_mica.h"
#include <stdlib.h>
#include <string.h>

struct wxr_mica_cache {
    uint8_t *blurred, *texture;
    unsigned width, height, source_w, source_h, radius;
    wxr_mica_layout layout;
    wxr_mica_rect monitor;
    wxr_mica_bgr desktop_color;
    uint64_t revision;
    int has_style;
    wxr_mica_style style;
};

static int same_rect(wxr_mica_rect a, wxr_mica_rect b)
{
    return a.left == b.left && a.top == b.top &&
        a.right == b.right && a.bottom == b.bottom;
}

static int same_color(wxr_mica_bgr a, wxr_mica_bgr b)
{
    return a.b == b.b && a.g == b.g && a.r == b.r;
}

wxr_mica_cache *wxr_mica_create(void)
{
    return (wxr_mica_cache *)calloc(1, sizeof(wxr_mica_cache));
}

void wxr_mica_destroy(wxr_mica_cache *c)
{
    if (!c) return;
    free(c->blurred);
    free(c->texture);
    free(c);
}

wxr_mica_style wxr_mica_style_default(int dark, int active)
{
    wxr_mica_style style;
    style.tint.b = style.tint.g = style.tint.r = (uint8_t)(dark ? 32 : 243);
    style.tint_opacity = (uint8_t)(active ? (dark ? 204 : 128) : 255);
    style.saturation = 255;
    style.luminosity_blend = 1;
    return style;
}

static int valid_image(const wxr_mica_image *im)
{
    size_t row;
    if (!im || !im->bgra || !im->width || !im->height ||
        im->width > WXR_MICA_SOURCE_LIMIT || im->height > WXR_MICA_SOURCE_LIMIT)
        return 0;
    row = (size_t)im->width * 4;
    return im->stride >= row && im->size >= row &&
        (size_t)(im->height - 1) <= (im->size - row) / im->stride;
}

/* Cheap antialiasing: four stratified bilinear samples per output pixel.
   Remaining fine detail is suppressed by the following blur. */
typedef struct {
    double sx, sy, offset_x, offset_y, step_x, step_y;
    int tile;
} raster_projection;

static unsigned wrap_index(int n, unsigned size)
{
    int r = n % (int)size;
    return (unsigned)(r < 0 ? r + (int)size : r);
}

static double floor_small(double v)
{
    int n = (int)v;
    return (double)(n - (n > v));
}

static void add_sample(const wxr_mica_image *im, const raster_projection *p,
    double x, double y, wxr_mica_bgr base, double sum[3])
{
    unsigned x0, x1, y0, y1, k;
    const uint8_t *a, *b, *c, *d;
    double ix, iy, fx, fy;
    x = (x - p->offset_x) / p->sx;
    y = (y - p->offset_y) / p->sy;
    if (!p->tile && (x < 0 || y < 0 || x >= im->width || y >= im->height)) {
        sum[0] += base.b;
        sum[1] += base.g;
        sum[2] += base.r;
        return;
    }
    x -= 0.5;
    y -= 0.5;
    if (!p->tile) {
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x > im->width - 1) x = im->width - 1;
        if (y > im->height - 1) y = im->height - 1;
    }
    ix = floor_small(x);
    iy = floor_small(y);
    fx = x - ix;
    fy = y - iy;
    x0 = wrap_index((int)ix, im->width);
    y0 = wrap_index((int)iy, im->height);
    x1 = x0 + 1 < im->width ? x0 + 1 : (p->tile ? 0 : x0);
    y1 = y0 + 1 < im->height ? y0 + 1 : (p->tile ? 0 : y0);
    a = im->bgra + (size_t)y0 * im->stride + (size_t)x0 * 4;
    b = im->bgra + (size_t)y0 * im->stride + (size_t)x1 * 4;
    c = im->bgra + (size_t)y1 * im->stride + (size_t)x0 * 4;
    d = im->bgra + (size_t)y1 * im->stride + (size_t)x1 * 4;
    for (k = 0; k < 3; ++k)
        sum[k] += (a[k] * (1 - fx) + b[k] * fx) * (1 - fy) +
                  (c[k] * (1 - fx) + d[k] * fx) * fy;
}

static void raster(uint8_t *dst, unsigned w, unsigned h, unsigned mw, unsigned mh,
    const wxr_mica_image *im, wxr_mica_layout layout, wxr_mica_bgr base)
{
    raster_projection p;
    unsigned x, y, k;
    if (!im) {
        for (x = 0; x < w * h; ++x, dst += 4) {
            dst[0] = base.b; dst[1] = base.g; dst[2] = base.r; dst[3] = 255;
        }
        return;
    }
    p.sx = (double)mw / im->width;
    p.sy = (double)mh / im->height;
    if (layout == WXR_MICA_FILL)
        p.sx = p.sy = p.sx > p.sy ? p.sx : p.sy;
    else if (layout == WXR_MICA_FIT)
        p.sx = p.sy = p.sx < p.sy ? p.sx : p.sy;
    else if (layout == WXR_MICA_CENTER || layout == WXR_MICA_TILE)
        p.sx = p.sy = 1;
    p.tile = layout == WXR_MICA_TILE;
    p.offset_x = p.tile ? 0 : ((double)mw - im->width * p.sx) * 0.5;
    p.offset_y = p.tile ? 0 : ((double)mh - im->height * p.sy) * 0.5;
    p.step_x = (double)mw / w;
    p.step_y = (double)mh / h;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x, dst += 4) {
            double sum[3] = {0, 0, 0};
            double lx = (x + 0.25) * p.step_x, rx = (x + 0.75) * p.step_x;
            double ty = (y + 0.25) * p.step_y, by = (y + 0.75) * p.step_y;
            add_sample(im, &p, lx, ty, base, sum);
            add_sample(im, &p, rx, ty, base, sum);
            add_sample(im, &p, lx, by, base, sum);
            add_sample(im, &p, rx, by, base, sum);
            for (k = 0; k < 3; ++k) dst[k] = (uint8_t)(sum[k] * 0.25 + 0.5);
            dst[3] = 255;
        }
    }
}

static unsigned clamp_index(int p, unsigned n)
{
    return p < 0 ? 0u : (unsigned)p >= n ? n - 1 : (unsigned)p;
}

/* Sliding sums, edge replication, both directions handled by strides. */
static void box_pass(uint8_t *out, const uint8_t *in, unsigned length, unsigned lines,
    size_t step, size_t next_line, unsigned radius)
{
    unsigned line, x, k, divisor = 2 * radius + 1;
    int i, r = (int)radius;
    for (line = 0; line < lines; ++line, out += next_line, in += next_line) {
        int sum[3] = {0, 0, 0};
        for (i = -r; i <= r; ++i)
            for (k = 0; k < 3; ++k)
                sum[k] += in[clamp_index(i, length) * step + k];
        for (x = 0; x < length; ++x) {
            const uint8_t *enter = in + clamp_index((int)x + r + 1, length) * step;
            const uint8_t *leave = in + clamp_index((int)x - r, length) * step;
            for (k = 0; k < 3; ++k) {
                out[x * step + k] = (uint8_t)(((unsigned)sum[k] + divisor / 2) / divisor);
                sum[k] += (int)enter[k] - leave[k];
            }
            out[x * step + 3] = 255;
        }
    }
}

int wxr_mica_update(wxr_mica_cache *c, const wxr_mica_image *im,
    uint64_t rev, wxr_mica_rect rect, wxr_mica_layout layout,
    wxr_mica_bgr base, unsigned radius)
{
    int64_t mw = (int64_t)rect.right - rect.left;
    int64_t mh = (int64_t)rect.bottom - rect.top;
    unsigned w, h, sw, sh, pass;
    size_t bytes;
    uint8_t *blurred, *texture;
    if (!c || mw <= 0 || mh <= 0 || mw > 65536 || mh > 65536 ||
        layout < WXR_MICA_FILL || layout > WXR_MICA_TILE || radius > 64 ||
        (im && !valid_image(im)))
        return WXR_MICA_ERROR;
    sw = im ? im->width : 0;
    sh = im ? im->height : 0;
    if (c->blurred && c->revision == rev && c->source_w == sw && c->source_h == sh &&
        c->radius == radius && c->layout == layout && same_rect(c->monitor, rect) &&
        same_color(c->desktop_color, base))
        return WXR_MICA_UNCHANGED;
    w = (unsigned)mw;
    h = (unsigned)mh;
    if (w > WXR_MICA_TEXTURE_LIMIT || h > WXR_MICA_TEXTURE_LIMIT) {
        unsigned longest = w > h ? w : h;
        w = (w * WXR_MICA_TEXTURE_LIMIT + longest / 2) / longest;
        h = (h * WXR_MICA_TEXTURE_LIMIT + longest / 2) / longest;
        if (!w) w = 1;
        if (!h) h = 1;
    }
    bytes = (size_t)w * h * 4;
    blurred = (uint8_t *)malloc(bytes);
    texture = (uint8_t *)malloc(bytes);
    if (!blurred || !texture) {
        free(blurred); free(texture);
        return WXR_MICA_ERROR;
    }
    raster(blurred, w, h, (unsigned)mw, (unsigned)mh, im, layout, base);
    if (im && radius) {
        for (pass = 0; pass < 3; ++pass) {
            box_pass(texture, blurred, w, h, 4, (size_t)w * 4, radius);
            box_pass(blurred, texture, h, w, (size_t)w * 4, 4, radius);
        }
    }
    free(c->blurred); free(c->texture);
    c->blurred = blurred; c->texture = texture; c->has_style = 0;
    c->width = w; c->height = h; c->source_w = sw; c->source_h = sh;
    c->revision = rev; c->radius = radius; c->monitor = rect;
    c->desktop_color = base; c->layout = layout;
    return WXR_MICA_REBUILT;
}

static uint8_t lerp8(unsigned a, unsigned b, unsigned t)
{
    return (uint8_t)((a * (255 - t) + b * t + 127) / 255);
}

/* Non-separable luminosity blend: keep hue, set luminance, then shrink
   chroma towards that luminance just enough to fit the RGB gamut.
   See W3C Compositing and Blending Level 1 (Luminosity / ClipColor).
   A second step blends the tint at the chosen opacity. */
static float mica_lum(float b, float g, float r)
{
    return (11.0f*b + 59.0f*g + 30.0f*r) * 0.01f;
}

static void mica_luminosity_pixel(const uint8_t *p, uint8_t *q, wxr_mica_style s, float level)
{
    float y = mica_lum(p[0],p[1],p[2]), alpha = s.tint_opacity / 255.0f;
    float d[3] = {p[0]-y, p[1]-y, p[2]-y}, scale = 1.0f;
    const uint8_t tint[3] = {s.tint.b,s.tint.g,s.tint.r};
    int k;
    for (k=0; k<3; ++k) {
        float bound = 1.0f;
        if (d[k] < -level) bound = -level/d[k];
        else if (d[k] > 255.0f-level) bound = (255.0f-level)/d[k];
        if (bound < scale) scale = bound;
    }
    for (k=0; k<3; ++k) {
        float v = (level+d[k]*scale)*(1.0f-alpha) + tint[k]*alpha;
        q[k] = (uint8_t)((v < 0 ? 0 : v > 255 ? 255 : v) + 0.5f);
    }
}

int wxr_mica_texture(wxr_mica_cache *c, wxr_mica_style s, wxr_mica_image *out)
{
    size_t i, bytes;
    int changed;
    if (!c || !c->blurred || !out) return WXR_MICA_ERROR;
    bytes = (size_t)c->width * c->height * 4;
    changed = !c->has_style || !same_color(c->style.tint, s.tint) ||
        c->style.saturation != s.saturation || c->style.tint_opacity != s.tint_opacity ||
        c->style.luminosity_blend != s.luminosity_blend;
    if (changed) {
        float level = mica_lum(s.tint.b,s.tint.g,s.tint.r);
        for (i = 0; i < bytes; i += 4) {
            const uint8_t *p = c->blurred + i;
            uint8_t *q = c->texture + i;
            if (s.luminosity_blend) {
                mica_luminosity_pixel(p,q,s,level);
            } else {
                unsigned y = (19u * p[0] + 183u * p[1] + 54u * p[2] + 128) >> 8;
                q[0] = lerp8(lerp8(y, p[0], s.saturation), s.tint.b, s.tint_opacity);
                q[1] = lerp8(lerp8(y, p[1], s.saturation), s.tint.g, s.tint_opacity);
                q[2] = lerp8(lerp8(y, p[2], s.saturation), s.tint.r, s.tint_opacity);
            }
            q[3] = 255;
        }
        c->style = s;
        c->has_style = 1;
    }
    out->bgra = c->texture; out->width = c->width; out->height = c->height;
    out->stride = (size_t)c->width * 4; out->size = bytes;
    return changed ? WXR_MICA_REBUILT : WXR_MICA_UNCHANGED;
}

int wxr_mica_map(const wxr_mica_cache *c, wxr_mica_rect win,
    wxr_mica_rectf *src, wxr_mica_rectf *dst)
{
    wxr_mica_rect a, m;
    double sx, sy;
    if (!c || !c->blurred || !src || !dst || src == dst) return 0;
    m = c->monitor;
    a.left = win.left > m.left ? win.left : m.left;
    a.top = win.top > m.top ? win.top : m.top;
    a.right = win.right < m.right ? win.right : m.right;
    a.bottom = win.bottom < m.bottom ? win.bottom : m.bottom;
    if (a.left >= a.right || a.top >= a.bottom) return 0;
    sx = c->width / ((double)m.right - m.left);
    sy = c->height / ((double)m.bottom - m.top);
    src->left = (float)(((double)a.left - m.left) * sx);
    src->top = (float)(((double)a.top - m.top) * sy);
    src->right = (float)(((double)a.right - m.left) * sx);
    src->bottom = (float)(((double)a.bottom - m.top) * sy);
    dst->left = (float)((double)a.left - win.left);
    dst->top = (float)((double)a.top - win.top);
    dst->right = (float)((double)a.right - win.left);
    dst->bottom = (float)((double)a.bottom - win.top);
    return 1;
}
