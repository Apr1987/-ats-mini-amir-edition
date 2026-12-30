#pragma once

#include "boot_record.hpp"

#include <cstdint>
#include <string_view>

namespace amir::boot_hub {

class IProjectAvailability {
 public:
  virtual ~IProjectAvailability() = default;
  // Must include registry presence, board compatibility and executable-image
  // metadata validation. It must not merely check that a label exists.
  virtual bool isLaunchable(std::string_view project_id) const = 0;
};

enum class BootTarget : std::uint8_t { Manager, Project };
enum class BootDecisionReason : std::uint8_t {
  NoLaunchRequest,
  PreviousRunUnreconciled,
  LaunchReady,
  ProjectNotLaunchable,
  ProjectMarkedUnhealthy
};
enum class BootResetReason : std::uint8_t {
  PowerOn,
  External,
  Software,
  Watchdog,
  Panic,
  Unknown
};
enum class BootPolicyStatus : std::uint8_t {
  Ok,
  InvalidProjectId,
  ProjectNotLaunchable,
  ProjectUnhealthy,
  Busy
};

struct BootDecision {
  BootTarget target = BootTarget::Manager;
  BootDecisionReason reason = BootDecisionReason::NoLaunchRequest;
};

class BootPolicy final {
 public:
  // Produces a proposed state transition only. The caller must increment the
  // sequence, persist it through BootControlStore, and only then hand off.
  static BootDecision decide(const BootRecord& current,
                             const IProjectAvailability& projects,
                             BootRecord& next);

  static BootPolicyStatus requestLaunch(BootRecord& record,
                                        std::string_view project_id,
                                        const IProjectAvailability& projects,
                                        bool allow_unhealthy = false);

  static bool reconcilePreviousRun(BootRecord& record,
                                   BootResetReason reset_reason,
                                   bool cooperative_boot_ok = false,
                                   std::uint32_t fault_threshold = 2);

  static bool setPreferred(BootRecord& record, std::string_view project_id,
                           const IProjectAvailability& projects);

 private:
  static bool validProjectId(std::string_view project_id) noexcept;
  static bool isFaultReset(BootResetReason reason) noexcept;
};

}  // namespace amir::boot_hub
