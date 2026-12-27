#pragma once

#include "ui_runtime.hpp"
#include "encoder_decoder.hpp"
#include "driver/gpio.h"

namespace amir::boot_hub {

class EspIdfEncoderInput final : public IEncoderInput {
 public:
  EspIdfEncoderInput(gpio_num_t pin_a, gpio_num_t pin_b, gpio_num_t button);
  bool initialize();
  bool poll(EncoderEvent& event) override;

 private:
  gpio_num_t pin_a_;
  gpio_num_t pin_b_;
  gpio_num_t button_;
  bool initialized_ = false;
  EncoderDecoder decoder_;
};

}  // namespace amir::boot_hub
