/* Shared Aero accent palette. Packed colors keep their input byte order (Win32 COLORREF here). */
#ifndef WXR_ACCENT_H
#define WXR_ACCENT_H
#include <stdint.h>

/* -3..3 = darkest..lightest. Strong endpoint tints stay legible even if Aero's
   chosen color is near black/white. XAML chooses the endpoint for link text. */
static inline uint32_t wxr_accent_shade(uint32_t rgb, int shade) {
  static const unsigned tints[] = { 0, 24, 56, 80 };
  static const unsigned tones[] = { 0, 18, 42, 68 };
  uint32_t out = 0;
  if (shade < -3 || shade > 3) return rgb & 0x00ffffffu;
  for (unsigned shift = 0; shift < 24; shift += 8) {
    unsigned c = (rgb >> shift) & 255;
    unsigned n = shade < 0 ? c * (100 - tones[-shade]) :
      c * (100 - tints[shade]) + 255 * tints[shade];
    out |= ((n + 50) / 100) << shift;
  }
  return out;
}

/* Desaturated/darker accents run in the opposite direction to UIColorType:
   uxtheme type 1 = Light3, 4 = Accent, 7 = Dark3. */
static inline uint32_t wxr_accent_preference_color(uint32_t base, unsigned type) {
  return wxr_accent_shade(base, type >= 1 && type <= 7 ? 4 - (int)type : 0);
}
#endif
