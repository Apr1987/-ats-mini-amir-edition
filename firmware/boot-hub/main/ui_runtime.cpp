#include "ui_runtime.hpp"

namespace amir::boot_hub {

UiRuntime::UiRuntime(UiController& controller, IEncoderInput& input,
                     IUiDisplay& display, WifiUiController* wifi_ui,
                     WifiService* wifi_service,
                     IUiCommandHandler* command_handler)
    : controller_(controller), input_(input), display_(display),
      wifi_ui_(wifi_ui), wifi_service_(wifi_service),
      command_handler_(command_handler) {
  if (wifi_ui_ == nullptr || wifi_service_ == nullptr) {
    wifi_ui_ = nullptr;
    wifi_service_ = nullptr;
  }
}

void UiRuntime::step(std::uint32_t elapsed_ms) {
  if (!command_handler_initialized_) {
    command_handler_initialized_ = true;
    if (command_handler_ != nullptr) command_handler_->initialize();
  }
  controller_.tick(elapsed_ms);
  if (command_handler_ != nullptr) {
    command_handler_->poll();
  }
  EncoderEvent event;
  const bool has_event = input_.poll(event);
  if (has_event && command_handler_ != nullptr) command_handler_->activity();
  if (command_handler_ != nullptr) command_handler_->tick(elapsed_ms);
  if (wifi_active_) {
    if (has_event) {
      if (event.detents != 0) wifi_ui_->rotate(event.detents);
      if (event.long_press) wifi_ui_->longPress();
      else if (event.short_press) wifi_ui_->shortPress();
    }
    wifi_ui_->tick(*wifi_service_, elapsed_ms);
    if (wifi_ui_->page() == WifiUiPage::Closed) {
      wifi_active_ = false;
      controller_.longPress();
    }
  } else {
    if (has_event) {
      if (event.detents != 0) controller_.rotate(event.detents);
      if (event.long_press) controller_.longPress();
      else if (event.short_press) controller_.shortPress();
    }
    if (wifi_ui_ != nullptr && controller_.page() == Page::Wifi) {
      wifi_ui_->open();
      wifi_active_ = true;
      controller_.consumeDirty();
      wifi_ui_->tick(*wifi_service_, elapsed_ms);
    }
  }
  const UiCommand command = controller_.takeCommand();
  if (command.kind != CommandKind::None) {
    if (command_handler_ != nullptr) command_handler_->handle(command);
    else controller_.reportCommandUnavailable();
  }
  if (wifi_active_) {
    if (wifi_ui_->consumeDirty()) display_.presentWifi(wifi_ui_->snapshot());
  } else if (controller_.consumeDirty()) {
    display_.present(controller_.snapshot());
  }
}

}  // namespace amir::boot_hub
