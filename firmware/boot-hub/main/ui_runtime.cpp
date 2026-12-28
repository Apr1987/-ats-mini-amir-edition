#include "ui_runtime.hpp"

namespace amir::boot_hub {

UiRuntime::UiRuntime(UiController& controller, IEncoderInput& input,
                     IUiDisplay& display)
    : controller_(controller), input_(input), display_(display) {}

void UiRuntime::step(std::uint32_t elapsed_ms) {
  controller_.tick(elapsed_ms);

  EncoderEvent event;
  if (input_.poll(event)) {
    if (event.detents != 0) controller_.rotate(event.detents);
    // Long press wins if a hardware adapter reports both flags together.
    if (event.long_press) controller_.longPress();
    else if (event.short_press) controller_.shortPress();
  }

  if (controller_.consumeDirty()) display_.present(controller_.snapshot());
}

}  // namespace amir::boot_hub
