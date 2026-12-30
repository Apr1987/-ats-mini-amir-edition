#pragma once

#include "ui_display_renderer.hpp"
#include "ui_runtime.hpp"

namespace amir::boot_hub {

// Adapts the platform-neutral renderer to UiRuntime's display contract.
// A hardware-specific IUiCanvas implementation can be supplied without
// changing the UI controller, runtime, or renderer.
class RenderedUiDisplay final : public IUiDisplay {
 public:
  explicit RenderedUiDisplay(IUiCanvas& canvas,
                             Locale locale = Locale::English);
  void present(const UiSnapshot& snapshot) override;
  void presentWifi(const WifiUiSnapshot& snapshot) override;
  void setLocale(Locale locale);
  Locale locale() const;

 private:
  UiDisplayRenderer renderer_;
};

}  // namespace amir::boot_hub
