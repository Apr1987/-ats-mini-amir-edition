#include "keyboard_controller.hpp"

#include <cassert>
#include <string>

using namespace amir::boot_hub;

int main() {
  TextEditor editor(64, false);
  KeyboardController keyboard(editor);

  assert(keyboard.keyCount() == 32);
  assert(std::string(keyboard.keyAt(0).value) == "q");
  assert(keyboard.press());
  assert(editor.text() == "q");

  keyboard.rotate(10);
  assert(keyboard.selectedIndex() == 10);
  assert(std::string(keyboard.selectedKey().value) == "a");
  assert(keyboard.press());
  assert(editor.text() == "qa");

  keyboard.longPress();
  assert(keyboard.layout() == KeyboardLayout::EnglishUpper);
  assert(std::string(keyboard.keyAt(10).value) == "A");

  keyboard.selectLayout(KeyboardLayout::Persian);
  assert(std::string(keyboard.keyAt(0).value) == "ض");
  assert(keyboard.press());
  assert(editor.text() == "qaض");

  keyboard.selectLayout(KeyboardLayout::Numbers);
  assert(std::string(keyboard.keyAt(0).value) == "1");
  assert(keyboard.press());
  assert(editor.text() == "qaض1");

  keyboard.rotate(30);
  assert(keyboard.selectedKey().kind == KeyboardKeyKind::Space);
  assert(keyboard.press());
  assert(editor.text() == "qaض1 ");

  keyboard.rotate(1);
  assert(keyboard.selectedKey().kind == KeyboardKeyKind::Backspace);
  assert(keyboard.press());
  assert(editor.text() == "qaض1");

  keyboard.accept();
  assert(keyboard.isAccepted());
  assert(!keyboard.press());
  return 0;
}
