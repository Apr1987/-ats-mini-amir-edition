#include "Common.h"
#include "Keyboard.h"
#include "Menu.h"
#include "Themes.h"
#include "Memories.h"
#include "Storage.h"
#include <WiFi.h>
#include <string.h>

namespace
{
constexpr uint8_t KEY_COUNT = 40;
constexpr uint8_t ACTION_START = 32;
constexpr uint8_t MAX_TEXT_LENGTH = 63;

bool active = false;
bool secretText = false;
char titleText[25] = "Text";
char textBuffer[MAX_TEXT_LENGTH + 1] = "";
uint8_t textLimit = 32; // UTF-8 byte limit imposed by the destination field.
uint8_t cursor = 0;     // UTF-8 byte offset, always kept on a code-point boundary.
uint8_t selectedKey = 0;
uint8_t characterPage = 0; // 0 lower, 1 upper, 2 symbols, 3 Persian
KeyboardDone completion = nullptr;
uint8_t memorySlot = 0;
char wifiSSID[33] = "";

const char *const actionLabels[] = {"FA/EN", "SPC", "<", ">", "DEL", "CLR", "OK", "X"};
const char *const keyPages[] =
{
  "qwertyuiopasdfghjkl;zxcvbnm,.-_/",
  "QWERTYUIOPASDFGHJKL:ZXCVBNM,._/?",
  "1234567890@#$%&*-+_=!?:;()[]{}<>",
  "ضصثقفغعهخحشسیبلاتنمکظطزرذدپوچژگء"
};

size_t utf8Next(const char *text, size_t offset)
{
  const uint8_t c = (uint8_t)text[offset];
  if(!c) return offset;
  size_t step = (c < 0x80) ? 1 : ((c & 0xE0) == 0xC0) ? 2 : ((c & 0xF0) == 0xE0) ? 3 : ((c & 0xF8) == 0xF0) ? 4 : 1;
  size_t length = strlen(text);
  return offset + step > length ? length : offset + step;
}

size_t utf8Previous(const char *text, size_t offset)
{
  if(!offset) return 0;
  --offset;
  while(offset && (((uint8_t)text[offset] & 0xC0) == 0x80)) --offset;
  return offset;
}

uint8_t utf8Count(const char *text)
{
  uint8_t count = 0;
  for(size_t i = 0; text[i]; i = utf8Next(text, i)) ++count;
  return count;
}

void finishKeyboard(bool accept)
{
  KeyboardDone callback = completion;
  completion = nullptr;
  active = false;
  currentCmd = CMD_NONE;
  if(accept && callback) callback(textBuffer);
}

void insertUtf8(const char *value)
{
  const size_t bytes = strlen(value);
  const size_t length = strlen(textBuffer);
  if(!bytes || length + bytes > textLimit || length + bytes > MAX_TEXT_LENGTH) return;
  memmove(textBuffer + cursor + bytes, textBuffer + cursor, length - cursor + 1);
  memcpy(textBuffer + cursor, value, bytes);
  cursor += bytes;
}

void memoryNameDone(const char *value)
{
  Memory memory = getMemory(memorySlot);
  if(!memory.freq) return;
  memset(memory.name, 0, sizeof(memory.name));
  strncpy(memory.name, value, sizeof(memory.name) - 1);
  setMemory(memorySlot, memory);
  prefsRequestSave(SAVE_MEMORIES, true);
  statusShow("Memory label saved", memory.name);
}

void wifiPasswordDone(const char *password)
{
  if(netSaveAndConnect(wifiSSID, password))
    statusShow("Wi-Fi credentials saved", "Connecting to selected network");
  else
  {
    statusShow("Invalid Wi-Fi credentials", "Password must be 8-63 bytes or blank");
    keyboardStartText("Wi-Fi Password", password, 63, wifiPasswordDone, true);
  }
}

void wifiSSIDDone(const char *value)
{
  size_t length = strlen(value);
  if(!length || length > 32)
  {
    statusShow("Enter a network SSID", "Maximum 32 UTF-8 bytes");
    keyboardStartText("Wi-Fi SSID", value, 32, wifiSSIDDone);
    return;
  }
  memcpy(wifiSSID, value, length + 1);
  keyboardStartText("Wi-Fi Password", "", 63, wifiPasswordDone, true);
}

void drawKeyLabel(uint8_t index, int x, int y)
{
  const char *page = keyPages[characterPage];
  char label[5] = {0};
  size_t offset = 0;
  for(uint8_t i = 0; i < index; ++i) offset = utf8Next(page, offset);
  size_t end = utf8Next(page, offset);
  size_t bytes = end - offset;
  if(bytes > sizeof(label) - 1) bytes = sizeof(label) - 1;
  memcpy(label, page + offset, bytes);
  spr.drawString(label, x, y, FONT_SMALL);
}
}

bool keyboardActive()
{
  return active;
}

void keyboardStartText(const char *title, const char *initial, uint8_t maxLength, KeyboardDone done, bool secret)
{
  if(!title || !done) return;
  strncpy(titleText, title, sizeof(titleText) - 1);
  titleText[sizeof(titleText) - 1] = '\0';
  textLimit = min(maxLength, MAX_TEXT_LENGTH);
  const char *source = initial ? initial : "";
  size_t copyLength = strlen(source);
  if(copyLength > textLimit) copyLength = textLimit;
  while(copyLength && (((uint8_t)source[copyLength] & 0xC0) == 0x80)) --copyLength;
  memcpy(textBuffer, source, copyLength);
  textBuffer[copyLength] = '\0';
  cursor = copyLength;
  selectedKey = 0;
  characterPage = 0;
  completion = done;
  secretText = secret;
  active = true;
  currentCmd = CMD_KEYBOARD;
}

void keyboardOpenWiFiManager()
{
  wifiSSID[0] = '\0';
  keyboardStartText("Wi-Fi SSID", "", 32, wifiSSIDDone);
}

void keyboardOpenMemoryName(uint8_t slot)
{
  if(slot >= getTotalMemories()) return;
  Memory memory = getMemory(slot);
  if(!memory.freq)
  {
    statusShow("Save a frequency first", "Then long-press its memory slot");
    return;
  }
  memorySlot = slot;
  keyboardStartText("Memory Station Name", memory.name, sizeof(memory.name) - 1, memoryNameDone);
}

void keyboardRotate(int16_t delta)
{
  if(!active || !delta) return;
  selectedKey = (selectedKey + KEY_COUNT + (delta % KEY_COUNT)) % KEY_COUNT;
}

void keyboardClick(bool shortPress)
{
  if(!active) return;
  if(!shortPress)
  {
    finishKeyboard(false);
    statusShow("Keyboard cancelled");
    return;
  }

  if(selectedKey < ACTION_START)
  {
    size_t offset = 0;
    for(uint8_t i = 0; i < selectedKey; ++i) offset = utf8Next(keyPages[characterPage], offset);
    size_t end = utf8Next(keyPages[characterPage], offset);
    char value[5] = {0};
    size_t bytes = end - offset;
    if(bytes > sizeof(value) - 1) return;
    memcpy(value, keyPages[characterPage] + offset, bytes);
    insertUtf8(value);
    return;
  }

  switch(selectedKey - ACTION_START)
  {
    case 0: characterPage = (characterPage + 1) % 4; break;
    case 1: insertUtf8(" "); break;
    case 2: cursor = utf8Previous(textBuffer, cursor); break;
    case 3: cursor = utf8Next(textBuffer, cursor); break;
    case 4:
      if(cursor)
      {
        size_t next = utf8Next(textBuffer, cursor);
        memmove(textBuffer + cursor, textBuffer + next, strlen(textBuffer + next) + 1);
        cursor = utf8Previous(textBuffer, cursor);
      }
      break;
    case 5:
      textBuffer[0] = '\0';
      cursor = 0;
      break;
    case 6: finishKeyboard(true); break;
    case 7:
      finishKeyboard(false);
      statusShow("Keyboard cancelled");
      break;
  }
}

void drawKeyboard()
{
  spr.fillSprite(TH.bg);
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.menu_item);
  spr.drawString(titleText, 8, 3, FONT_SMALL);

  spr.fillRoundRect(7, 22, 306, 22, 4, TH.menu_bg);
  spr.drawRoundRect(7, 22, 306, 22, 4, TH.menu_border);
  char visible[MAX_TEXT_LENGTH + 1];
  if(secretText)
  {
    memset(visible, '*', utf8Count(textBuffer));
    visible[utf8Count(textBuffer)] = '\0';
  }
  else
    memcpy(visible, textBuffer, strlen(textBuffer) + 1);
  spr.drawString(visible, 12, 28, FONT_DEFAULT);
  if(cursor == strlen(textBuffer))
    spr.drawLine(302, 26, 302, 40, TH.text_warn);

  // Three rows, eleven compact keys per row. The last row uses ten keys.
  for(uint8_t row = 0; row < 3; ++row)
  {
    for(uint8_t col = 0; col < 11; ++col)
    {
      uint8_t index = row * 11 + col;
      if(index >= ACTION_START) continue;
      int x = 1 + (int)col * 29;
      int y = 49 + row * 25;
      bool selected = selectedKey == index;
      spr.fillRoundRect(x, y, 27, 22, 3, selected ? TH.menu_hl_bg : TH.menu_bg);
      spr.drawRoundRect(x, y, 27, 22, 3, TH.menu_border);
      spr.setTextDatum(MC_DATUM);
      spr.setTextColor(selected ? TH.menu_hl_text : TH.menu_item);
      drawKeyLabel(index, x + 13, y + 11);
    }
  }

  for(uint8_t i = 0; i < 8; ++i)
  {
    int x = 2 + i * 40;
    bool selected = selectedKey == ACTION_START + i;
    spr.fillRoundRect(x, 126, 37, 31, 3, selected ? TH.menu_hl_bg : TH.menu_bg);
    spr.drawRoundRect(x, 126, 37, 31, 3, TH.menu_border);
    spr.setTextDatum(MC_DATUM);
    spr.setTextColor(selected ? TH.menu_hl_text : TH.menu_item);
    const char *label = actionLabels[i];
    if(i == 0)
      label = characterPage == 0 ? "abc" : characterPage == 1 ? "123" : characterPage == 2 ? "SYM" : "FA";
    spr.drawString(label, x + 18, 141, FONT_DEFAULT);
  }

  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(TH.menu_item);
  spr.drawString("Turn: select  Press: choose  Hold: cancel", 316, 161, FONT_DEFAULT);
}
