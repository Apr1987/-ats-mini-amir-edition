#include "Language.h"
#include <assert.h>
#include <string.h>
int main()
{
  uiLanguageIdx = 0;
  assert(strcmp(languageText("Settings"), "Settings") == 0);
  uiLanguageIdx = 1;
  assert(strcmp(languageText("Settings"), "تنظیمات") == 0);
  assert(strcmp(languageText("AP Only"), "AP تنها") == 0);
  assert(strcmp(languageText("Select Wi-Fi Network"), "انتخاب شبکه وای‌فای") == 0);
  assert(strcmp(languageText("2.4 GHz networks"), "شبکه‌های ۲٫۴ GHz") == 0);
  assert(strcmp(languageText("Scanning nearby access points..."), "جستجوی شبکه‌ها...") == 0);
  assert(strcmp(languageText("Scan failed. Select Rescan."), "خطای پویش؛ دوباره تلاش کنید") == 0);
  assert(strcmp(languageText("No visible networks found."), "شبکه‌ای پیدا نشد") == 0);
  assert(strcmp(languageText("Turn: select  Press: choose  Hold: cancel"), "چرخش: انتخاب، فشار: تأیید، نگه‌دار: لغو") == 0);
  assert(strcmp(languageText("Smart scan active"), "پویش هوشمند فعال است") == 0);
  assert(strcmp(languageText("NTP sync failed"), "همگام‌سازی NTP ناموفق بود") == 0);
  assert(strcmp(languageText("Default"), "پیش‌فرض") == 0);
  assert(strcmp(languageText("eInk"), "جوهر") == 0);
  assert(strcmp(languageText("Night"), "شب") == 0);
  assert(strcmp(languageText("OPEN"), "باز") == 0);
  assert(strcmp(languageText("LOCK"), "قفل") == 0);
  assert(strcmp(languageText("Text"), "متن") == 0);
  assert(strcmp(languageText("Unpair All"), "لغو جفت") == 0);
  assert(strcmp(languageText("D"), "کلاس D") == 0);
  assert(strcmp(languageText("Hz"), "هرتز") == 0);
  assert(strcmp(languageText("Mode"), "مد") == 0);
  assert(strcmp(languageText("Scanning..."), "پویش...") == 0);
  assert(strcmp(languageText("Please wait"), "صبر کنید") == 0);
  assert(strcmp(languageText("Date/Time"), "تاریخ/ساعت") == 0);
  assert(strcmp(languageText("Seek"), "جستجو") == 0);
  assert(strcmp(languageText("SoftMute"), "کاهش نویز") == 0);
  assert(strcmp(languageText("AP+Connect"), "AP+اتصال") == 0);
  assert(strcmp(languageText("Wi-Fi Manager"), "مدیر Wi-Fi") == 0);
  assert(strcmp(languageText("ALL-CT (EU)"), "ALL-CT (EU)") == 0);
  assert(strcmp(languageText("(UTC)"), "(UTC)") == 0);
  assert(strcmp(languageText("Connected to WiFi network (RadioNet)"), "اتصال به شبکه وای‌فای برقرار شد: RadioNet)") == 0);
  assert(strcmp(languageText("IP : 10.1.1.1 or radio.local"), "نشانی IP: 10.1.1.1 یا radio.local") == 0);
  assert(strcmp(languageText("AP: Amir at 10.1.1.1"), "نقطه دسترسی: Amir در 10.1.1.1") == 0);
  assert(strcmp(languageText("Use Access Point Amir"), "از نقطه دسترسی استفاده کنید: Amir") == 0);
  assert(strcmp(languageText("LIVE R24 S8"), "زنده R24 S8") == 0);
  assert(strcmp(languageText("VAR R4 S2 N12"), "تغییر R4 S2 N12") == 0);
  assert(strcmp(languageText("DX03"), "دوربرد 03") == 0);
  assert(strcmp(languageText("Wi-Fi power failed"), "توان وای‌فای تنظیم نشد") == 0);
  assert(strcmp(languageText("Previous setting kept"), "تنظیم قبلی حفظ شد") == 0);
  assert(strcmp(languageText("Updating Firmware"), "در حال به‌روزرسانی فریمور") == 0);
  assert(strcmp(languageText("Patch unavailable"), "بسته DSP در دسترس نیست") == 0);
  assert(strcmp(languageText("SSB patch failed"), "بسته SSB ناموفق بود") == 0);
  assert(strcmp(languageText("Loading SSB"), "بارگذاری SSB") == 0);
  assert(strcmp(languageText("Loading AM"), "بارگذاری AM") == 0);
  assert(strcmp(languageText("Scan the QR code to read"), "کد QR را اسکن کنید") == 0);
  assert(strcmp(languageText("Click the encoder button"), "انکودر را فشار دهید") == 0);
  assert(strcmp(languageText("go to Menu->Settings->About."), "منو / تنظیمات / درباره") == 0);
  assert(strcmp(languageText("To see this screen again,"), "بازگشت به این صفحه:") == 0);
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
