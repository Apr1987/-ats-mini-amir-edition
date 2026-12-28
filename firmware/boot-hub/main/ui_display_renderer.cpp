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
// UI labels and project names are bounded at the presentation boundary.
// Keeping shaping buffers fixed avoids heap allocation during every redraw.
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
    case Page::Confirm: return locale_ == Locale::Persian ? "تأیید عملیات" : "Confirm Action";
    case Page::ProjectDetail:
    case Page::CatalogDetail: return nullptr;
  }
  return nullptr;
}

const char* UiDisplayRenderer::rowFor(Page page, std::size_t i) const {
  switch (page) {
    case Page::Home: {
      static constexpr TextKey rows[] = {TextKey::InstalledProjects, TextKey::OnlineCatalog,
        TextKey::StorageManager, TextKey::Wifi, TextKey::BackupRestore, TextKey::Settings,
        TextKey::Recovery};
      return i < std::size(rows) ? key(locale_, rows[i]) : nullptr;
    }
    case Page::Wifi: {
      static constexpr TextKey rows[] = {TextKey::ScanNetworks, TextKey::SavedNetworks,
        TextKey::ConnectionStatus};
      if (i < std::size(rows)) return key(locale_, rows[i]);
      return i == 3 ? (locale_ == Locale::Persian ? "بازگشت" : "Back") : nullptr;
    }
    case Page::Storage: {
      static constexpr const char* en[] = {"App Slots", "Cache", "Reserved Space", "Back"};
      static constexpr const char* fa[] = {"اسلات برنامه‌ها", "حافظه نهان", "فضای رزروشده", "بازگشت"};
      return i < std::size(en) ? (locale_ == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::BackupRestore: {
      static constexpr const char* en[] = {"Create Backup", "Restore Backup", "Back"};
      static constexpr const char* fa[] = {"ایجاد پشتیبان", "بازیابی پشتیبان", "بازگشت"};
      return i < std::size(en) ? (locale_ == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::Settings: {
      static constexpr const char* en[] = {"Auto-start", "Display", "Language", "About"};
      static constexpr const char* fa[] = {"اجرای خودکار", "نمایشگر", "زبان", "درباره"};
      return i < std::size(en) ? (locale_ == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::Recovery: {
      static constexpr const char* en[] = {"Verify Projects", "Boot Metadata", "USB Recovery Help", "Back"};
      static constexpr const char* fa[] = {"بررسی پروژه‌ها", "فراداده بوت", "راهنمای بازیابی USB", "بازگشت"};
      return i < std::size(en) ? (locale_ == Locale::Persian ? fa[i] : en[i]) : nullptr;
    }
    case Page::Confirm: {
      static constexpr const char* en[] = {"Confirm", "Cancel"};
      static constexpr const char* fa[] = {"تأیید", "لغو"};
      return i < 2 ? (locale_ == Locale::Persian ? fa[i] : en[i]) : nullptr;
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
  const char* title = prepareText(fixed_title ? fixed_title : s.title.c_str(),
                                  shaped, visual);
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
    const char* localized = rowFor(s.page, i);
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

}  // namespace amir::boot_hub
