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
constexpr uint8_t KEY_COUNT = 38;
constexpr uint8_t ACTION_START = 30;
constexpr uint8_t MAX_TEXT_LENGTH = 63;

bool active = false;
bool secretText = false;
char titleText[25] = "Text";
char textBuffer[MAX_TEXT_LENGTH + 1] = "";
uint8_t textLimit = 32;
uint8_t cursor = 0;
uint8_t selectedKey = 0;
uint8_t characterPage = 0; // 0 lower, 1 upper, 2 symbols
KeyboardDone completion = nullptr;
uint8_t memorySlot = 0;
char wifiSSID[33] = "";

const char *const actionLabels[] = {"ABC", "SPC", "<", ">", "DEL", "CLR", "OK", "X"};
const char *const keyPages[] =
{
  "qwertyuiopasdfghjkl;zxcvbnm,.-",
  "QWERTYUIOPASDFGHJKL:ZXCVBNM,._",
  "1234567890@#$%&*-+_=!?:;()[]{}"
};

void finishKeyboard(bool accept)
{
  KeyboardDone callback = completion;
  completion = nullptr;
  active = false;
  currentCmd = CMD_NONE;
  if(accept && callback) callback(textBuffer);
}

void insertCharacter(char value)
{
  uint8_t length = strlen(textBuffer);
  if(length >= textLimit || length >= MAX_TEXT_LENGTH) return;
  memmove(textBuffer + cursor + 1, textBuffer + cursor, length - cursor + 1);
  textBuffer[cursor++] = value;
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
    statusShow("Invalid Wi-Fi credentials", "Password must be 8-63 characters or blank");
    keyboardStartText("Wi-Fi Password", password, 63, wifiPasswordDone, true);
  }
}

void wifiSSIDDone(const char *value)
{
  size_t length = strlen(value);
  if(!length || length > 32)
  {
    statusShow("Enter a network SSID");
    keyboardStartText("Wi-Fi SSID", value, 32, wifiSSIDDone);
    return;
  }
  memcpy(wifiSSID, value, length + 1);
  keyboardStartText("Wi-Fi Password", "", 63, wifiPasswordDone, true);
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
  char initialCopy[MAX_TEXT_LENGTH + 1];
  strncpy(initialCopy, initial ? initial : "", textLimit);
  initialCopy[textLimit] = '\0';
  memcpy(textBuffer, initialCopy, textLimit + 1);
  cursor = strlen(textBuffer);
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
    insertCharacter(keyPages[characterPage][selectedKey]);
    return;
  }

  switch(selectedKey - ACTION_START)
  {
    case 0: characterPage = (characterPage + 1) % 3; break;
    case 1: insertCharacter(' '); break;
    case 2: if(cursor) --cursor; break;
    case 3: if(cursor < strlen(textBuffer)) ++cursor; break;
    case 4:
      if(cursor)
      {
        size_t length = strlen(textBuffer);
        memmove(textBuffer + cursor - 1, textBuffer + cursor, length - cursor + 1);
        --cursor;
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

  // Text field and cursor.
  spr.fillRoundRect(7, 22, 306, 22, 4, TH.menu_bg);
  spr.drawRoundRect(7, 22, 306, 22, 4, TH.menu_border);
  size_t length = strlen(textBuffer);
  uint8_t start = cursor > 46 ? cursor - 46 : 0;
  char visible[49];
  size_t visibleLength = length - start;
  if(visibleLength > 48) visibleLength = 48;
  if(secretText) memset(visible, '*', visibleLength);
  else memcpy(visible, textBuffer + start, visibleLength);
  visible[visibleLength] = '\0';
  spr.drawString(visible, 12, 28, FONT_DEFAULT);
  if(cursor >= start && cursor <= start + visibleLength)
  {
    char beforeCursor[49];
    size_t cursorLength = cursor - start;
    memcpy(beforeCursor, visible, cursorLength);
    beforeCursor[cursorLength] = '\0';
    int cursorX = 12 + spr.textWidth(beforeCursor, FONT_DEFAULT);
    spr.drawLine(cursorX, 26, cursorX, 40, TH.text_warn);
  }

  // Three compact QWERTY rows.
  for(uint8_t row = 0; row < 3; ++row)
  {
    for(uint8_t col = 0; col < 10; ++col)
    {
      uint8_t index = row * 10 + col;
      int x = 7 + (int)col * 29 + (row == 1 ? 14 : 0);
      int y = 49 + row * 25;
      bool selected = selectedKey == index;
      spr.fillRoundRect(x, y, 27, 22, 3, selected ? TH.menu_hl_bg : TH.menu_bg);
      spr.drawRoundRect(x, y, 27, 22, 3, TH.menu_border);
      spr.setTextDatum(MC_DATUM);
      spr.setTextColor(selected ? TH.menu_hl_text : TH.menu_item);
      char key[2] = {keyPages[characterPage][index], '\0'};
      spr.drawString(key, x + 13, y + 11, FONT_SMALL);
    }
  }

  // Bottom-row editing actions.
  for(uint8_t i = 0; i < 8; ++i)
  {
    int x = 2 + i * 40;
    bool selected = selectedKey == ACTION_START + i;
    spr.fillRoundRect(x, 126, 37, 31, 3, selected ? TH.menu_hl_bg : TH.menu_bg);
    spr.drawRoundRect(x, 126, 37, 31, 3, TH.menu_border);
    spr.setTextDatum(MC_DATUM);
    spr.setTextColor(selected ? TH.menu_hl_text : TH.menu_item);
    const char *label = actionLabels[i];
    if(i == 0) label = characterPage == 0 ? "ABC" : characterPage == 1 ? "123" : "abc";
    spr.drawString(label, x + 18, 141, FONT_DEFAULT);
  }

  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(TH.menu_item);
  spr.drawString("Turn: select  Press: choose  Hold: cancel", 316, 161, FONT_DEFAULT);
}
