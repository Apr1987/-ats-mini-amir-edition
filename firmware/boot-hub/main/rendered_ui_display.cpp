#include "rendered_ui_display.hpp"

namespace amir::boot_hub {

RenderedUiDisplay::RenderedUiDisplay(IUiCanvas& canvas, Locale locale)
    : renderer_(canvas, locale) {}

void RenderedUiDisplay::present(const UiSnapshot& snapshot) {
  renderer_.render(snapshot);
}

void RenderedUiDisplay::presentWifi(const WifiUiSnapshot& snapshot) {
  renderer_.renderWifi(snapshot);
}

void RenderedUiDisplay::setLocale(Locale locale) {
  renderer_.setLocale(locale);
}

Locale RenderedUiDisplay::locale() const {
  return renderer_.locale();
}

}  // namespace amir::boot_hub
