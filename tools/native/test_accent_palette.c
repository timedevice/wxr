#include <assert.h>
#include <stdio.h>
#include "../../src/layer/wxraccent.h"

static unsigned channel(uint32_t color, unsigned shift) { return (color >> shift) & 255; }
int main(void) {
  const uint32_t samples[] = {0x000000u, 0xffffffu, 0x945a8cu, 0x0078d4u, 0xff00ffu, 0x00ffffu};
  for (unsigned i = 0; i < sizeof samples / sizeof samples[0]; ++i) {
    assert(wxr_accent_preference_color(samples[i], 4) == samples[i]);
    assert(wxr_accent_preference_color(samples[i], 210) == samples[i]);
    for (unsigned shift = 0; shift < 24; shift += 8) {
      unsigned previous = channel(wxr_accent_preference_color(samples[i], 1), shift);
      assert(previous >= 204);
      for (unsigned j = 2; j <= 7; ++j) {
        unsigned cur = channel(wxr_accent_preference_color(samples[i], j), shift);
        assert(cur <= previous);
        previous = cur;
      }
      assert(previous <= 82);
    }
  }
  assert(wxr_accent_preference_color(0x945a8c, 1) == 0xeadee8);
  assert(wxr_accent_preference_color(0x945a8c, 7) == 0x2f1d2d);
  puts("PASS: uxtheme ordering, unchanged base, extreme accents and purple regression");
  return 0;
}
