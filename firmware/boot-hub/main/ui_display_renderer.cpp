#include "ui_display_renderer.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iterator>

#include "PersianText.h"

namespace amir::boot_hub {
namespace {
constexpr int kMargin = 8;
constexpr int kHeaderHeight = 28;
constexpr int kFooterHeight = 20;
constexpr int kRowHeight = 19;
constexpr int kRowGap = 2;
constexpr std::size_t kTextBufferSize = 256;

const char* key(Locale locale, TextKey text_key) {
  return localizedText(locale, text_key);
}
}  // namespace

UiDisplayRenderer::UiDisplayRenderer(IUiCanvas& canvas, Locale locale)
    : canvas_(canvas), locale_(locale) {}

void UiDisplayRenderer::setLocale(Locale locale) { locale_ = locale; }

const char* UiDisplayRenderer::prepareText(
    const char* text, std::array<char, kTextBufferSize>& shaped,
    std::array<char, kTextBufferSize>& visual) const {
  if (text == nullptr || locale_ != Locale::Persian) return text;
  if (!PersianText::shape(text, shaped.data(), shaped.size())) return text;
  if (!PersianText::visualOrder(shaped.data(), visual.data(), visual.size()))
    return shaped.data();
  return visual.data();
}

const char* UiDisplayRenderer::titleFor(const UiSnapshot& s) const {
  switch (s.page) {
    case Page::Home: return key(locale_, TextKey::Brand);
    case Page::Projects: return key(locale_, TextKey::InstalledProjects);
    case Page::Catalog: return key(locale_, TextKey::OnlineCatalog);
    case Page::Storage: return key(locale_, TextKey::StorageManager);
    case Page::Wifi: return key(locale_, TextKey::Wifi);
    case Page::BackupRestore: return key(locale_, TextKey::BackupRestore);
    case Page::Settings: return key(locale_, TextKey::Settings);
    case Page::Recovery: return key(locale_, TextKey::Recovery);
    case Page::Power: return locale_ == Locale::Persian ? "خاموشی و راه‌اندازی" : "Power & Restart";
    case Page::PowerConfirm: return locale_ == Locale::Persian ? "تأیید عملیات برق" : "Confirm Power Action";
    case Page::Confirm: return locale_ == Locale::Persian ? "تأیید عملیات" : "Confirm Action";
    case Page::ProjectDetail:
    case Page::CatalogDetail: return nullptr;
  }
  return nullptr;
}

const char* UiDisplayRenderer::rowFor(Page page, std::size_t i, Locale locale) const {
  switch (page) {
    case Page::Power: {
      static constexpr const char* en[] = {
        "Restart Radio", "Low-Power Shutdown", "Return to BOOT HUB",
        "Emergency Restart", "Auto Shutdown: Off", "Auto Shutdown: 5 min",
        "Auto Shutdown: 15 min", "Auto Shutdown: 30 min", "Back"};
      static constexpr const char* fa[] = {
        "راه‌اندازی مجدد رادیو", "خاموشی کم‌مصرف", "بازگشت به BOOT HUB",
        "راه‌اندازی اضطراری", "خاموشی خودکار: غیرفعال", "خاموشی خودکار: ۵ دقیقه",
        "خاموشی خودکار: ۱۵ دقیقه", "خاموشی خودکار: ۳۰ دقیقه", "بازگشت"};
      return i < std::size(en) ? (locale == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::PowerConfirm: {
      static constexpr const char* en[] = {"Confirm", "Cancel"};
      static constexpr const char* fa[] = {"تأیید", "لغو"};
      return i < 2 ? (locale == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::Home: {
      static constexpr TextKey rows[] = {TextKey::InstalledProjects, TextKey::OnlineCatalog,
        TextKey::StorageManager, TextKey::Wifi, TextKey::BackupRestore, TextKey::Settings,
        TextKey::Recovery};
      if (i < std::size(rows)) return key(locale, rows[i]);
      return i == 7 ? (locale == Locale::Persian ? "خاموشی و راه‌اندازی" : "Power & Restart") : nullptr;
    }
    case Page::Wifi: {
      static constexpr TextKey rows[] = {TextKey::ScanNetworks, TextKey::SavedNetworks,
        TextKey::ConnectionStatus};
      if (i < std::size(rows)) return key(locale, rows[i]);
      return i == 3 ? (locale == Locale::Persian ? "بازگشت" : "Back") : nullptr;
    }
    case Page::Storage: {
      static constexpr const char* en[] = {"App Slots", "Cache", "Reserved Space", "Back"};
      static constexpr const char* fa[] = {"اسلات برنامه‌ها", "حافظه نهان", "فضای رزروشده", "بازگشت"};
      return i < std::size(en) ? (locale == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::BackupRestore: {
      static constexpr const char* en[] = {"Create Backup", "Restore Backup", "Back"};
      static constexpr const char* fa[] = {"ایجاد پشتیبان", "بازیابی پشتیبان", "بازگشت"};
      return i < std::size(en) ? (locale == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::Settings: {
      static constexpr const char* en[] = {"Auto-start", "Display", "Language", "About"};
      static constexpr const char* fa[] = {"اجرای خودکار", "نمایشگر", "زبان", "درباره"};
      return i < std::size(en) ? (locale == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::Recovery: {
      static constexpr const char* en[] = {"Verify Projects", "Boot Metadata", "USB Recovery Help", "Back"};
      static constexpr const char* fa[] = {"بررسی پروژه‌ها", "فراداده بوت", "راهنمای بازیابی USB", "بازگشت"};
      return i < std::size(en) ? (locale == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::Confirm: {
      static constexpr const char* en[] = {"Confirm", "Cancel"};
      static constexpr const char* fa[] = {"تأیید", "لغو"};
      return i < 2 ? (locale == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    default: return nullptr;
  }
}

void UiDisplayRenderer::render(const UiSnapshot& s) {
  const int w = canvas_.width(), h = canvas_.height();
  if (w <= 0 || h <= 0) return;
  canvas_.fill(UiColor::Background);
  canvas_.fillRect(0, 0, w, kHeaderHeight, UiColor::Surface);
  std::array<char, kTextBufferSize> shaped{};
  std::array<char, kTextBufferSize> visual{};
  const char* fixed_title = titleFor(s);
  const char* title = prepareText(fixed_title ? fixed_title : s.title.c_str(), shaped, visual);
  const auto align = locale_ == Locale::Persian ? UiTextAlign::Right : UiTextAlign::Left;
  canvas_.drawText(kMargin, 3, w - 2*kMargin, kHeaderHeight - 4,
                   title, align, UiColor::Accent);
  canvas_.drawLine(0, kHeaderHeight, w, kHeaderHeight, UiColor::Muted);
  const int available = std::max(0, h - kHeaderHeight - kFooterHeight - 4);
  const int visible = std::max(1, available / (kRowHeight + kRowGap));
  const std::size_t first = s.first_row;
  const std::size_t total = s.total_rows == 0 ? s.rows.size() : s.total_rows;
  const std::size_t last = std::min(total, first + static_cast<std::size_t>(visible));
  for (std::size_t i = first; i < last; ++i) {
    const std::size_t row_offset = i - first;
    if (row_offset >= s.rows.size()) break;
    const int y = kHeaderHeight + 3 + static_cast<int>(row_offset)*(kRowHeight+kRowGap);
    const bool selected = i == s.selected;
    if (selected) canvas_.fillRect(3, y, w-6, kRowHeight, UiColor::Selected);
    const char* localized = rowFor(s.page, i, locale_);
    const char* source = localized ? localized : s.rows[row_offset].c_str();
    const char* row = prepareText(source, shaped, visual);
    canvas_.drawText(kMargin+2, y, w-2*(kMargin+2), kRowHeight, row,
                     align, selected ? UiColor::Background : UiColor::Text);
  }
  const int fy = h-kFooterHeight;
  canvas_.drawLine(0, fy, w, fy, UiColor::Muted);
  std::array<char, kTextBufferSize> footer{};
  const char* footer_source = s.status.c_str();
  if (s.countdown_ms > 0) {
    const auto seconds = (s.countdown_ms + 999u) / 1000u;
    std::snprintf(footer.data(), footer.size(), "%s  %lus",
                  s.status.c_str(), static_cast<unsigned long>(seconds));
    footer_source = footer.data();
  }
  const char* footer_text = prepareText(footer_source, shaped, visual);
  canvas_.drawText(kMargin, fy+2, w-2*kMargin, kFooterHeight-3,
                   footer_text, align, UiColor::Muted);
}

void UiDisplayRenderer::renderWifi(const WifiUiSnapshot& s) {
  const int w = canvas_.width(), h = canvas_.height();
  if (w <= 0 || h <= 0) return;
  canvas_.fill(UiColor::Background);
  canvas_.fillRect(0, 0, w, 26, UiColor::Surface);
  std::array<char, kTextBufferSize> shaped{};
  std::array<char, kTextBufferSize> visual{};
  const auto align = locale_ == Locale::Persian ? UiTextAlign::Right : UiTextAlign::Left;
  const char* title = prepareText(locale_ == Locale::Persian ? "شبکه بی‌سیم" : "Wi-Fi",
                                  shaped, visual);
  canvas_.drawText(kMargin, 2, w - 2*kMargin, 22, title, align, UiColor::Accent);
  canvas_.drawLine(0, 26, w, 26, UiColor::Muted);
  if (s.page == WifiUiPage::Password) {
    std::array<char, 96> line{};
    std::snprintf(line.data(), line.size(), "%s: %s",
                  locale_ == Locale::Persian ? "رمز" : "Password", s.password_mask.data());
    const char* pass = prepareText(line.data(), shaped, visual);
    canvas_.drawText(kMargin, 29, w-2*kMargin, 18, pass, align, UiColor::Text);
    constexpr int top = 62, ch = 16, gap = 1;
    const int cw = (w-2*kMargin)/8;
    for (std::size_t i=0; i<s.keyboard_keys.size(); ++i) {
      const int x=kMargin+static_cast<int>(i%8)*cw;
      const int y=top+static_cast<int>(i/8)*(ch+gap);
      const bool selected=i==s.keyboard_selected;
      if(selected) canvas_.fillRect(x,y,cw-1,ch,UiColor::Selected);
      const char* label=prepareText(s.keyboard_keys[i]?s.keyboard_keys[i]:"",shaped,visual);
      canvas_.drawText(x,y,cw-1,ch,label,UiTextAlign::Center,
                       selected?UiColor::Background:UiColor::Text);
    }
    const int ay=132, half=(w-3*kMargin)/2;
    const bool ok=s.keyboard_selected==32, no=s.keyboard_selected==33;
    canvas_.fillRect(kMargin,ay,half,15,ok?UiColor::Selected:UiColor::Surface);
    canvas_.fillRect(2*kMargin+half,ay,half,15,no?UiColor::Selected:UiColor::Surface);
    const char* yes=prepareText(locale_==Locale::Persian?"تأیید":"OK",shaped,visual);
    canvas_.drawText(kMargin,ay,half,15,yes,UiTextAlign::Center,ok?UiColor::Background:UiColor::Text);
    const char* cancel=prepareText(locale_==Locale::Persian?"لغو":"Cancel",shaped,visual);
    canvas_.drawText(2*kMargin+half,ay,half,15,cancel,UiTextAlign::Center,no?UiColor::Background:UiColor::Text);
  } else if (s.page == WifiUiPage::Networks) {
    for (std::size_t row=0; row<s.network_count; ++row) {
      const std::size_t absolute=s.first_network+row;
      const int y=30+static_cast<int>(row)*20;
      const bool selected=absolute==s.selected;
      if(selected) canvas_.fillRect(3,y,w-6,19,UiColor::Selected);
      const char* text=prepareText(s.networks[row].data(),shaped,visual);
      canvas_.drawText(kMargin+2,y,w-2*(kMargin+2),19,text,align,selected?UiColor::Background:UiColor::Text);
    }
  } else if (s.page == WifiUiPage::Status) {
    const char* state=s.state==WifiState::Connected?"Connected":
      s.state==WifiState::Connecting?"Connecting":
      s.state==WifiState::Error?"Connection error":"Disconnected";
    if(locale_==Locale::Persian)
      state=s.state==WifiState::Connected?"متصل":
        s.state==WifiState::Connecting?"در حال اتصال":
        s.state==WifiState::Error?"خطای اتصال":"قطع";
    const char* st=prepareText(state,shaped,visual);
    canvas_.drawText(kMargin,39,w-2*kMargin,22,st,align,UiColor::Text);
    if(s.selected_ssid[0]) {
      std::array<char,128> network{};
      std::snprintf(network.data(),network.size(),"%s: %s",locale_==Locale::Persian?"شبکه":"Network",s.selected_ssid.data());
      const char* net=prepareText(network.data(),shaped,visual);
      canvas_.drawText(kMargin,66,w-2*kMargin,21,net,align,UiColor::Text);
    }
    if(s.ip_address[0]) {
      std::array<char,64> ip{};
      std::snprintf(ip.data(),ip.size(),"IP: %s",s.ip_address.data());
      const char* ip_text=prepareText(ip.data(),shaped,visual);
      canvas_.drawText(kMargin,92,w-2*kMargin,21,ip_text,align,UiColor::Accent);
    }
  }
  const int fy=h-19;
  canvas_.drawLine(0,fy,w,fy,UiColor::Muted);
  const char* footer=prepareText(s.status.data(),shaped,visual);
  canvas_.drawText(kMargin,fy+1,w-2*kMargin,17,footer,align,UiColor::Muted);
}

}  // namespace amir::boot_hub
