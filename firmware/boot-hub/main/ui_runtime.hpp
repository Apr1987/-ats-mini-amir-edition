#pragma once

#include <cstdint>

#include "ui_controller.hpp"
#include "wifi_ui_controller.hpp"

namespace amir::boot_hub {

struct EncoderEvent {
  int detents = 0;
  bool short_press = false;
  bool long_press = false;
};

class IEncoderInput {
 public:
  virtual ~IEncoderInput() = default;
  // Returns true when a complete input event is available.
  virtual bool poll(EncoderEvent& event) = 0;
};

class IUiDisplay {
 public:
  virtual ~IUiDisplay() = default;
  // The renderer owns all hardware-specific drawing and text shaping.
  virtual void present(const UiSnapshot& snapshot) = 0;
  virtual void presentWifi(const WifiUiSnapshot&) {}
};

class UiRuntime {
 public:
  UiRuntime(UiController& controller, IEncoderInput& input, IUiDisplay& display,
            WifiUiController* wifi_ui = nullptr, WifiService* wifi_service = nullptr);
  void step(std::uint32_t elapsed_ms);

 private:
  UiController& controller_;
  IEncoderInput& input_;
  IUiDisplay& display_;
  WifiUiController* wifi_ui_ = nullptr;
  WifiService* wifi_service_ = nullptr;
  bool wifi_active_ = false;
};

}  // namespace amir::boot_hub
