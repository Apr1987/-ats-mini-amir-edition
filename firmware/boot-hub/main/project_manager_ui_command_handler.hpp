#pragma once

#include "project_manager.hpp"
#include "ui_runtime.hpp"

namespace amir::boot_hub {

// Synchronizes domain snapshots into the UI and routes user commands to the
// application facade. Launch remains disabled until authoritative availability
// validation is supplied by the platform composition root.
class ProjectManagerUiCommandHandler final : public IUiCommandHandler {
 public:
  ProjectManagerUiCommandHandler(ProjectManager& manager,
                                 UiController& controller,
                                 BoardVariant board) noexcept
      : manager_(manager), controller_(controller), board_(board) {}

  bool refreshView();
  void initialize() override { refreshView(); }
  void handle(const UiCommand& command) override;

 private:
  ProjectManager& manager_;
  UiController& controller_;
  BoardVariant board_;
};

}  // namespace amir::boot_hub
