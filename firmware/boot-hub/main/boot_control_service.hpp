#pragma once

#include "boot_control_store.hpp"
#include "boot_policy.hpp"

#include <cstdint>
#include <string_view>

namespace amir::boot_hub {

// Application-facing transaction boundary. The owner must serialize calls;
// this service deliberately creates no task, lock, hardware adapter or flash
// address. Physical storage remains supplied through IBootRecordStorage.
enum class BootControlServiceStatus : std::uint8_t {
  Ok,
  StoreError,
  PolicyRejected,
  InvalidTransition
};

class BootControlService final {
 public:
  explicit BootControlService(BootControlStore& store) noexcept : store_(store) {}

  StoreStatus initialize(const BootRecord& initial);
  BootControlServiceStatus load(BootRecord& out,
                                std::uint8_t* active_slot = nullptr);
  BootControlServiceStatus requestLaunch(
      std::string_view project_id, const IProjectAvailability& projects,
      bool allow_unhealthy = false);
  BootControlServiceStatus setPreferred(
      std::string_view project_id, const IProjectAvailability& projects);
  BootControlServiceStatus reconcilePreviousRun(
      BootResetReason reset_reason, bool cooperative_boot_ok = false,
      std::uint32_t fault_threshold = 2);
  // Called by the manager after it starts when a REQUESTED handoff was not
  // consumed by the bootloader (for example, an invalid image).
  BootControlServiceStatus cancelPendingLaunch();
  // Cooperative health acknowledgement from the running project. The exact
  // project ID must match the durable RUNNING record before it can transition
  // to RETURN_MANAGER and be recorded as last-known-good by the manager.
  BootControlServiceStatus confirmProjectHealthy(std::string_view project_id);
  BootControlServiceStatus decide(
      const IProjectAvailability& projects, BootDecision& decision);

 private:
  static bool sameState(const BootRecord& a, const BootRecord& b) noexcept;
  BootControlServiceStatus persistTransition(const BootRecord& current,
                                             BootRecord& next);

  BootControlStore& store_;
};

}  // namespace amir::boot_hub
