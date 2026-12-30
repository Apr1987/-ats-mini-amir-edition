#include "boot_control_project_execution.hpp"
#include "boot_execution_gate.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>

using namespace amir::boot_hub;

namespace {
constexpr std::size_t kSectorSize = 4096;

class MemoryStorage final : public IBootRecordStorage {
 public:
  MemoryStorage() {
    for (auto& slot : slots_) slot.fill(0xFF);
  }
  StoreIoStatus readSlot(std::uint8_t slot,
                         std::array<std::uint8_t, kBootRecordSize>& out) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    std::copy_n(slots_[slot].begin(), kBootRecordSize, out.begin());
    return StoreIoStatus::Ok;
  }
  StoreIoStatus eraseSlot(std::uint8_t slot) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    slots_[slot].fill(0xFF);
    return StoreIoStatus::Ok;
  }
  StoreIoStatus isSlotErased(std::uint8_t slot, bool& out) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    out = std::all_of(slots_[slot].begin(), slots_[slot].end(),
                      [](std::uint8_t byte) { return byte == 0xFF; });
    return StoreIoStatus::Ok;
  }
  StoreIoStatus writeSlot(
      std::uint8_t slot,
      const std::array<std::uint8_t, kBootRecordSize>& data) override {
    if (slot >= slots_.size()) return StoreIoStatus::Error;
    for (std::size_t i = 0; i < data.size(); ++i) {
      if ((slots_[slot][i] & data[i]) != data[i]) return StoreIoStatus::Error;
      slots_[slot][i] &= data[i];
    }
    return StoreIoStatus::Ok;
  }
 private:
  std::array<std::array<std::uint8_t, kSectorSize>, 2> slots_{};
};

bool g_restart_called = false;
void fakeRestart() { g_restart_called = true; }

class Projects final : public IProjectAvailability {
 public:
  bool isLaunchable(std::string_view id) const override {
    return id == "radio";
  }
};
}  // namespace

int main() {
  const BootExecutionGateInputs complete_gate{
      true, true, true, true, true, true};
  assert(bootExecutionReady(complete_gate));
  assert(!bootExecutionReady({false, true, true, true, true, true}));
  assert(!bootExecutionReady({true, false, true, true, true, true}));
  assert(!bootExecutionReady({true, true, false, true, true, true}));
  assert(!bootExecutionReady({true, true, true, false, true, true}));
  assert(!bootExecutionReady({true, true, true, true, false, true}));
  assert(!bootExecutionReady({true, true, true, true, true, false}));

  MemoryStorage storage;
  BootControlStore store(storage);
  BootControlService service(store);
  Projects projects;
  BootRecord initial{};
  assert(service.initialize(initial) == StoreStatus::Ok);
  BootControlProjectExecution execution(service, projects, &fakeRestart);

  // Policy rejection can mean unavailable, unhealthy, or busy. It is not
  // equivalent to a board compatibility failure.
  assert(execution.launch("missing").code == OperationCode::PolicyRejected);
  assert(execution.setDefault("missing").code == OperationCode::PolicyRejected);
  assert(execution.launch("radio").ok());
  assert(g_restart_called);
  g_restart_called = false;
  assert(service.cancelPendingLaunch() == BootControlServiceStatus::Ok);
  BootRecord cancelled{};
  assert(service.load(cancelled) == BootControlServiceStatus::Ok);
  assert(cancelled.phase == BootPhase::Idle);
  assert(cancelled.launch_request_project_id.empty());
  assert(execution.setDefault("radio").ok());

  BootRecord running{};
  assert(service.load(running) == BootControlServiceStatus::Ok);
  running.phase = BootPhase::Running;
  running.launch_slot = kBootLaunchSlotPrimary;
  running.running_project_id = "radio";
  running.launch_request_project_id.clear();
  ++running.sequence;
  assert(store.commit(running) == StoreStatus::Ok);
  assert(execution.launch("radio").code == OperationCode::PolicyRejected);

  std::cout << "BOOT HUB boot control project execution tests passed\n";
}
