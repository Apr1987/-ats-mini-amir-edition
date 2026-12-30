#include "display_id_reader.hpp"

#include "board_profile.hpp"
#include "display_panel.hpp"
#include "display_bus_codec.hpp"

#include <array>
#include <cstdint>

#include "driver/gpio.h"
#include "esp_rom_sys.h"

namespace amir::boot_hub {
namespace {
constexpr std::uint8_t kReadDisplayIdCommand = 0x04;
constexpr std::uint32_t kResetLowUs = 8;
constexpr std::uint32_t kResetSettleUs = 64'000;
constexpr std::uint32_t kReadSetupUs = 1;

bool setDataDirection(gpio_mode_t mode) {
  for (const int pin : board::lcd_data_pins) {
    if (gpio_set_direction(static_cast<gpio_num_t>(pin), mode) != ESP_OK) {
      return false;
    }
  }
  return true;
}

bool writeBusByte(std::uint8_t value) {
  // lcd_data_pins[0..7] map directly to D0..D7, not MSB..LSB.
  for (std::size_t bit = 0; bit < board::lcd_data_pins.size(); ++bit) {
    if (gpio_set_level(
            static_cast<gpio_num_t>(board::lcd_data_pins[bit]),
            parallelDataPinLevel(value, static_cast<unsigned>(bit))) != ESP_OK) {
      return false;
    }
  }
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_wr), 0) != ESP_OK) {
    return false;
  }
  esp_rom_delay_us(1);
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_wr), 1) != ESP_OK) {
    return false;
  }
  esp_rom_delay_us(1);
  return true;
}

bool pulseReadAndSample(std::uint8_t& value) {
  // Sample D0..D7 while RD is low; the index is the bit position.
  esp_rom_delay_us(kReadSetupUs);
  std::uint8_t levels = 0;
  for (std::size_t bit = 0; bit < board::lcd_data_pins.size(); ++bit) {
    const int level = gpio_get_level(static_cast<gpio_num_t>(board::lcd_data_pins[bit]));
    if (level < 0) return false;
    levels = static_cast<std::uint8_t>(
        levels | (static_cast<std::uint8_t>(level ? 1U : 0U) << bit));
  }
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 1) != ESP_OK) {
    return false;
  }
  esp_rom_delay_us(1);
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 0) != ESP_OK) {
    return false;
  }
  value = parallelDataPinsToByte(levels);
  return true;
}
}  // namespace

DisplayProbeResult probeDisplayId() {
  std::uint64_t output_mask = 0;
  for (const int pin : board::lcd_data_pins) {
    output_mask |= (std::uint64_t{1} << pin);
  }
  constexpr std::array<int, 6> control_pins = {
      board::lcd_wr, board::lcd_rd, board::lcd_rs,
      board::lcd_cs, board::lcd_reset, board::lcd_backlight};
  for (const int pin : control_pins) {
    output_mask |= (std::uint64_t{1} << pin);
  }

  gpio_config_t config{};
  config.pin_bit_mask = output_mask;
  config.mode = GPIO_MODE_OUTPUT;
  config.pull_up_en = GPIO_PULLUP_DISABLE;
  config.pull_down_en = GPIO_PULLDOWN_DISABLE;
  config.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&config) != ESP_OK) {
    return {DisplayProbeStatus::GpioConfigurationFailed, 0};
  }

  // Keep the panel deselected and backlight dark while preparing the bus.
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_cs), 1) != ESP_OK ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_wr), 1) != ESP_OK ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 1) != ESP_OK ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_rs), 1) != ESP_OK ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_backlight), 0) != ESP_OK ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_reset), 0) != ESP_OK) {
    return {DisplayProbeStatus::GpioWriteFailed, 0};
  }
  esp_rom_delay_us(kResetLowUs);
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_reset), 1) != ESP_OK) {
    return {DisplayProbeStatus::GpioWriteFailed, 0};
  }
  esp_rom_delay_us(kResetSettleUs);

  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_cs), 0) != ESP_OK ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_rs), 0) != ESP_OK ||
      !writeBusByte(kReadDisplayIdCommand) ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_rs), 1) != ESP_OK ||
      !setDataDirection(GPIO_MODE_INPUT) ||
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 0) != ESP_OK) {
    gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 1);
    gpio_set_level(static_cast<gpio_num_t>(board::lcd_cs), 1);
    setDataDirection(GPIO_MODE_OUTPUT);
    return {DisplayProbeStatus::GpioDirectionFailed, 0};
  }

  // RDDID requires one dummy byte followed by three ID bytes on this bus.
  std::uint8_t ignored_dummy = 0;
  std::uint8_t first = 0;
  std::uint8_t second = 0;
  std::uint8_t third = 0;
  const bool read_ok = pulseReadAndSample(ignored_dummy) &&
                       pulseReadAndSample(first) &&
                       pulseReadAndSample(second) &&
                       pulseReadAndSample(third);

  const bool cleanup_ok =
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 1) == ESP_OK &&
      gpio_set_level(static_cast<gpio_num_t>(board::lcd_cs), 1) == ESP_OK &&
      setDataDirection(GPIO_MODE_OUTPUT);

  if (!read_ok || !cleanup_ok) {
    return {DisplayProbeStatus::GpioDirectionFailed, 0};
  }

  return {DisplayProbeStatus::Ok, composeDisplayId(first, second, third)};
}

}  // namespace amir::boot_hub
