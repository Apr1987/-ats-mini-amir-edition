#pragma once

#include <cstdint>

namespace amir::boot_hub {

class EncoderDecoder {
 public:
  void reset(bool a, bool b, bool pressed, std::uint64_t now_us);
  int updateQuadrature(bool a, bool b);
  void updateButton(bool raw_pressed, std::uint64_t now_us,
                    bool& short_press, bool& long_press);

 private:
  std::uint8_t previous_ab_ = 0;
  int quadrature_steps_ = 0;
  bool stable_pressed_ = false;
  bool candidate_pressed_ = false;
  bool press_active_ = false;
  std::uint64_t candidate_since_us_ = 0;
  std::uint64_t press_started_us_ = 0;
};

}  // namespace amir::boot_hub
