#include "esp_idf_encoder_input.hpp"

#include "esp_timer.h"

namespace amir::boot_hub {

EspIdfEncoderInput::EspIdfEncoderInput(gpio_num_t pin_a, gpio_num_t pin_b,
                                       gpio_num_t button)
    : pin_a_(pin_a), pin_b_(pin_b), button_(button) {}

bool EspIdfEncoderInput::initialize() {
  const std::uint64_t pins = (1ULL << pin_a_) | (1ULL << pin_b_) |
                             (1ULL << button_);
  gpio_config_t config{};
  config.pin_bit_mask = pins;
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = GPIO_PULLUP_ENABLE;
  config.pull_down_en = GPIO_PULLDOWN_DISABLE;
  config.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&config) != ESP_OK) return false;

  const std::int64_t now = esp_timer_get_time();
  decoder_.reset(gpio_get_level(pin_a_) != 0, gpio_get_level(pin_b_) != 0,
                 gpio_get_level(button_) == 0, static_cast<std::uint64_t>(now));
  initialized_ = true;
  return true;
}

bool EspIdfEncoderInput::poll(EncoderEvent& event) {
  event = {};
  if (!initialized_) return false;

  event.detents = decoder_.updateQuadrature(gpio_get_level(pin_a_) != 0,
                                             gpio_get_level(pin_b_) != 0);
  bool short_press = false;
  bool long_press = false;
  decoder_.updateButton(gpio_get_level(button_) == 0,
                        static_cast<std::uint64_t>(esp_timer_get_time()),
                        short_press, long_press);
  event.short_press = short_press;
  event.long_press = long_press;
  return event.detents != 0 || event.short_press || event.long_press;
}

}  // namespace amir::boot_hub
