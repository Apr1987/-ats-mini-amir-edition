#pragma once

#include "boot_control_service.hpp"
#include "project_services.hpp"

namespace amir::boot_hub {

// Keeps BootControlService as the only boot-intent writer. The supplied
// availability adapter must consult the installed-project registry and board.
class BootControlProjectExecution final : public IProjectExecution {
 public:
  using RestartFunction = void (*)(void);
  BootControlProjectExecution(BootControlService& service,
                              const IProjectAvailability& availability,
                              RestartFunction restart) noexcept
      : service_(service), availability_(availability), restart_(restart) {}

  OperationResult launch(std::string_view project_id) override;
  OperationResult setDefault(std::string_view project_id) override;

 private:
  static OperationResult translate(BootControlServiceStatus status,
                                    const char* success_message);

  BootControlService& service_;
  const IProjectAvailability& availability_;
  RestartFunction restart_ = nullptr;
};

}  // namespace amir::boot_hub
