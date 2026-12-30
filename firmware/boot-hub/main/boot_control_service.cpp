#include "boot_control_service.hpp"

namespace amir::boot_hub {

StoreStatus BootControlService::initialize(const BootRecord& initial) {
  return store_.initialize(initial);
}

BootControlServiceStatus BootControlService::load(
    BootRecord& out, std::uint8_t* active_slot) {
  return store_.load(out, active_slot) == StoreStatus::Ok
             ? BootControlServiceStatus::Ok
             : BootControlServiceStatus::StoreError;
}

bool BootControlService::sameState(const BootRecord& a,
                                   const BootRecord& b) noexcept {
  return a.phase == b.phase && a.launch_slot == b.launch_slot &&
         a.preferred_project_id == b.preferred_project_id &&
         a.last_known_good_project_id == b.last_known_good_project_id &&
         a.launch_request_project_id == b.launch_request_project_id &&
         a.running_project_id == b.running_project_id &&
         a.consecutive_fault_count == b.consecutive_fault_count &&
         a.fault_project_id == b.fault_project_id &&
         a.unhealthy_project_id == b.unhealthy_project_id;
}

BootControlServiceStatus BootControlService::persistTransition(
    const BootRecord& current, BootRecord& next) {
  if (sameState(current, next)) return BootControlServiceStatus::Ok;

  // Unsigned sequence arithmetic is intentional: UINT64_MAX -> 0 is valid.
  next.sequence = current.sequence + std::uint64_t{1};
  return store_.commit(next) == StoreStatus::Ok
             ? BootControlServiceStatus::Ok
             : BootControlServiceStatus::StoreError;
}

BootControlServiceStatus BootControlService::requestLaunch(
    std::string_view project_id, const IProjectAvailability& projects,
    bool allow_unhealthy) {
  BootRecord current{};
  if (store_.load(current) != StoreStatus::Ok)
    return BootControlServiceStatus::StoreError;

  BootRecord next = current;
  if (BootPolicy::requestLaunch(next, project_id, projects, allow_unhealthy) !=
      BootPolicyStatus::Ok)
    return BootControlServiceStatus::PolicyRejected;

  return persistTransition(current, next);
}

BootControlServiceStatus BootControlService::setPreferred(
    std::string_view project_id, const IProjectAvailability& projects) {
  BootRecord current{};
  if (store_.load(current) != StoreStatus::Ok)
    return BootControlServiceStatus::StoreError;

  BootRecord next = current;
  if (!BootPolicy::setPreferred(next, project_id, projects))
    return BootControlServiceStatus::PolicyRejected;

  return persistTransition(current, next);
}

BootControlServiceStatus BootControlService::reconcilePreviousRun(
    BootResetReason reset_reason, bool cooperative_boot_ok,
    std::uint32_t fault_threshold) {
  BootRecord current{};
  if (store_.load(current) != StoreStatus::Ok)
    return BootControlServiceStatus::StoreError;

  BootRecord next = current;
  if (!BootPolicy::reconcilePreviousRun(next, reset_reason,
                                        cooperative_boot_ok, fault_threshold))
    return BootControlServiceStatus::InvalidTransition;

  return persistTransition(current, next);
}

BootControlServiceStatus BootControlService::cancelPendingLaunch() {
  BootRecord current{};
  if (store_.load(current) != StoreStatus::Ok)
    return BootControlServiceStatus::StoreError;
  if (current.phase != BootPhase::Requested ||
      current.launch_request_project_id.empty() ||
      current.launch_slot != kBootLaunchSlotPrimary)
    return BootControlServiceStatus::InvalidTransition;

  BootRecord next = current;
  next.phase = BootPhase::Idle;
  next.launch_slot = kBootLaunchSlotEmpty;
  next.launch_request_project_id.clear();
  return persistTransition(current, next);
}

BootControlServiceStatus BootControlService::confirmProjectHealthy(
    std::string_view project_id) {
  if (project_id.empty()) return BootControlServiceStatus::PolicyRejected;
  BootRecord current{};
  if (store_.load(current) != StoreStatus::Ok)
    return BootControlServiceStatus::StoreError;
  if (current.phase != BootPhase::Running ||
      current.running_project_id != project_id ||
      current.launch_slot != kBootLaunchSlotPrimary ||
      !current.launch_request_project_id.empty())
    return BootControlServiceStatus::InvalidTransition;

  BootRecord next = current;
  next.phase = BootPhase::ReturnManager;
  next.launch_slot = kBootLaunchSlotEmpty;
  return persistTransition(current, next);
}

BootControlServiceStatus BootControlService::decide(
    const IProjectAvailability& projects, BootDecision& decision) {
  BootRecord current{};
  if (store_.load(current) != StoreStatus::Ok)
    return BootControlServiceStatus::StoreError;

  BootRecord next{};
  decision = BootPolicy::decide(current, projects, next);
  return persistTransition(current, next);
}

}  // namespace amir::boot_hub
