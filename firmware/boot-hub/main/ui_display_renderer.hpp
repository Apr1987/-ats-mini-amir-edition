#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "localization.hpp"
#include "ui_controller.hpp"
#include "wifi_ui_controller.hpp"

namespace amir::boot_hub {

enum class UiTextAlign : std::uint8_t { Left, Center, Right };
enum class UiColor : std::uint8_t { Background, Surface, Selected, Text, Muted, Accent };

class IUiCanvas {
 public:
  virtual ~IUiCanvas() = default;
  virtual std::uint16_t width() const = 0;
  virtual std::uint16_t height() const = 0;
  virtual void fill(UiColor color) = 0;
  virtual void fillRect(int x, int y, int width, int height, UiColor color) = 0;
  virtual void drawLine(int x1, int y1, int x2, int y2, UiColor color) = 0;
  virtual void drawText(int x, int y, int width, int height,
                        const char* utf8, UiTextAlign align, UiColor color) = 0;
};

class UiDisplayRenderer {
 public:
  explicit UiDisplayRenderer(IUiCanvas& canvas, Locale locale = Locale::English);
  void setLocale(Locale locale);
  Locale locale() const { return locale_; }
  void render(const UiSnapshot& snapshot);
  void renderWifi(const WifiUiSnapshot& snapshot);

 private:
  IUiCanvas& canvas_;
  Locale locale_;

  const char* prepareText(const char* text,
                          std::array<char, 256>& shaped,
                          std::array<char, 256>& visual) const;
  const char* titleFor(const UiSnapshot& snapshot) const;
  const char* rowFor(Page page, std::size_t index, Locale locale) const;
};

}  // namespace amir::boot_hub
