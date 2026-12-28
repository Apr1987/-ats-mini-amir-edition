#pragma once

#include "project_manager.hpp"
#include "ui_runtime.hpp"

namespace amir::boot_hub {

// UI-to-application adapter. It reports the service result back to the UI;
// it never treats a queued command as a completed operation.
class ProjectManagerUiCommandHandler final : public IUiCommandHandler {
 public:
  ProjectManagerUiCommandHandler(ProjectManager& manager,
                                 UiController& controller) noexcept
      : manager_(manager), controller_(controller) {}

  void handle(const UiCommand& command) override;

 private:
  ProjectManager& manager_;
  UiController& controller_;
};

}  // namespace amir::boot_hub
