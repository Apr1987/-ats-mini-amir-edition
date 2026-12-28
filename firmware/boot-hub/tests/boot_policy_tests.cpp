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
  decision = BootPolicy::decide(current, projects, next);
  assert(decision.target == BootTarget::Project);
  assert(next.running_project_id == "radio-a");
  assert(next.launch_request_project_id.empty());

  BootRecord blocked;
  blocked.running_project_id = "radio-b";
  blocked.launch_request_project_id = "radio-a";
  decision = BootPolicy::decide(blocked, projects, next);
  assert(decision.target == BootTarget::Manager);
  assert(decision.reason == BootDecisionReason::PreviousRunUnreconciled);
  assert(next.launch_request_project_id == "radio-a");

  decision = BootPolicy::decide(next, projects, current);
  assert(decision.target == BootTarget::Manager);
  assert(decision.reason == BootDecisionReason::PreviousRunUnreconciled);
  assert(BootPolicy::reconcilePreviousRun(next, BootResetReason::PowerOn));
  decision = BootPolicy::decide(next, projects, current);
  assert(decision.target == BootTarget::Project);
  assert(current.running_project_id == "radio-a");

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
  current.launch_request_project_id = "radio-a";
  assert(BootPolicy::decide(current, projects, next).reason ==
         BootDecisionReason::ProjectMarkedUnhealthy);
  assert(next.launch_request_project_id.empty());

  current = BootRecord{};
  current.running_project_id = "radio-a";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Watchdog, false, 2));
  assert(current.running_project_id.empty());
  assert(current.consecutive_fault_count == 1);
  assert(current.unhealthy_project_id.empty());
  current.running_project_id = "radio-a";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Panic, false, 2));
  assert(current.consecutive_fault_count == 2);
  assert(current.unhealthy_project_id == "radio-a");

  current.running_project_id = "radio-b";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Watchdog, false, 2));
  assert(current.consecutive_fault_count == 1);
  assert(current.fault_project_id == "radio-b");
  assert(current.unhealthy_project_id == "radio-a");

  current.running_project_id = "radio-b";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::PowerOn, false, 1));
  assert(current.running_project_id.empty());
  assert(current.consecutive_fault_count == 1);
  assert(current.unhealthy_project_id == "radio-a");

  current.running_project_id = "radio-b";
  assert(BootPolicy::reconcilePreviousRun(current, BootResetReason::Software, true, 2));
  assert(current.last_known_good_project_id == "radio-b");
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
