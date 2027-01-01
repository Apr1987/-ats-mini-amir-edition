#include "Language.h"
#include <string.h>

uint8_t uiLanguageIdx = 0;

struct Translation { const char *en; const char *fa; };
static const Translation translations[] = {
  {"Menu", "منو"},
  {"AMIR EDITION", "امیر ادیشن"},
  {"Radio", "رادیو"},
  {"Stations", "ایستگاه‌ها"},
  {"Signal", "سیگنال"},
  {"Explore", "پویش"},
  {"Memory", "حافظه"},
  {"Settings", "تنظیمات"},
  {"Settings", "تنظیمات"},
  {"Mode", "مد"},
  {"Band", "باند"},
  {"Volume", "بلندی صدا"},
  {"VFO A/B", "VFO A/B"},
  {"Step", "گام فرکانس"},
  {"Seek", "جستجو"},
  {"Scan", "پویش"},
  {"Memory", "حافظه"},
  {"Squelch", "اسکولچ"},
  {"Bandwidth", "پهنای باند"},
  {"AGC/ATTN", "بهره/تضعیف"},
  {"AVC", "AVC"},
  {"SoftMute", "کاهش نویز"},
  {"Smart Scan", "پویش هوشمند"},
  {"Radio Learn", "آموزش رادیو"},
  {"Signal Coach", "راهنمای سیگنال"},
  {"Smart Scan Setup", "تنظیم پویش"},
  {"RSSI min", "حداقل RSSI"},
  {"SNR min", "حداقل SNR"},
  {"Step kHz", "گام kHz"},
  {"Dwell ms", "مکث ms"},
  {"Click: next", "فشار: بعدی"},
  {"Brightness", "روشنایی"},
  {"Date/Time", "تاریخ/ساعت"},
  {"UTC Offset", "اختلاف UTC"},
  {"Sleep Timer", "تایمر خواب"},
  {"Sleep Mode", "حالت خواب"},
  {"Off Timer", "تایمر خاموش"},
  {"Theme", "پوسته"},
  {"UI Layout", "چیدمان"},
  {"Zoom Menu", "بزرگ‌نمایی"},
  {"Scroll Dir.", "جهت پیمایش"},
  {"Enc. Accel.", "شتاب انکودر"},
  {"RDS", "اطلاعات RDS"},
  {"FM Stereo", "استریو FM"},
  {"FM Region", "منطقه FM"},
  {"Capacitor", "خازن آنتن"},
  {"Amp Class", "کلاس آمپ"},
  {"Calibration", "تنظیم دقیق"},
  {"DSP Patches", "بسته DSP"},
  {"Load EiBi", "داده EiBi"},
  {"Update FW", "آپدیت FW"},
  {"USB Port", "درگاه USB"},
  {"TCP Port", "درگاه TCP"},
  {"Bluetooth", "بلوتوث"},
  {"Wi-Fi", "وای‌فای"},
  {"About", "درباره"},
  {"Wi-Fi Manager", "مدیر Wi-Fi"},
  {"Language", "زبان"},
  {"English", "انگلیسی"},
  {"Persian", "فارسی"},
  {"Off", "خاموش"},
  {"On", "روشن"},
  {"Auto", "خودکار"},
  {"Mono", "تک‌کاناله"},
  {"Scanning...", "پویش..."},
  {"Please wait", "صبر کنید"},
  {"Measuring...", "سنجش..."},
  {"Signal quality", "کیفیت"},
  {"Locked", "قفل‌شده"},
  {"Unlocked", "آزاد"},
  {"CPU Sleep", "خواب پردازنده"},
  {"Default", "پیش‌فرض"},
  {"S-Meter", "S متر"},
  {"Check", "بررسی"},
  {"Update", "آپدیت"},
  {"Ad hoc", "مستقیم"},
  {"CAT TS-2000", "CAT"},
  {"FM-DX", "DX-FM"},
  {"HID", "HID"},
  {"Unpair All", "لغو جفت"},
  {"AP Only", "AP تنها"},
  {"AP+Connect", "AP+اتصال"},
  {"Connect", "اتصال"},
  {"Sync Only", "فقط همگام"},
  {"EU/JP/AU", "EU/JP/AU"},
  {"US", "آمریکا"},
  {"OFF", "خاموش"},
  {"ON", "روشن"},
  {"AUTO", "خودکار"},
  {"Select Wi-Fi Network", "انتخاب شبکه وای‌فای"},
  {"2.4 GHz networks", "شبکه‌های ۲٫۴ GHz"},
  {"Scanning nearby access points...", "جستجوی شبکه‌ها..."},
  {"Hold: cancel", "نگه‌دارید: لغو"},
  {"Scan failed. Select Rescan.", "خطای پویش؛ دوباره تلاش کنید"},
  {"No visible networks found.", "شبکه‌ای پیدا نشد"},
  {"Rescan networks", "پویش دوباره شبکه‌ها"},
  {"Enter SSID manually...", "ورود دستی نام شبکه..."},
  {"Turn: select  Press: choose  Hold: cancel", "چرخش: انتخاب، فشار: تأیید، نگه‌دار: لغو"},
  {"Wi-Fi Password", "رمز وای‌فای"},
  {"Wi-Fi SSID", "نام شبکه وای‌فای"},
  {"Memory Station Name", "نام ایستگاه در حافظه"},
  {"Invalid UTF-8 text", "متن UTF-8 نامعتبر"},
  {"Unsupported text sequence", "دنباله متنی پشتیبانی‌نشده"},
  {"Memory label not saved", "نام حافظه ذخیره نشد"},
  {"Maximum 48 UTF-8 bytes", "حداکثر ۴۸ بایت UTF-8"},
  {"Memory label saved", "نام حافظه ذخیره شد"},
  {"Stored in extended label data", "در بخش نام تکمیلی ذخیره شد"},
  {"Wi-Fi credentials saved", "اطلاعات وای‌فای ذخیره شد"},
  {"Connecting to selected network", "در حال اتصال به شبکه انتخاب‌شده"},
  {"Invalid Wi-Fi credentials", "اطلاعات وای‌فای نامعتبر است"},
  {"Password must be 8-63 bytes or blank", "رمز باید ۸ تا ۶۳ بایت یا خالی باشد"},
  {"Enter a network SSID", "نام شبکه را وارد کنید"},
  {"Maximum 32 UTF-8 bytes", "حداکثر ۳۲ بایت UTF-8"},
  {"Save a frequency first", "ابتدا یک فرکانس ذخیره کنید"},
  {"Then long-press its memory slot", "سپس خانه حافظه را نگه دارید"},
  {"Wi-Fi selection cancelled", "انتخاب وای‌فای لغو شد"},
  {"Wi-Fi scan in progress", "پویش وای‌فای در حال انجام است"},
  {"Keyboard cancelled", "صفحه‌کلید لغو شد"},
  {"AM", "AM"},
  {"USB", "USB"},
  {"LSB", "LSB"},
  {"FM", "FM"},
  {"Memory full", "حافظه پر است"},
  {"No empty memory slot", "خانه خالی در حافظه نیست"},
  {"Select a narrow AM SW band", "یک باند باریک موج کوتاه AM انتخاب کنید"},
  {"Smart scan unavailable", "پویش هوشمند در دسترس نیست"},
  {"DX", "DX"},
  {"LIVE", "زنده"},
  {"VAR", "تغییرات"},
  {"Dial: Volume", "انکودر: بلندی صدا"},
  {"Dial: Frequency", "انکودر: فرکانس"},
  {"Review closed", "بازبینی بسته شد"},
  {"No more candidates saved", "کاندیدای دیگری برای ذخیره نیست"},
  {"Patch request busy", "درخواست بسته DSP مشغول است"},
  {"Try again when finished", "پس از پایان دوباره تلاش کنید"},
  {"Smart scan active", "پویش هوشمند فعال است"},
  {"Click: pause  Short: stop", "فشار: مکث  کوتاه: توقف"},
  {"Smart scan paused", "پویش هوشمند مکث شده"},
  {"Click to resume  Short: stop", "فشار: ادامه  کوتاه: توقف"},
  {"Smart scan cancelled", "پویش هوشمند لغو شد"},
  {"Radio settings restored", "تنظیمات رادیو بازگردانده شد"},
  {"Listening to candidate", "در حال شنیدن فرکانس پیشنهادی"},
  {"Rotate: next  Click: save", "چرخش: بعدی  فشار: ذخیره"},
  {"Scan complete", "پویش کامل شد"},
  {"No clear signals found", "سیگنال واضحی پیدا نشد"},
  {"Smart scan failed", "پویش هوشمند ناموفق بود"},
  {"Frequency check failed", "بررسی فرکانس ناموفق بود"},
  {"Candidate saved", "فرکانس پیشنهادی ذخیره شد"},
  {"All results reviewed", "همه نتایج بررسی شدند"},
  {"Time synchronized", "ساعت همگام شد"},
  {"NTP sync failed", "همگام‌سازی NTP ناموفق بود"},
  {"Connecting to WiFi network...", "در حال اتصال به شبکه وای‌فای..."},
  {"Synchronizing time...", "در حال همگام‌سازی ساعت..."},
  {"No WiFi connection", "اتصال وای‌فای برقرار نیست"},
  {"ALL-CT (EU)", "ALL-CT (EU)"},
  {"ALL-CT (US)", "ALL-CT (US)"},
  {"ALL (EU)", "ALL (EU)"},
  {"ALL (US)", "ALL (US)"},
  {"Max Attn", "تضعیف"},
  {"Max Gain", "بهره"},
  {"Hold", "نگه‌داشتن"},
  {"min", "دقیقه"},
  {"sec", "ثانیه"},
  {"Step:", "گام:"},
  {"AGC:", "AGC:"},
  {"Att:", "تضعیف:"},
  {"Vol:", "صدا:"},
  {"mute", "بی‌صدا"},
  {"AVC:", "AVC:"},
  {"Time:", "زمان:"},
  {"Scan the QR code to read", "کد QR را اسکن کنید"},
  {"the User Manual.", "دفترچه راهنمای کاربر"},
  {"Click the encoder button", "انکودر را فشار دهید"},
  {"to continue.", "برای ادامه."},
  {"Rotate the encoder to see", "برای صفحه بعد بچرخانید"},
  {"the next page.", "صفحه بعد."},
  {"To see this screen again,", "بازگشت به این صفحه:"},
  {"go to Menu->Settings->About.", "منو / تنظیمات / درباره"},
  {"Text", "متن"},
  {"eInk", "جوهر"},
  {"Pager", "پیجر"},
  {"Orange", "نارنجی"},
  {"Night", "شب"},
  {"Phosphor", "فسفر"},
  {"Space", "فضا"},
  {"Magenta", "ارغوانی"},
  {"Light", "روشن"},
  {"Dark", "تیره"},
  {"OPEN", "باز"},
  {"LOCK", "قفل"},
  {"D", "کلاس D"},
  {"(UTC)", "(UTC)"},
  {"BW:", "پهنای:"},
  {"Zzz:", "خواب:"},
  {"PI:", "PI:"},
  {"dB", "دسی‌بل"},
  {"Hz", "هرتز"},
  {"Wi-Fi power failed", "توان وای‌فای تنظیم نشد"},
  {"Previous setting kept", "تنظیم قبلی حفظ شد"},
  {"DX frequency selected", "فرکانس DX انتخاب شد"},
  {"AM shortwave tuning", "تنظیم موج کوتاه AM"},
  {"DX tune failed", "تنظیم DX ناموفق بود"},
  {"Frequency not supported", "فرکانس پشتیبانی نمی‌شود"},
  {"Updating Firmware", "در حال به‌روزرسانی فریمور"},
  {"Patch unavailable", "بسته DSP در دسترس نیست"},
  {"Using Default", "استفاده از پیش‌فرض"},
  {"SSB patch failed", "بسته SSB ناموفق بود"},
  {"AM patch failed", "بسته AM ناموفق بود"},
  {"Loading SSB", "بارگذاری SSB"},
  {"Loading AM", "بارگذاری AM"}
};

struct PrefixTranslation { const char *en; const char *fa; bool replaceOr; bool replaceAt; };
static const PrefixTranslation dynamicTranslations[] = {
  {"Use Access Point ", "از نقطه دسترسی استفاده کنید: ", false, false},
  {"Connected to WiFi network (", "اتصال به شبکه وای‌فای برقرار شد: ", false, false},
  {"IP : ", "نشانی IP: ", true, false},
  {"AP: ", "نقطه دسترسی: ", false, true},
  {"LIVE R", "زنده R", false, false},
  {"VAR R", "تغییر R", false, false},
  {"DX", "دوربرد ", false, false}
};

const char *languageText(const char *english)
{
  if(!english || uiLanguageIdx == 0) return english;
  for(size_t i=0; i<sizeof(translations)/sizeof(translations[0]); ++i)
    if(strcmp(english, translations[i].en) == 0) return translations[i].fa;

  // Preserve dynamic SSIDs, host names, and IP values while translating
  // only the fixed English prefix and the small connector words we own.
  static char translated[128];
  for(size_t i=0; i<sizeof(dynamicTranslations)/sizeof(dynamicTranslations[0]); ++i)
  {
    const PrefixTranslation &entry = dynamicTranslations[i];
    const size_t prefixLength = strlen(entry.en);
    if(strncmp(english, entry.en, prefixLength) != 0) continue;

    size_t out = 0;
    const size_t faLength = strlen(entry.fa);
    while(out < faLength && out < sizeof(translated) - 1)
      translated[out] = entry.fa[out], ++out;

    const char *suffix = english + prefixLength;
    while(*suffix && out < sizeof(translated) - 1)
    {
      const char *token = nullptr;
      const char *replacement = nullptr;
      size_t tokenLength = 0, replacementLength = 0;
      if(entry.replaceOr && strncmp(suffix, " or ", 4) == 0)
      {
        token = suffix; tokenLength = 4; replacement = " یا "; replacementLength = strlen(replacement);
      }
      else if(entry.replaceAt && strncmp(suffix, " at ", 4) == 0)
      {
        token = suffix; tokenLength = 4; replacement = " در "; replacementLength = strlen(replacement);
      }
      if(token)
      {
        for(size_t j=0; j<replacementLength && out < sizeof(translated)-1; ++j)
          translated[out++] = replacement[j];
        suffix += tokenLength;
      }
      else translated[out++] = *suffix++;
    }
    translated[out] = '\0';
    return translated;
  }
  return english;
}

void languageSelect(int16_t delta)
{
  uiLanguageIdx = (uint8_t)((uiLanguageIdx + ((delta & 1) ? 1 : 0)) & 1);
}
