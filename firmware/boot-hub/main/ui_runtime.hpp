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

// Receives one UI command synchronously on the existing app task. Implementations
// must be bounded and non-blocking; long operations belong in a separate service
// state machine, not in the encoder/render loop.
class IUiCommandHandler {
 public:
  virtual ~IUiCommandHandler() = default;
  // Called once by UiRuntime before the first input/render cycle. Implementations
  // must only load bounded local state; network refresh belongs in a service task.
  virtual void initialize() {}
  virtual void poll() {}
  virtual void tick(std::uint32_t) {}
  virtual void activity() {}
  virtual void handle(const UiCommand& command) = 0;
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
            WifiUiController* wifi_ui = nullptr, WifiService* wifi_service = nullptr,
            IUiCommandHandler* command_handler = nullptr);
  void step(std::uint32_t elapsed_ms);

 private:
  UiController& controller_;
  IEncoderInput& input_;
  IUiDisplay& display_;
  WifiUiController* wifi_ui_ = nullptr;
  WifiService* wifi_service_ = nullptr;
  IUiCommandHandler* command_handler_ = nullptr;
  bool wifi_active_ = false;
  bool command_handler_initialized_ = false;
};

}  // namespace amir::boot_hub
