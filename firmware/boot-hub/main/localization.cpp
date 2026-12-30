#include "localization.hpp"

#include <array>
#include <cstddef>

namespace amir::boot_hub {
namespace {
using Catalog = std::array<const char*, static_cast<std::size_t>(TextKey::Count)>;

constexpr Catalog kEnglish = {
    "AMIR BOOT HUB", "Installed Projects", "Online Catalog", "Storage Manager",
    "Wi-Fi", "Backup & Restore", "Settings", "Recovery", "Language", "About",
    "Scan Networks", "Saved Networks", "Connection Status", "Check for Updates",
    "Update BOOT HUB", "Confirm", "Cancel", "Ready", "No projects installed",
    "Connecting", "Connected", "Disconnected", "Update available",
    "Verifying update", "Installing update", "Update failed"};

constexpr Catalog kPersian = {
    "مدیر بوت امیر", "پروژه‌های نصب‌شده", "فهرست آنلاین پروژه‌ها", "مدیریت حافظه",
    "وای‌فای", "پشتیبان‌گیری و بازیابی", "تنظیمات", "بازیابی", "زبان", "درباره",
    "جست‌وجوی شبکه‌ها", "شبکه‌های ذخیره‌شده", "وضعیت اتصال", "بررسی به‌روزرسانی",
    "به‌روزرسانی مدیر بوت", "تأیید", "لغو", "آماده", "هیچ پروژه‌ای نصب نشده",
    "در حال اتصال", "متصل شد", "قطع شد", "به‌روزرسانی موجود است",
    "در حال بررسی به‌روزرسانی", "در حال نصب به‌روزرسانی", "به‌روزرسانی ناموفق بود"};
}

const char* localizedText(Locale locale, TextKey key) {
  const auto index = static_cast<std::size_t>(key);
  if (index >= static_cast<std::size_t>(TextKey::Count)) return "";
  return locale == Locale::Persian ? kPersian[index] : kEnglish[index];
}

TextDirection textDirection(Locale locale) {
  return locale == Locale::Persian ? TextDirection::RightToLeft
                                   : TextDirection::LeftToRight;
}

const char* localeCode(Locale locale) {
  return locale == Locale::Persian ? "fa-IR" : "en";
}

}  // namespace amir::boot_hub
