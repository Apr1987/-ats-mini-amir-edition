#include "boot_policy.hpp"

#include <limits>

namespace amir::boot_hub {

bool BootPolicy::validProjectId(std::string_view id) noexcept {
  if (id.size() < 2U || id.size() >= kProjectIdCapacity || id.back() == '-') return false;
  for (std::size_t i = 0; i < id.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(id[i]);
    const bool alpha = c >= 'a' && c <= 'z';
    const bool digit = c >= '0' && c <= '9';
    if (!alpha && !digit && !(c == '-' && i != 0U)) return false;
  }
  return true;
}

bool BootPolicy::isFaultReset(BootResetReason reason) noexcept {
  return reason == BootResetReason::Watchdog || reason == BootResetReason::Panic;
}

BootDecision BootPolicy::decide(const BootRecord& current,
                                const IProjectAvailability& projects,
                                BootRecord& next) {
  next = current;
  if (current.phase == BootPhase::Running ||
      current.phase == BootPhase::ReturnManager ||
      !current.running_project_id.empty()) {
    return {BootTarget::Manager, BootDecisionReason::PreviousRunUnreconciled};
  }
  if (current.phase != BootPhase::Requested) {
    return {BootTarget::Manager, BootDecisionReason::NoLaunchRequest};
  }

  const auto& requested = current.launch_request_project_id;
  if (!validProjectId(requested) ||
      current.launch_slot != kBootLaunchSlotPrimary) {
    return {BootTarget::Manager, BootDecisionReason::ProjectNotLaunchable};
  }
  if (!projects.isLaunchable(requested)) {
    next.launch_request_project_id.clear();
    next.phase = BootPhase::Idle;
    next.launch_slot = kBootLaunchSlotEmpty;
    return {BootTarget::Manager, BootDecisionReason::ProjectNotLaunchable};
  }
  if (requested == current.unhealthy_project_id) {
    next.launch_request_project_id.clear();
    next.phase = BootPhase::Idle;
    next.launch_slot = kBootLaunchSlotEmpty;
    return {BootTarget::Manager, BootDecisionReason::ProjectMarkedUnhealthy};
  }

  // Keep REQUESTED durable. The bootloader hook consumes it only after the
  // OTA metadata transaction is complete and the launch is actually committed.
  return {BootTarget::Project, BootDecisionReason::LaunchReady};
}

BootPolicyStatus BootPolicy::requestLaunch(
    BootRecord& record, std::string_view project_id,
    const IProjectAvailability& projects, bool allow_unhealthy) {
  if (!validProjectId(project_id)) return BootPolicyStatus::InvalidProjectId;
  if (!projects.isLaunchable(project_id)) return BootPolicyStatus::ProjectNotLaunchable;
  if (record.phase == BootPhase::Running ||
      record.phase == BootPhase::ReturnManager ||
      !record.running_project_id.empty())
    return BootPolicyStatus::Busy;
  if (!allow_unhealthy && project_id == record.unhealthy_project_id)
    return BootPolicyStatus::ProjectUnhealthy;

  if (record.fault_project_id != project_id) record.consecutive_fault_count = 0;
  record.fault_project_id.assign(project_id.data(), project_id.size());
  record.launch_request_project_id.assign(project_id.data(), project_id.size());
  record.running_project_id.clear();
  record.phase = BootPhase::Requested;
  record.launch_slot = kBootLaunchSlotPrimary;
  if (allow_unhealthy && project_id == record.unhealthy_project_id)
    record.unhealthy_project_id.clear();
  return BootPolicyStatus::Ok;
}

bool BootPolicy::reconcilePreviousRun(BootRecord& record,
                                      BootResetReason reset_reason,
                                      bool cooperative_boot_ok,
                                      std::uint32_t fault_threshold) {
  if (fault_threshold == 0) return false;
  if (record.running_project_id.empty()) {
    return record.phase == BootPhase::Idle ||
           record.phase == BootPhase::Requested;
  }

  const std::string running = record.running_project_id;
  if (cooperative_boot_ok || record.phase == BootPhase::ReturnManager) {
    record.last_known_good_project_id = running;
    record.running_project_id.clear();
    record.launch_request_project_id.clear();
    record.phase = BootPhase::Idle;
    record.launch_slot = kBootLaunchSlotEmpty;

    // A clean run clears only that project's fault streak. Another project's
    // crash history must survive unrelated successful boots.
    if (record.fault_project_id == running) {
      record.consecutive_fault_count = 0;
      record.fault_project_id.clear();
    }
    if (record.unhealthy_project_id == running) record.unhealthy_project_id.clear();
    return true;
  }

  if (isFaultReset(reset_reason)) {
    if (record.fault_project_id != running) {
      record.fault_project_id = running;
      record.consecutive_fault_count = 0;
    }
    if (record.consecutive_fault_count != std::numeric_limits<std::uint32_t>::max())
      ++record.consecutive_fault_count;
    if (record.consecutive_fault_count >= fault_threshold)
      record.unhealthy_project_id = running;
  }

  record.running_project_id.clear();
  record.launch_request_project_id.clear();
  record.phase = BootPhase::Idle;
  record.launch_slot = kBootLaunchSlotEmpty;
  return true;
}

bool BootPolicy::setPreferred(BootRecord& record, std::string_view project_id,
                              const IProjectAvailability& projects) {
  if (!project_id.empty() &&
      (!validProjectId(project_id) || !projects.isLaunchable(project_id))) return false;
  if (project_id.empty()) record.preferred_project_id.clear();
  else record.preferred_project_id.assign(project_id.data(), project_id.size());
  return true;
}

}  // namespace amir::boot_hub
