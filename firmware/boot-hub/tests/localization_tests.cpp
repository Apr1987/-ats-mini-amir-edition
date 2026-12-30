#include "localization.hpp"

#include <cassert>
#include <cstring>
#include <iostream>

using namespace amir::boot_hub;

int main() {
  assert(std::strcmp(localeCode(Locale::English), "en") == 0);
  assert(std::strcmp(localeCode(Locale::Persian), "fa-IR") == 0);
  assert(textDirection(Locale::English) == TextDirection::LeftToRight);
  assert(textDirection(Locale::Persian) == TextDirection::RightToLeft);
  assert(std::strcmp(localizedText(Locale::English, TextKey::Wifi), "Wi-Fi") == 0);
  assert(std::strcmp(localizedText(Locale::Persian, TextKey::Wifi), "وای‌فای") == 0);
  assert(std::strlen(localizedText(Locale::Persian, TextKey::InstalledProjects)) > 0);
  assert(std::strcmp(localizedText(Locale::Persian, TextKey::UpdateBootHub),
                     "به‌روزرسانی مدیر بوت") == 0);
  assert(std::strcmp(localizedText(Locale::English, TextKey::Count), "") == 0);
  std::cout << "BOOT HUB localization catalog tests passed\n";
  return 0;
}
