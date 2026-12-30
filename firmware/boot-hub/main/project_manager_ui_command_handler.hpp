#pragma once

#include "project_manager.hpp"
#include "ui_runtime.hpp"
#include "power_control.hpp"

namespace amir::boot_hub {

// Synchronizes domain snapshots into the UI and routes user commands to the
// application facade. Launch eligibility is always derived from the same
// authoritative availability policy used by BootControlService.
class ProjectManagerUiCommandHandler final : public IUiCommandHandler {
 public:
  ProjectManagerUiCommandHandler(ProjectManager& manager,
                                 UiController& controller,
                                 BoardVariant board,
                                 const IProjectAvailability& availability,
                                 IPowerControl* power_control = nullptr) noexcept
      : manager_(manager), controller_(controller), board_(board),
        availability_(availability), power_control_(power_control) {}

  bool refreshView();
  void initialize() override { refreshView(); }
  void handle(const UiCommand& command) override;
  void tick(std::uint32_t elapsed_ms) override { if (power_control_) power_control_->tick(elapsed_ms); }
  void activity() override { if (power_control_) power_control_->notifyActivity(); }

 private:
  ProjectManager& manager_;
  UiController& controller_;
  BoardVariant board_;
  const IProjectAvailability& availability_;
  IPowerControl* power_control_ = nullptr;
};

}  // namespace amir::boot_hub
