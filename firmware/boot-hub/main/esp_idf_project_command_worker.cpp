#include "esp_idf_project_command_worker.hpp"

#include "esp_log.h"

#include <cstring>

namespace amir::boot_hub {
namespace {
constexpr char kTag[] = "BOOT_PROJECT_WORKER";
constexpr std::uint32_t kWorkerStackBytes = 6144U;
constexpr UBaseType_t kWorkerPriority = 4U;
constexpr char kUnavailable[] = "Background installer could not start.";
}

void EspIdfProjectCommandWorker::initialize() {
  ui_handler_.initialize();
  commands_ = xQueueCreate(1U, sizeof(QueuedCommand));
  completions_ = xQueueCreate(1U, sizeof(CompletedCommand));
  if (commands_ == nullptr || completions_ == nullptr) {
    if (commands_ != nullptr) vQueueDelete(commands_);
    if (completions_ != nullptr) vQueueDelete(completions_);
    commands_ = nullptr;
    completions_ = nullptr;
    controller_.reportCommandResult(
        {OperationCode::StorageUnavailable, "Could not allocate command queues."});
    return;
  }
  if (xTaskCreate(&EspIdfProjectCommandWorker::taskEntry, "boot_project_worker",
                  kWorkerStackBytes, this, kWorkerPriority, &task_) != pdPASS) {
    vQueueDelete(commands_);
    vQueueDelete(completions_);
    commands_ = nullptr;
    completions_ = nullptr;
    task_ = nullptr;
    controller_.reportCommandResult(
        {OperationCode::StorageUnavailable, "Could not create project worker task."});
    return;
  }
  ready_ = true;
}

void EspIdfProjectCommandWorker::handle(const UiCommand& command) {
  if (command.kind == CommandKind::None) return;
  // Power controls are short, non-storage operations owned by the UI handler.
  // Dispatch them directly instead of placing them on the project worker queue.
  if (command.kind == CommandKind::Restart ||
      command.kind == CommandKind::LowPowerShutdown ||
      command.kind == CommandKind::EmergencyRestart ||
      command.kind == CommandKind::SetAutoShutdown) {
    ui_handler_.handle(command);
    return;
  }
  if (!ready_ || commands_ == nullptr) {
    controller_.reportCommandResult({OperationCode::StorageUnavailable, kUnavailable});
    return;
  }
  if (command.project_id.empty() || command.project_id.size() >= kProjectIdCapacity) {
    controller_.reportCommandResult(
        {OperationCode::InvalidPackage, "Project ID is empty or exceeds the 31-character boot journal limit."});
    return;
  }
  bool expected = false;
  if (!in_flight_.compare_exchange_strong(expected, true)) {
    controller_.reportCommandResult(
        {OperationCode::Busy, "Another project operation is already running."});
    return;
  }
  QueuedCommand queued{};
  queued.kind = command.kind;
  std::memcpy(queued.project_id, command.project_id.data(), command.project_id.size());
  queued.project_id[command.project_id.size()] = '\0';
  if (xQueueSend(commands_, &queued, 0) != pdPASS) {
    in_flight_.store(false);
    controller_.reportCommandResult({OperationCode::Busy, "Project command queue is full."});
  }
}

bool EspIdfProjectCommandWorker::tryAcquireExternalOperation() noexcept {
  bool expected = false;
  return ready_ && in_flight_.compare_exchange_strong(expected, true);
}

void EspIdfProjectCommandWorker::releaseExternalOperation() noexcept {
  in_flight_.store(false);
}

void EspIdfProjectCommandWorker::poll() {
  if (!ready_ || completions_ == nullptr) return;
  CompletedCommand completed{};
  if (xQueueReceive(completions_, &completed, 0) != pdPASS) return;
  in_flight_.store(false);
  ui_handler_.refreshView();
  controller_.reportCommandResult({completed.code, completed.message});
}

void EspIdfProjectCommandWorker::taskEntry(void* context) {
  static_cast<EspIdfProjectCommandWorker*>(context)->run();
}

OperationResult EspIdfProjectCommandWorker::execute(const QueuedCommand& command) {
  const std::string_view id(command.project_id);
  switch (command.kind) {
    case CommandKind::Launch: return manager_.launch(id);
    case CommandKind::SetDefault: return manager_.setDefault(id);
    case CommandKind::Backup: return manager_.createBackup(id);
    case CommandKind::Uninstall: return manager_.uninstall(id);
    case CommandKind::Install: return manager_.install(id);
    case CommandKind::Restore: return manager_.restoreBackup(id);
    case CommandKind::None:
    case CommandKind::Restart:
    case CommandKind::LowPowerShutdown:
    case CommandKind::EmergencyRestart:
    case CommandKind::SetAutoShutdown:
      break;
  }
  return {OperationCode::Unsupported, "Unsupported project command."};
}

void EspIdfProjectCommandWorker::run() {
  for (;;) {
    QueuedCommand command{};
    if (xQueueReceive(commands_, &command, portMAX_DELAY) != pdPASS) continue;
    const OperationResult result = execute(command);
    const UBaseType_t free_stack_bytes = uxTaskGetStackHighWaterMark(nullptr);
    ESP_LOGI(kTag, "Project worker stack high-water after command %u: %u bytes free",
             static_cast<unsigned>(command.kind),
             static_cast<unsigned>(free_stack_bytes));
    if (free_stack_bytes < 512U) {
      ESP_LOGW(kTag, "Project worker stack margin is below 512 bytes.");
    }
    CompletedCommand completed{};
    completed.code = result.code;
    const std::size_t count = result.message.size() < sizeof(completed.message) - 1U
        ? result.message.size() : sizeof(completed.message) - 1U;
    if (count != 0U) std::memcpy(completed.message, result.message.data(), count);
    completed.message[count] = '\0';
    // The single-slot completion queue applies backpressure if the UI task is
    // temporarily busy. No second command is accepted until poll() consumes it.
    xQueueSend(completions_, &completed, portMAX_DELAY);
  }
}

}  // namespace amir::boot_hub
