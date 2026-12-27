#include "encoder_decoder.hpp"

namespace amir::boot_hub {
namespace {
constexpr std::int8_t kQuadratureDelta[16] = {
    0, -1, 1, 0, 1, 0, 0, -1,
    -1, 0, 0, 1, 0, 1, -1, 0,
};
constexpr std::uint64_t kButtonDebounceUs = 25000;
constexpr std::uint64_t kLongPressUs = 700000;
}  // namespace

void EncoderDecoder::reset(bool a, bool b, bool pressed, std::uint64_t now_us) {
  previous_ab_ = static_cast<std::uint8_t>((a ? 2 : 0) | (b ? 1 : 0));
  quadrature_steps_ = 0;
  stable_pressed_ = pressed;
  candidate_pressed_ = pressed;
  candidate_since_us_ = now_us;
  press_active_ = pressed;
  press_started_us_ = pressed ? now_us : 0;
}

int EncoderDecoder::updateQuadrature(bool a, bool b) {
  const std::uint8_t current = static_cast<std::uint8_t>((a ? 2 : 0) | (b ? 1 : 0));
  const std::uint8_t transition = static_cast<std::uint8_t>((previous_ab_ << 2) | current);
  quadrature_steps_ += kQuadratureDelta[transition];
  previous_ab_ = current;
  if (quadrature_steps_ >= 4 || quadrature_steps_ <= -4) {
    const int detents = quadrature_steps_ / 4;
    quadrature_steps_ %= 4;
    return detents;
  }
  return 0;
}

void EncoderDecoder::updateButton(bool raw_pressed, std::uint64_t now_us,
                                  bool& short_press, bool& long_press) {
  short_press = false;
  long_press = false;
  if (raw_pressed != candidate_pressed_) {
    candidate_pressed_ = raw_pressed;
    candidate_since_us_ = now_us;
  }
  if (candidate_pressed_ == stable_pressed_ ||
      now_us - candidate_since_us_ < kButtonDebounceUs) return;

  stable_pressed_ = candidate_pressed_;
  if (stable_pressed_) {
    press_active_ = true;
    press_started_us_ = now_us;
  } else if (press_active_) {
    const std::uint64_t held_us = now_us - press_started_us_;
    long_press = held_us >= kLongPressUs;
    short_press = !long_press;
    press_active_ = false;
    press_started_us_ = 0;
  }
}

}  // namespace amir::boot_hub
