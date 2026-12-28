#include "keyboard_controller.hpp"

namespace amir::boot_hub {
namespace {

using K = KeyboardKey;
constexpr K kNoOp{"", "", KeyboardKeyKind::NoOp};
constexpr K kSpace{"␠", " ", KeyboardKeyKind::Space};
constexpr K kBackspace{"⌫", "", KeyboardKeyKind::Backspace};

const K kEnglishLower[32] = {
  {"q","q",KeyboardKeyKind::Text},{"w","w",KeyboardKeyKind::Text},{"e","e",KeyboardKeyKind::Text},{"r","r",KeyboardKeyKind::Text},{"t","t",KeyboardKeyKind::Text},{"y","y",KeyboardKeyKind::Text},{"u","u",KeyboardKeyKind::Text},{"i","i",KeyboardKeyKind::Text},
  {"o","o",KeyboardKeyKind::Text},{"p","p",KeyboardKeyKind::Text},{"a","a",KeyboardKeyKind::Text},{"s","s",KeyboardKeyKind::Text},{"d","d",KeyboardKeyKind::Text},{"f","f",KeyboardKeyKind::Text},{"g","g",KeyboardKeyKind::Text},{"h","h",KeyboardKeyKind::Text},
  {"j","j",KeyboardKeyKind::Text},{"k","k",KeyboardKeyKind::Text},{"l","l",KeyboardKeyKind::Text},{"z","z",KeyboardKeyKind::Text},{"x","x",KeyboardKeyKind::Text},{"c","c",KeyboardKeyKind::Text},{"v","v",KeyboardKeyKind::Text},{"b","b",KeyboardKeyKind::Text},
  {"n","n",KeyboardKeyKind::Text},{"m","m",KeyboardKeyKind::Text},{".",".",KeyboardKeyKind::Text},{"-","-",KeyboardKeyKind::Text},{".com",".com",KeyboardKeyKind::Text},kNoOp,kSpace,kBackspace
};
const K kEnglishUpper[32] = {
  {"Q","Q",KeyboardKeyKind::Text},{"W","W",KeyboardKeyKind::Text},{"E","E",KeyboardKeyKind::Text},{"R","R",KeyboardKeyKind::Text},{"T","T",KeyboardKeyKind::Text},{"Y","Y",KeyboardKeyKind::Text},{"U","U",KeyboardKeyKind::Text},{"I","I",KeyboardKeyKind::Text},
  {"O","O",KeyboardKeyKind::Text},{"P","P",KeyboardKeyKind::Text},{"A","A",KeyboardKeyKind::Text},{"S","S",KeyboardKeyKind::Text},{"D","D",KeyboardKeyKind::Text},{"F","F",KeyboardKeyKind::Text},{"G","G",KeyboardKeyKind::Text},{"H","H",KeyboardKeyKind::Text},
  {"J","J",KeyboardKeyKind::Text},{"K","K",KeyboardKeyKind::Text},{"L","L",KeyboardKeyKind::Text},{"Z","Z",KeyboardKeyKind::Text},{"X","X",KeyboardKeyKind::Text},{"C","C",KeyboardKeyKind::Text},{"V","V",KeyboardKeyKind::Text},{"B","B",KeyboardKeyKind::Text},
  {"N","N",KeyboardKeyKind::Text},{"M","M",KeyboardKeyKind::Text},{".",".",KeyboardKeyKind::Text},{"_","_",KeyboardKeyKind::Text},{"@","@",KeyboardKeyKind::Text},kNoOp,kSpace,kBackspace
};
const K kPersian[32] = {
  {"ض","ض",KeyboardKeyKind::Text},{"ص","ص",KeyboardKeyKind::Text},{"ث","ث",KeyboardKeyKind::Text},{"ق","ق",KeyboardKeyKind::Text},{"ف","ف",KeyboardKeyKind::Text},{"غ","غ",KeyboardKeyKind::Text},{"ع","ع",KeyboardKeyKind::Text},{"ه","ه",KeyboardKeyKind::Text},
  {"خ","خ",KeyboardKeyKind::Text},{"ح","ح",KeyboardKeyKind::Text},{"ج","ج",KeyboardKeyKind::Text},{"چ","چ",KeyboardKeyKind::Text},{"ش","ش",KeyboardKeyKind::Text},{"س","س",KeyboardKeyKind::Text},{"ی","ی",KeyboardKeyKind::Text},{"ب","ب",KeyboardKeyKind::Text},
  {"ل","ل",KeyboardKeyKind::Text},{"ا","ا",KeyboardKeyKind::Text},{"ت","ت",KeyboardKeyKind::Text},{"ن","ن",KeyboardKeyKind::Text},{"م","م",KeyboardKeyKind::Text},{"ک","ک",KeyboardKeyKind::Text},{"گ","گ",KeyboardKeyKind::Text},{"ظ","ظ",KeyboardKeyKind::Text},
  {"ط","ط",KeyboardKeyKind::Text},{"ز","ز",KeyboardKeyKind::Text},{"ر","ر",KeyboardKeyKind::Text},{"د","د",KeyboardKeyKind::Text},{"پ","پ",KeyboardKeyKind::Text},kNoOp,kSpace,kBackspace
};
const K kNumbers[32] = {
  {"1","1",KeyboardKeyKind::Text},{"2","2",KeyboardKeyKind::Text},{"3","3",KeyboardKeyKind::Text},{"4","4",KeyboardKeyKind::Text},{"5","5",KeyboardKeyKind::Text},{"6","6",KeyboardKeyKind::Text},{"7","7",KeyboardKeyKind::Text},{"8","8",KeyboardKeyKind::Text},
  {"9","9",KeyboardKeyKind::Text},{"0","0",KeyboardKeyKind::Text},{"@","@",KeyboardKeyKind::Text},{"#","#",KeyboardKeyKind::Text},{"$","$",KeyboardKeyKind::Text},{"%","%",KeyboardKeyKind::Text},{"&","&",KeyboardKeyKind::Text},{"*","*",KeyboardKeyKind::Text},
  {"(","(",KeyboardKeyKind::Text},{")",")",KeyboardKeyKind::Text},{"_","_",KeyboardKeyKind::Text},{"-","-",KeyboardKeyKind::Text},{"+","+",KeyboardKeyKind::Text},{"=","=",KeyboardKeyKind::Text},{"/","/",KeyboardKeyKind::Text},{":",":",KeyboardKeyKind::Text},
  {";",";",KeyboardKeyKind::Text},{"!","!",KeyboardKeyKind::Text},{"?","?",KeyboardKeyKind::Text},{".",".",KeyboardKeyKind::Text},{",",",",KeyboardKeyKind::Text},kNoOp,kSpace,kBackspace
};

const K* keysFor(KeyboardLayout layout) {
  switch (layout) {
    case KeyboardLayout::EnglishUpper: return kEnglishUpper;
    case KeyboardLayout::Persian: return kPersian;
    case KeyboardLayout::Numbers: return kNumbers;
    case KeyboardLayout::EnglishLower:
    default: return kEnglishLower;
  }
}
}  // namespace

KeyboardController::KeyboardController(TextEditor& editor) : editor_(editor) {}

void KeyboardController::rotate(int detents, std::size_t selectable_count) {
  if (!detents || selectable_count == 0) return;
  const auto count = static_cast<long long>(selectable_count);
  auto next = (static_cast<long long>(selected_) + detents) % count;
  if (next < 0) next += count;
  selected_ = static_cast<std::size_t>(next);
}

bool KeyboardController::press() {
  if (accepted_ || cancelled_ || selected_ >= 32) return false;
  const KeyboardKey& key = selectedKey();
  switch (key.kind) {
    case KeyboardKeyKind::Text: return editor_.insert(key.value);
    case KeyboardKeyKind::Space: return editor_.insert(" ");
    case KeyboardKeyKind::Backspace: return editor_.backspace();
    case KeyboardKeyKind::NoOp: return false;
  }
  return false;
}

void KeyboardController::longPress() {
  switch (layout_) {
    case KeyboardLayout::EnglishLower: layout_ = KeyboardLayout::EnglishUpper; break;
    case KeyboardLayout::EnglishUpper: layout_ = KeyboardLayout::Persian; break;
    case KeyboardLayout::Persian: layout_ = KeyboardLayout::Numbers; break;
    case KeyboardLayout::Numbers: layout_ = KeyboardLayout::EnglishLower; break;
  }
  selected_ = 0;
}

void KeyboardController::selectLayout(KeyboardLayout layout) {
  layout_ = layout;
  selected_ = 0;
}

void KeyboardController::accept() {
  if (!cancelled_) accepted_ = true;
}

void KeyboardController::cancel() {
  if (!accepted_) cancelled_ = true;
}

const KeyboardKey& KeyboardController::selectedKey() const {
  return keyAt(selected_);
}

const KeyboardKey& KeyboardController::keyAt(std::size_t index) const {
  if (index >= 32) return kNoOp;
  return keysFor(layout_)[index];
}

}  // namespace amir::boot_hub
