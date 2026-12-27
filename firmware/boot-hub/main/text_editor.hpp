#pragma once

#include <cstddef>
#include <string>

namespace amir::boot_hub {

class TextEditor {
 public:
  explicit TextEditor(std::size_t max_bytes = 63, bool secret = false);

  bool setText(const char* utf8);
  bool insert(const char* utf8);
  bool backspace();
  bool eraseForward();
  bool moveCursor(int codepoints);
  void clear();

  const std::string& text() const { return text_; }
  std::string displayText() const;
  std::size_t cursorByteOffset() const { return cursor_; }
  std::size_t byteLength() const { return text_.size(); }
  std::size_t characterCount() const;
  std::size_t maxBytes() const { return max_bytes_; }
  bool isSecret() const { return secret_; }

 private:
  std::string text_;
  std::size_t cursor_ = 0;
  std::size_t max_bytes_;
  bool secret_;
};

}  // namespace amir::boot_hub
