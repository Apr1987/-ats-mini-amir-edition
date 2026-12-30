#include "text_editor.hpp"

#include "KeyboardUtf8.h"

namespace amir::boot_hub {

TextEditor::TextEditor(std::size_t max_bytes, bool secret)
    : max_bytes_(max_bytes), secret_(secret) {}

bool TextEditor::setText(const char* utf8) {
  if (!utf8 || !KeyboardUtf8::valid(utf8)) return false;
  const std::size_t length = std::char_traits<char>::length(utf8);
  if (length > max_bytes_) return false;
  text_.assign(utf8, length);
  cursor_ = length;
  return true;
}

bool TextEditor::insert(const char* utf8) {
  if (!utf8 || !KeyboardUtf8::valid(utf8)) return false;
  const std::size_t length = std::char_traits<char>::length(utf8);
  if (length == 0) return true;
  if (length > max_bytes_ - text_.size()) return false;
  text_.insert(cursor_, utf8, length);
  cursor_ += length;
  return true;
}

bool TextEditor::backspace() {
  if (cursor_ == 0) return false;
  const std::size_t previous = KeyboardUtf8::previous(text_.c_str(), cursor_);
  text_.erase(previous, cursor_ - previous);
  cursor_ = previous;
  return true;
}

bool TextEditor::eraseForward() {
  if (cursor_ >= text_.size()) return false;
  const std::size_t next = KeyboardUtf8::next(text_.c_str(), cursor_);
  text_.erase(cursor_, next - cursor_);
  return true;
}

bool TextEditor::moveCursor(int codepoints) {
  const std::size_t before = cursor_;
  if (codepoints < 0) {
    while (codepoints++ < 0 && cursor_ > 0)
      cursor_ = KeyboardUtf8::previous(text_.c_str(), cursor_);
  } else {
    while (codepoints-- > 0 && cursor_ < text_.size())
      cursor_ = KeyboardUtf8::next(text_.c_str(), cursor_);
  }
  return before != cursor_;
}

void TextEditor::clear() {
  text_.clear();
  cursor_ = 0;
}

std::size_t TextEditor::characterCount() const {
  return KeyboardUtf8::count(text_.c_str());
}

std::string TextEditor::displayText() const {
  if (!secret_) return text_;
  return std::string(characterCount(), '*');
}

}  // namespace amir::boot_hub
