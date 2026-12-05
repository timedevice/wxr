#ifndef WXR_MICA_H
#define WXR_MICA_H
#include <stddef.h>
#include <stdint.h>

typedef struct { int32_t left, top, right, bottom; } wxr_mica_rect;
typedef struct { float left, top, right, bottom; } wxr_mica_rectf;
typedef struct { uint8_t b, g, r; } wxr_mica_bgr;
typedef struct {
    const uint8_t *bgra; /* top-down, opaque; source alpha is ignored */
    unsigned width, height;
    size_t stride, size;
} wxr_mica_image;

typedef enum {
    WXR_MICA_FILL, WXR_MICA_FIT, WXR_MICA_STRETCH, WXR_MICA_CENTER, WXR_MICA_TILE
} wxr_mica_layout;

typedef struct wxr_mica_cache wxr_mica_cache;
typedef struct {
    wxr_mica_bgr tint;
    uint8_t tint_opacity, saturation; /* 0..255; saturation applies to linear mode */
    uint8_t luminosity_blend; /* shift luminance before tinting */
} wxr_mica_style;

enum {
    WXR_MICA_ERROR = -1, WXR_MICA_UNCHANGED = 0, WXR_MICA_REBUILT = 1,
    WXR_MICA_SOURCE_LIMIT = 16384, WXR_MICA_TEXTURE_LIMIT = 512
};

/* One cache per monitor. Own it on one thread or synchronize externally. */
wxr_mica_cache *wxr_mica_create(void);
void wxr_mica_destroy(wxr_mica_cache *cache);
wxr_mica_style wxr_mica_style_default(int dark, int active);
/* Bump revision whenever source pixels change. NULL image builds desktop_color.
   radius is a box radius in texture pixels; three passes approximate a Gaussian.
   On failure the last good cache remains untouched. */
int wxr_mica_update(wxr_mica_cache *cache, const wxr_mica_image *image,
    uint64_t revision, wxr_mica_rect monitor, wxr_mica_layout layout,
    wxr_mica_bgr desktop_color, unsigned radius);
/* Recolor cached blur without reading the wallpaper or running blur again.
   Result is opaque BGRA8; borrowed until next successful rebuild/recolor/destroy. */
int wxr_mica_texture(wxr_mica_cache *cache, wxr_mica_style style, wxr_mica_image *out);
/* Map intersecting window/monitor rectangles, in physical screen pixels, to
   source bitmap pixel-edge coordinates and window-local destination coordinates.
   Returns 0 for no overlap or invalid input, leaving output unchanged. */
int wxr_mica_map(const wxr_mica_cache *cache, wxr_mica_rect window,
    wxr_mica_rectf *source, wxr_mica_rectf *destination);
#endif
