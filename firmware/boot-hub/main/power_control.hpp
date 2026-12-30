#pragma once

#include <cstdint>

namespace amir::boot_hub {

enum class PowerAction : std::uint8_t {
  Restart,
  LowPowerShutdown,
  ReturnToBootHub,
  EmergencyRestart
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
