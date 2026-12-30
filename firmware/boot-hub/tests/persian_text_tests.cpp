#include "PersianText.h"
#include <cassert>
#include <cstring>
#include <string>

int main() {
  char out[128];
  assert(PersianText::shape("با", out, sizeof(out)));
  assert(std::strcmp(out, "\xEF\xBA\x91\xEF\xBA\x8E") == 0);
  assert(PersianText::shape("ATS 123", out, sizeof(out)));
  assert(std::strcmp(out, "ATS 123") == 0);
  assert(PersianText::shape("ب\xE2\x80\x8C" "ب", out, sizeof(out)));
  assert(std::strcmp(out, "\xEF\xBA\x8F\xE2\x80\x8C\xEF\xBA\x8F") == 0);

  char visual[128];
  const char shaped[] = "\xEF\xBA\x91\xEF\xBA\x8E";
  assert(PersianText::visualOrder(shaped, visual, sizeof(visual)));
  assert(std::strcmp(visual, "\xEF\xBA\x8E\xEF\xBA\x91") == 0);
  const char mixed[] = "\xEF\xBA\x91\xEF\xBA\x8E AM 12";
  assert(PersianText::visualOrder(mixed, visual, sizeof(visual)));
  assert(std::strcmp(visual, "AM 12 \xEF\xBA\x8E\xEF\xBA\x91") == 0);
  assert(PersianText::shape("ۀ", out, sizeof(out)));
  assert(std::strcmp(out, "\xEF\xAE\xA4") == 0);
  assert(PersianText::shape("ی", out, sizeof(out)));
  assert(std::strcmp(out, "\xEF\xAF\xBC") == 0);
  assert(PersianText::shape("ي", out, sizeof(out)));
  assert(std::strcmp(out, "\xEF\xBB\xB1") == 0);
  assert(PersianText::shape("نی", out, sizeof(out)));
  assert(std::strcmp(out, "\xEF\xBB\xA7\xEF\xAF\xBD") == 0);
  const char marked[] = "\xEF\xBA\x8F\xD9\x8E";
  assert(PersianText::visualOrder(marked, visual, sizeof(visual)));
  assert(std::strcmp(visual, marked) == 0);
  // Shape the maximum supported code-point count without a large scratch array.
  std::string long_shape;
  for (int i = 0; i < 128; ++i) {
    long_shape += "ب";
    long_shape += "ا";
  }
  char long_shaped[1024];
  assert(PersianText::shape(long_shape.c_str(), long_shaped,
                            sizeof(long_shaped)));

  // Preserve the legacy overlapping-buffer behavior.
  char in_place[64] = "با";
  assert(PersianText::shape(in_place, in_place, sizeof(in_place)));
  assert(std::strcmp(in_place, "\xEF\xBA\x91\xEF\xBA\x8E") == 0);

  char shifted_overlap[64] = "با";
  assert(PersianText::shape(shifted_overlap, shifted_overlap + 1,
                            sizeof(shifted_overlap) - 1));
  assert(std::strcmp(shifted_overlap + 1,
                     "\xEF\xBA\x91\xEF\xBA\x8E") == 0);

  // The 256-code-point limit remains enforced.
  std::string too_long;
  for (int i = 0; i < 257; ++i) too_long += "A";
  assert(!PersianText::shape(too_long.c_str(), long_shaped,
                             sizeof(long_shaped)));

  char tiny[3];
  assert(!PersianText::shape("سلام", tiny, sizeof(tiny)) && tiny[0] == 0);
  assert(!PersianText::shape("\xF0\x80\x80\x80", out, sizeof(out)));
  // Exercise the full 256-code-point bound without a large stack workspace.
  std::string long_rtl;
  std::string expected_rtl;
  for (int i = 0; i < 128; ++i) {
    long_rtl += "ب";
    long_rtl += "ا";
    expected_rtl += "ا";
    expected_rtl += "ب";
  }
  char long_visual[1024];
  assert(PersianText::visualOrder(long_rtl.c_str(), long_visual,
                                  sizeof(long_visual)));
  assert(std::strcmp(long_visual, expected_rtl.c_str()) == 0);

}
