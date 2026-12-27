#include "Language.h"
#include <assert.h>
#include <string.h>
int main()
{
  uiLanguageIdx = 0;
  assert(strcmp(languageText("Settings"), "Settings") == 0);
  uiLanguageIdx = 1;
  assert(strcmp(languageText("Settings"), "تنظیمات") == 0);
  assert(strcmp(languageText("AP Only"), "فقط نقطه دسترسی") == 0);
  assert(strcmp(languageText("Select Wi-Fi Network"), "انتخاب شبکه وای‌فای") == 0);
  assert(strcmp(languageText("Smart scan active"), "پویش هوشمند فعال است") == 0);
  assert(strcmp(languageText("NTP sync failed"), "همگام‌سازی NTP ناموفق بود") == 0);
  assert(strcmp(languageText("Default"), "پیش‌فرض") == 0);
  assert(strcmp(languageText("eInk"), "جوهر الکترونیکی") == 0);
  assert(strcmp(languageText("Night"), "شب") == 0);
  assert(strcmp(languageText("OPEN"), "باز") == 0);
  assert(strcmp(languageText("LOCK"), "قفل") == 0);
  assert(strcmp(languageText("Text"), "متن") == 0);
  assert(strcmp(languageText("Unpair All"), "لغو همه جفت‌سازی‌ها") == 0);
  assert(strcmp(languageText("D"), "کلاس D") == 0);
  assert(strcmp(languageText("Hz"), "هرتز") == 0);
  assert(strcmp(languageText("(UTC)"), "(زمان هماهنگ جهانی)") == 0);
  assert(strcmp(languageText("Unknown option"), "Unknown option") == 0);
  languageSelect(1);
  assert(uiLanguageIdx == 0);
  languageSelect(-1);
  assert(uiLanguageIdx == 1);
  languageSelect(2);
  assert(uiLanguageIdx == 1);
  languageSelect(3);
  assert(uiLanguageIdx == 0);
}
