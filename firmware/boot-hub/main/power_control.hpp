#pragma once

#include <cstdint>

namespace amir::boot_hub {

enum class PowerAction : std::uint8_t {
  Restart,
  LowPowerShutdown,
  ReturnToBootHub,
  EmergencyRestart
};

// Deterministic, allocation-free idle timer. A UI event resets elapsed time.
class PowerIdleTimer {
 public:
  bool configure(std::uint32_t seconds) noexcept;
  void notifyActivity() noexcept { elapsed_ms_ = 0; }
  bool tick(std::uint32_t elapsed_ms) noexcept;
  bool enabled() const noexcept { return timeout_ms_ != 0; }
  std::uint32_t timeoutMs() const noexcept { return timeout_ms_; }

 private:
  std::uint32_t timeout_ms_ = 0;
  std::uint32_t elapsed_ms_ = 0;
};

// Hardware boundary for restart, deep sleep and the optional idle timer.
class IPowerControl {
 public:
  virtual ~IPowerControl() = default;
  virtual bool execute(PowerAction action) = 0;
  virtual bool configureAutoShutdown(std::uint32_t seconds) = 0;
  virtual void notifyActivity() = 0;
  virtual void tick(std::uint32_t elapsed_ms) = 0;
};

}  // namespace amir::boot_hub
