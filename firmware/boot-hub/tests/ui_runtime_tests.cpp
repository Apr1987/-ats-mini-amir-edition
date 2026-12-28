#include "ui_runtime.hpp"

#include <cassert>
#include <deque>
#include <iostream>

using namespace amir::boot_hub;

class FakeInput final : public IEncoderInput {
 public:
  bool poll(EncoderEvent& event) override {
    if (events.empty()) return false;
    event = events.front();
    events.pop_front();
    return true;
  }
  std::deque<EncoderEvent> events;
};

class FakeDisplay final : public IUiDisplay {
 public:
  void present(const UiSnapshot& value) override {
    last = value;
    ++frames;
  }
  UiSnapshot last;
  unsigned frames = 0;
};

static ProjectInfo installed(const char* id, const char* name) {
  ProjectInfo p;
  p.id = id;
  p.name = name;
  p.version = "1.0";
  p.board = BoardVariant::Ospi;
  p.installed = true;
  p.launchable = true;
  p.status = "Ready";
  return p;
}

int main() {
  UiController ui(BoardVariant::Ospi);
  ui.setInstalledProjects({installed("radio", "AMIR EDITION")});
  FakeInput input;
  FakeDisplay display;
  UiRuntime runtime(ui, input, display);

  input.events.push_back({1, false, false});
  runtime.step(0);
  assert(display.frames == 1);
  assert(display.last.page == Page::Home);
  assert(display.last.selected == 1);

  runtime.step(10);
  assert(display.frames == 1);  // Idle loop iterations must not redraw the LCD.

  input.events.push_back({0, true, false});
  runtime.step(0);
  assert(display.last.page == Page::Catalog);

  input.events.push_back({-1, false, true});
  runtime.step(0);
  assert(display.last.page == Page::Home);

  ui.startAutoStartCountdown("radio", 2500);
  runtime.step(0);
  assert(display.last.countdown_ms == 2500);
  const auto frames_before_idle_tick = display.frames;
  runtime.step(300);
  assert(display.frames == frames_before_idle_tick);  // Same displayed second.
  runtime.step(1000);
  assert(display.last.countdown_ms == 1200);
  runtime.step(1200);
  assert(ui.takeCommand().kind == CommandKind::Launch);

  std::cout << "BOOT HUB UI runtime tests passed\n";
}
