#pragma once

#include <cstdint>

#include "ui_controller.hpp"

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
};

class UiRuntime {
 public:
  UiRuntime(UiController& controller, IEncoderInput& input, IUiDisplay& display);
  void step(std::uint32_t elapsed_ms);

 private:
  UiController& controller_;
  IEncoderInput& input_;
  IUiDisplay& display_;
  UiSnapshot snapshot_;
};

}  // namespace amir::boot_hub
