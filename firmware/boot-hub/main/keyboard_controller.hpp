#pragma once

#include <cstddef>
#include <cstdint>

#include "text_editor.hpp"

namespace amir::boot_hub {

enum class KeyboardLayout : uint8_t { EnglishLower, EnglishUpper, Persian, Numbers };
enum class KeyboardKeyKind : uint8_t { Text, Space, Backspace, NoOp };

struct KeyboardKey {
  const char* label;
  const char* value;
  KeyboardKeyKind kind;
};

class KeyboardController {
 public:
  explicit KeyboardController(TextEditor& editor);

  void rotate(int detents, std::size_t selectable_count = 32);
  bool press();
  void longPress();
  void selectLayout(KeyboardLayout layout);
  void accept();
  void cancel();

  KeyboardLayout layout() const { return layout_; }
  std::size_t selectedIndex() const { return selected_; }
  const KeyboardKey& selectedKey() const;
  const KeyboardKey& keyAt(std::size_t index) const;
  std::size_t keyCount() const { return 32; }
  bool isAccepted() const { return accepted_; }
  bool isCancelled() const { return cancelled_; }

 private:
  TextEditor& editor_;
  KeyboardLayout layout_ = KeyboardLayout::EnglishLower;
  std::size_t selected_ = 0;
  bool accepted_ = false;
  bool cancelled_ = false;
};

}  // namespace amir::boot_hub
