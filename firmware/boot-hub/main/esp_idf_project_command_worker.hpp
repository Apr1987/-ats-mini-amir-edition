#pragma once

#include "project_manager.hpp"
#include "project_manager_ui_command_handler.hpp"
#include "boot_record_storage.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <atomic>

namespace amir::boot_hub {

// Runs potentially blocking project operations off the encoder/render task.
// All UI mutations are returned to UiRuntime::poll() on the UI task.
class EspIdfProjectCommandWorker final : public IUiCommandHandler {
 public:
  EspIdfProjectCommandWorker(ProjectManager& manager,
                             ProjectManagerUiCommandHandler& ui_handler,
                             UiController& controller) noexcept
      : manager_(manager), ui_handler_(ui_handler), controller_(controller) {}

  void initialize() override;
  void handle(const UiCommand& command) override;
  void poll() override;

 private:
  struct QueuedCommand {
    CommandKind kind;
    char project_id[kProjectIdCapacity];
  };
  struct CompletedCommand {
    OperationCode code;
    char message[160];
  };

  static void taskEntry(void* context);
  void run();
  OperationResult execute(const QueuedCommand& command);

  ProjectManager& manager_;
  ProjectManagerUiCommandHandler& ui_handler_;
  UiController& controller_;
  QueueHandle_t commands_ = nullptr;
  QueueHandle_t completions_ = nullptr;
  TaskHandle_t task_ = nullptr;
  std::atomic<bool> in_flight_{false};
  bool ready_ = false;
};

}  // namespace amir::boot_hub
