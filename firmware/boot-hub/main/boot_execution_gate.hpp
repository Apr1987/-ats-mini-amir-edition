#pragma once

namespace amir::boot_hub {

struct BootExecutionGateInputs {
  bool selector_enabled = false;
  bool rsa_signed_apps = false;
  bool signed_on_boot = false;
  bool signed_on_update = false;
  bool journal_ready = false;
  bool project_pool_ready = false;
};

// One fail-closed gate shared by the app composition root and host tests.
// Every prerequisite must be independently established before Launch appears.
constexpr bool bootExecutionReady(
    const BootExecutionGateInputs& inputs) noexcept {
  return inputs.selector_enabled && inputs.rsa_signed_apps &&
         inputs.signed_on_boot && inputs.signed_on_update &&
         inputs.journal_ready && inputs.project_pool_ready;
}

}  // namespace amir::boot_hub
