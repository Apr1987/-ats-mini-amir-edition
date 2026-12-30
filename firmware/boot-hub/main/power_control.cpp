#include "power_control.hpp"

namespace amir::boot_hub {

bool PowerIdleTimer::configure(std::uint32_t seconds) noexcept {
  if (seconds > 86400U) return false;
  timeout_ms_ = seconds * 1000U;
  elapsed_ms_ = 0;
  return true;
}

bool PowerIdleTimer::tick(std::uint32_t elapsed_ms) noexcept {
  if (timeout_ms_ == 0) return false;
  const std::uint32_t remaining = timeout_ms_ - elapsed_ms_;
  if (elapsed_ms >= remaining) {
    timeout_ms_ = 0;
    elapsed_ms_ = 0;
    return true;
  }
  elapsed_ms_ += elapsed_ms;
  return false;
}

}  // namespace amir::boot_hub
