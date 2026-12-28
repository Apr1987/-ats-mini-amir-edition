#include "display_id_reader.hpp"

#include "board_profile.hpp"
#include "display_panel.hpp"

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
  for (std::size_t bit = 0; bit < board::lcd_data_pins.size(); ++bit) {
    const int level = (value >> (7U - bit)) & 1U;
    if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_data_pins[bit]),
                       level) != ESP_OK) {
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

bool readBusBit(std::uint8_t& bit) {
  // The controller drives the data bus while RD is low. Sample before the
  // rising edge, matching the ATS Mini's upstream parallel-bus read cycle.
  esp_rom_delay_us(kReadSetupUs);
  std::uint8_t value = 0;
  for (const int pin : board::lcd_data_pins) {
    const int level = gpio_get_level(static_cast<gpio_num_t>(pin));
    if (level < 0) return false;
    value = static_cast<std::uint8_t>((value << 1U) | (level ? 1U : 0U));
  }
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 1) != ESP_OK) {
    return false;
  }
  esp_rom_delay_us(1);
  if (gpio_set_level(static_cast<gpio_num_t>(board::lcd_rd), 0) != ESP_OK) {
    return false;
  }
  bit = static_cast<std::uint8_t>(value & 1U);
  return true;
}

bool readBusByte(std::uint8_t& value) {
  value = 0;
  for (unsigned bit_index = 0; bit_index < 8; ++bit_index) {
    std::uint8_t bit = 0;
    if (!readBusBit(bit)) return false;
    value = static_cast<std::uint8_t>((value << 1U) | bit);
  }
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

  // Keep the panel and backlight inactive while configuring the bus.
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

  // Panel_LCD::readCommand() consumes one dummy bit before the three RDDID
  // bytes. Consume it explicitly, then sample the response MSB-first.
  std::uint8_t ignored_dummy = 0;
  std::uint8_t first = 0;
  std::uint8_t second = 0;
  std::uint8_t third = 0;
  const bool read_ok = readBusBit(ignored_dummy) &&
                       readBusByte(first) &&
                       readBusByte(second) &&
                       readBusByte(third);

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
