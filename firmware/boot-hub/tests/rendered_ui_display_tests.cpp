#include "rendered_ui_display.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace amir::boot_hub;

class TestCanvas final : public IUiCanvas {
 public:
  std::uint16_t width() const override { return 320; }
  std::uint16_t height() const override { return 170; }
  void fill(UiColor) override { ++frames; }
  void fillRect(int, int, int, int, UiColor) override {}
  void drawLine(int, int, int, int, UiColor) override {}
  void drawText(int, int, int, int, const char* text, UiTextAlign align,
                UiColor) override {
    texts.emplace_back(text);
    alignments.push_back(align);
  }
  unsigned frames = 0;
  std::vector<std::string> texts;
  std::vector<UiTextAlign> alignments;
};

int main() {
  TestCanvas canvas;
  RenderedUiDisplay display(canvas);
  UiSnapshot snapshot;
  snapshot.page = Page::Home;
  snapshot.title = "AMIR BOOT HUB";
  snapshot.rows = {"Installed Projects", "Online Catalog"};
  snapshot.status = "Ready";

  display.present(snapshot);
  assert(canvas.frames == 1);
  assert(canvas.texts.size() == 4);
  assert(canvas.texts.front() == "AMIR BOOT HUB");
  assert(display.locale() == Locale::English);

  display.setLocale(Locale::Persian);
  canvas.texts.clear();
  canvas.alignments.clear();
  display.present(snapshot);
  assert(canvas.frames == 2);
  assert(canvas.alignments.front() == UiTextAlign::Right);
  assert(canvas.texts.front() != "AMIR BOOT HUB");
  assert(display.locale() == Locale::Persian);

  std::cout << "BOOT HUB rendered display adapter tests passed\n";
}
