#include "Language.h"
#include <string.h>

uint8_t uiLanguageIdx = 0;

struct Translation { const char *en; const char *fa; };
static const Translation translations[] = {
  {"Menu", "منو"},
  {"Settings", "تنظیمات"},
  {"Mode", "حالت دریافت"},
  {"Band", "باند"},
  {"Volume", "بلندی صدا"},
  {"VFO A/B", "حافظه موقت A/B"},
  {"Step", "گام تنظیم"},
  {"Seek", "جستجوی ایستگاه"},
  {"Scan", "پویش"},
  {"Memory", "حافظه"},
  {"Squelch", "حذف نویز"},
  {"Bandwidth", "پهنای باند"},
  {"AGC/ATTN", "AGC و تضعیف"},
  {"AVC", "کنترل صدا"},
  {"SoftMute", "کاهش صدای ضعیف"},
  {"Smart Scan", "پویش هوشمند"},
  {"Brightness", "روشنایی"},
  {"Date/Time", "تاریخ و ساعت"},
  {"UTC Offset", "اختلاف ساعت UTC"},
  {"Sleep Timer", "زمان‌سنج خواب"},
  {"Sleep Mode", "حالت خواب"},
  {"Off Timer", "خاموشی خودکار"},
  {"Theme", "پوسته"},
  {"UI Layout", "چیدمان نمایش"},
  {"Zoom Menu", "درشت‌نمایی منو"},
  {"Scroll Dir.", "جهت پیمایش"},
  {"Enc. Accel.", "شتاب انکودر"},
  {"RDS", "اطلاعات RDS"},
  {"FM Stereo", "استریو FM"},
  {"FM Region", "منطقه FM"},
  {"Capacitor", "خازن آنتن"},
  {"Amp Class", "کلاس تقویت‌کننده"},
  {"Calibration", "کالیبراسیون"},
  {"DSP Patches", "بسته‌های DSP"},
  {"Load EiBi", "بارگذاری EiBi"},
  {"Update FW", "به‌روزرسانی فریمور"},
  {"USB Port", "درگاه USB"},
  {"TCP Port", "درگاه TCP"},
  {"Bluetooth", "بلوتوث"},
  {"Wi-Fi", "وای‌فای"},
  {"About", "درباره دستگاه"},
  {"Wi-Fi Manager", "مدیریت وای‌فای"},
  {"Language", "زبان"},
  {"English", "انگلیسی"},
  {"Persian", "فارسی"},
  {"Off", "خاموش"},
  {"On", "روشن"},
  {"Auto", "خودکار"},
  {"Mono", "تک‌کاناله"},
  {"Scanning...", "در حال پویش..."},
  {"Please wait", "لطفاً صبر کنید"},
  {"Measuring...", "در حال اندازه‌گیری..."},
  {"Signal quality", "کیفیت سیگنال"},
  {"Locked", "قفل‌شده"},
  {"Unlocked", "آزاد"},
  {"CPU Sleep", "خواب پردازنده"},
  {"Default", "پیش‌فرض"},
  {"S-Meter", "نمایشگر قدرت سیگنال"},
  {"Check", "بررسی"},
  {"Update", "به‌روزرسانی"},
  {"Ad hoc", "مستقیم"},
  {"CAT TS-2000", "کنترل CAT"},
  {"FM-DX", "دریافت دوربرد FM"},
  {"HID", "کنترل انسانی"},
  {"Unpair All", "لغو همه جفت‌سازی‌ها"},
  {"AP Only", "فقط نقطه دسترسی"},
  {"AP+Connect", "نقطه دسترسی و اتصال"},
  {"Connect", "اتصال"},
  {"Sync Only", "فقط همگام‌سازی"},
  {"EU/JP/AU", "اروپا/ژاپن/استرالیا"},
  {"US", "آمریکا"},
  {"OFF", "خاموش"},
  {"ON", "روشن"},
  {"AUTO", "خودکار"}
};

const char *languageText(const char *english)
{
  if(!english || uiLanguageIdx == 0) return english;
  for(size_t i=0; i<sizeof(translations)/sizeof(translations[0]); ++i)
    if(strcmp(english, translations[i].en) == 0) return translations[i].fa;
  return english;
}

void languageSelect(int16_t delta)
{
  uiLanguageIdx = (uint8_t)((uiLanguageIdx + ((delta & 1) ? 1 : 0)) & 1);
}
