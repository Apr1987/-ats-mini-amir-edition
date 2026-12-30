#include "text_editor.hpp"

#include <cassert>
#include <iostream>

using amir::boot_hub::TextEditor;

int main() {
  TextEditor editor(32);
  assert(editor.setText("سلام"));
  assert(editor.characterCount() == 4);
  assert(editor.cursorByteOffset() == 8);
  assert(editor.moveCursor(-2));
  assert(editor.insert("X"));
  assert(editor.text() == "سلXام");
  assert(editor.backspace());
  assert(editor.text() == "سلام");
  assert(editor.moveCursor(-4));
  assert(editor.eraseForward());
  assert(editor.text() == "لام");
  assert(editor.setText("DX 123"));
  assert(editor.moveCursor(-3));
  assert(editor.insert("Radio "));
  assert(editor.text() == "DX Radio 123");
  assert(!editor.setText("too-long-value-that-exceeds-the-limit"));
  assert(editor.text() == "DX Radio 123");

  const char malformed[] = {char(0xD8), 0};
  assert(!editor.setText(malformed));

  TextEditor password(63, true);
  assert(password.setText("رمز123"));
  assert(password.displayText() == "******");
  assert(password.text() == "رمز123");
  assert(password.backspace());
  assert(password.displayText() == "*****");
  password.clear();
  assert(password.text().empty());
  assert(password.cursorByteOffset() == 0);

  std::cout << "BOOT HUB text editor tests passed\n";
}
