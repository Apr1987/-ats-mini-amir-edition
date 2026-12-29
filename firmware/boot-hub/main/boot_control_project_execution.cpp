#include "boot_control_project_execution.hpp"

namespace amir::boot_hub {

OperationResult BootControlProjectExecution::translate(
    BootControlServiceStatus status, const char* success_message) {
  switch (status) {
    case BootControlServiceStatus::Ok:
      return {OperationCode::Ok, success_message};
    case BootControlServiceStatus::PolicyRejected:
      return {OperationCode::PolicyRejected,
              "Boot policy rejected the selected project."};
    case BootControlServiceStatus::StoreError:
      return {OperationCode::StorageUnavailable,
              "Boot control storage is unavailable."};
    case BootControlServiceStatus::InvalidTransition:
      return {OperationCode::Unsupported,
              "Boot control transition is invalid."};
  }
  return {OperationCode::Unsupported, "Unknown boot control result."};
}

OperationResult BootControlProjectExecution::launch(
    std::string_view project_id) {
  if (project_id.empty())
    return {OperationCode::NotFound, "Project ID is empty."};
  if (restart_ == nullptr)
    return {OperationCode::ExecutionUnavailable,
            "No reboot handoff is configured; launch request was not written."};
  const auto result = translate(
      service_.requestLaunch(project_id, availability_),
      "Launch request recorded.");
  if (result.ok()) restart_();
  return result;
}

OperationResult BootControlProjectExecution::setDefault(
    std::string_view project_id) {
  if (project_id.empty())
    return {OperationCode::NotFound, "Project ID is empty."};
  return translate(service_.setPreferred(project_id, availability_),
                   "Default project updated.");
}

}  // namespace amir::boot_hub
