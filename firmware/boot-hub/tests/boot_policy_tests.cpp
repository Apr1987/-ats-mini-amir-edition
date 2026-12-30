#include "boot_policy.hpp"

#include <cassert>
#include <iostream>
#include <string_view>

using namespace amir::boot_hub;

class Projects final : public IProjectAvailability {
 public:
  bool isLaunchable(std::string_view id) const override {
    return id == "radio-a" || id == "radio-b";
  }
};

int main() {
  Projects projects;
  BootRecord current;
  BootRecord next;

  auto decision = BootPolicy::decide(current, projects, next);
  assert(decision.target == BootTarget::Manager);
  assert(decision.reason == BootDecisionReason::NoLaunchRequest);

  assert(BootPolicy::requestLaunch(current, "radio-a", projects) == BootPolicyStatus::Ok);
  assert(current.phase == BootPhase::Requested);
  assert(current.launch_slot == kBootLaunchSlotPrimary);
  decision = BootPolicy::decide(current, projects, next);
  assert(decision.target == BootTarget::Project);
  assert(next.phase == BootPhase::Requested);
  assert(next.launch_request_project_id == "radio-a");
  assert(next.running_project_id.empty());

  // A REQUESTED record with a malformed project ID must fail closed and
  // remain intact for manager-side diagnosis/recovery.
  BootRecord malformed_id;
  malformed_id.phase = BootPhase::Requested;
  malformed_id.launch_slot = kBootLaunchSlotPrimary;
  malformed_id.launch_request_project_id = "bad/id";
  decision = BootPolicy::decide(malformed_id, projects, next);
  assert(decision.target == BootTarget::Manager);
  assert(decision.reason == BootDecisionReason::ProjectNotLaunchable);
  assert(next.phase == BootPhase::Requested);
  assert(next.launch_request_project_id == "bad/id");

  // A valid project ID cannot override an invalid launch-slot selection.
  BootRecord wrong_slot;
  wrong_slot.phase = BootPhase::Requested;
  wrong_slot.launch_slot = kBootLaunchSlotEmpty;
  wrong_slot.launch_request_project_id = "radio-a";
  decision = BootPolicy::decide(wrong_slot, projects, next);
  assert(decision.target == BootTarget::Manager);
  assert(decision.reason == BootDecisionReason::ProjectNotLaunchable);
  assert(next.phase == BootPhase::Requested);
  assert(next.launch_slot == kBootLaunchSlotEmpty);
  assert(next.launch_request_project_id == "radio-a");

  BootRecord blocked;
  blocked.phase = BootPhase::Running;
  blocked.launch_slot = kBootLaunchSlotPrimary;
  blocked.running_project_id = "radio-b";
  decision = BootPolicy::decide(blocked, projects, next);
  assert(decision.target == BootTarget::Manager);
  assert(decision.reason == BootDecisionReason::PreviousRunUnreconciled);

  assert(BootPolicy::reconcilePreviousRun(blocked, BootResetReason::PowerOn));
  assert(blocked.phase == BootPhase::Idle);
  assert(blocked.launch_slot == kBootLaunchSlotEmpty);
  assert(BootPolicy::requestLaunch(blocked, "radio-a", projects) == BootPolicyStatus::Ok);
  decision = BootPolicy::decide(blocked, projects, next);
  assert(decision.target == BootTarget::Project);
  assert(next.phase == BootPhase::Requested);

  current = BootRecord{};
  assert(BootPolicy::requestLaunch(current, "missing", projects) ==
         BootPolicyStatus::ProjectNotLaunchable);
  assert(BootPolicy::requestLaunch(current, "bad/id", projects) ==
         BootPolicyStatus::InvalidProjectId);

  current.unhealthy_project_id = "radio-a";
  assert(BootPolicy::requestLaunch(current, "radio-a", projects) ==
         BootPolicyStatus::ProjectUnhealthy);
  assert(BootPolicy::requestLaunch(current, "radio-a", projects, true) ==
         BootPolicyStatus::Ok);
  assert(current.unhealthy_project_id.empty());
  current.unhealthy_project_id = "radio-a";
  decision = BootPolicy::decide(current, projects, next);
  assert(decision.reason == BootDecisionReason::ProjectMarkedUnhealthy);
  assert(next.phase == BootPhase::Idle);
  assert(next.launch_slot == kBootLaunchSlotEmpty);
  assert(next.launch_request_project_id.empty());

  current = BootRecord{};
  current.phase = BootPhase::Running;
  current.launch_slot = kBootLaunchSlotPrimary;
  current.running_project_id = "radio-a";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Watchdog, false, 2));
  assert(current.running_project_id.empty());
  assert(current.phase == BootPhase::Idle);
  assert(current.consecutive_fault_count == 1);
  assert(current.unhealthy_project_id.empty());
  current.phase = BootPhase::Running;
  current.launch_slot = kBootLaunchSlotPrimary;
  current.running_project_id = "radio-a";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Panic, false, 2));
  assert(current.consecutive_fault_count == 2);
  assert(current.unhealthy_project_id == "radio-a");

  current.phase = BootPhase::Running;
  current.launch_slot = kBootLaunchSlotPrimary;
  current.running_project_id = "radio-b";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Watchdog, false, 2));
  assert(current.consecutive_fault_count == 1);
  assert(current.fault_project_id == "radio-b");
  assert(current.unhealthy_project_id == "radio-a");

  current.phase = BootPhase::Running;
  current.launch_slot = kBootLaunchSlotPrimary;
  current.running_project_id = "radio-b";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::PowerOn, false, 1));
  assert(current.running_project_id.empty());
  assert(current.consecutive_fault_count == 1);
  assert(current.unhealthy_project_id == "radio-a");

  current.phase = BootPhase::ReturnManager;
  current.launch_slot = kBootLaunchSlotEmpty;
  current.running_project_id = "radio-b";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Software, false, 2));
  assert(current.last_known_good_project_id == "radio-b");
  assert(current.phase == BootPhase::Idle);
  assert(current.launch_slot == kBootLaunchSlotEmpty);
  assert(current.consecutive_fault_count == 0);
  assert(current.fault_project_id.empty());

  assert(BootPolicy::setPreferred(current, "radio-a", projects));
  assert(current.preferred_project_id == "radio-a");
  assert(!BootPolicy::setPreferred(current, "bad/id", projects));
  assert(BootPolicy::setPreferred(current, "", projects));
  assert(current.preferred_project_id.empty());
  assert(!BootPolicy::reconcilePreviousRun(current, BootResetReason::Watchdog, false, 0));

  std::cout << "BOOT HUB boot policy tests passed\n";
}
