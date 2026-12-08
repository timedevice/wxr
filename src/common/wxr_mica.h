#ifndef WXR_MICA_H
#define WXR_MICA_H
#include <wincodec.h>

static DWORD wxr_mica_rgb(DWORD base, LONG wallpaper_generation)
{
    static LONG generation = -1;
    static DWORD sampled;
    static BOOL valid;
    DWORD result = 0;
    int shift;
    if (generation != wallpaper_generation) {
        WCHAR path[MAX_PATH] = {0};
        IWICImagingFactory *wic = NULL;
        IWICBitmapDecoder *decoder = NULL;
        IWICBitmapFrameDecode *frame = NULL;
        IWICBitmapScaler *scaler = NULL;
        IWICFormatConverter *converter = NULL;
        BYTE pixels[16 * 16 * 4];
        HRESULT hr = E_FAIL;
        generation = wallpaper_generation;
        valid = FALSE;
        if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) && path[0]) {
            hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory,
                                  (void **)&wic);
        }
        if (SUCCEEDED(hr)) {
            hr = wic->lpVtbl->CreateDecoderFromFilename(wic, path, NULL, GENERIC_READ, WICDecodeMetadataCacheOnLoad,
                                                        &decoder);
        }
        if (SUCCEEDED(hr)) {
            hr = decoder->lpVtbl->GetFrame(decoder, 0, &frame);
        }
        if (SUCCEEDED(hr)) {
            hr = wic->lpVtbl->CreateBitmapScaler(wic, &scaler);
        }
        if (SUCCEEDED(hr)) {
            hr = scaler->lpVtbl->Initialize(scaler, (IWICBitmapSource *)frame, 16, 16, WICBitmapInterpolationModeFant);
        }
        if (SUCCEEDED(hr)) {
            hr = wic->lpVtbl->CreateFormatConverter(wic, &converter);
        }
        if (SUCCEEDED(hr)) {
            hr = converter->lpVtbl->Initialize(converter, (IWICBitmapSource *)scaler, &GUID_WICPixelFormat32bppBGR,
                                               WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom);
        }
        if (SUCCEEDED(hr)) {
            hr = converter->lpVtbl->CopyPixels(converter, NULL, 64, sizeof pixels, pixels);
        }
        if (SUCCEEDED(hr)) {
            UINT red = 0, green = 0, blue = 0, index;
            for (index = 0; index < 256; index++) {
                blue += pixels[index * 4];
                green += pixels[index * 4 + 1];
                red += pixels[index * 4 + 2];
            }
            sampled = ((red / 256) << 16) | ((green / 256) << 8) | (blue / 256);
            valid = TRUE;
        }
        if (converter) {
            converter->lpVtbl->Release(converter);
        }
        if (scaler) {
            scaler->lpVtbl->Release(scaler);
        }
        if (frame) {
            frame->lpVtbl->Release(frame);
        }
        if (decoder) {
            decoder->lpVtbl->Release(decoder);
        }
        if (wic) {
            wic->lpVtbl->Release(wic);
        }
    }
    if (!valid) {
        return base;
    }
    for (shift = 0; shift <= 16; shift += 8) {
        result |= ((((base >> shift) & 255) * 4 + ((sampled >> shift) & 255)) / 5) << shift;
    }
    return result;
}
#endif
