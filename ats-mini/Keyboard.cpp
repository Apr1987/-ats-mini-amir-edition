#include "Common.h"
#include "Keyboard.h"
#include "Draw.h"
#include "KeyboardUtf8.h"
#include "Menu.h"
#include "Themes.h"
#include "Memories.h"
#include "Storage.h"
#include "Utils.h"
#include "Language.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <stdio.h>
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
Memory memoryIdentity = {};
char wifiSSID[33] = "";
bool wifiBrowse = false;
wifi_mode_t wifiOriginalMode = WIFI_MODE_NULL;
int wifiScanCount = -1;
int wifiVisibleAPs[20] = {};
uint8_t wifiVisibleCount = 0;
uint8_t wifiSelected = 0;
uint8_t wifiScroll = 0;

const char *const actionLabels[] = {"FA/EN", "SPC", "<", ">", "DEL", "CLR", "OK", "X"};
const char *const keyPages[] =
{
  "qwertyuiopasdfghjkl;zxcvbnm,.-_/",
  "QWERTYUIOPASDFGHJKL:ZXCVBNM,._/?",
  "1234567890@#$%&*-+_=!?:;()[]{}<>",
  "ضصثقفغعهخحشسیبلاتنمکظطزرذدپوچژگء"
};

void wifiPasswordDone(const char *password);
void wifiSSIDDone(const char *value);

size_t utf8Next(const char *text, size_t offset) { return KeyboardUtf8::next(text, offset); }
size_t utf8Previous(const char *text, size_t offset) { return KeyboardUtf8::previous(text, offset); }
uint8_t utf8Count(const char *text) { return (uint8_t)KeyboardUtf8::count(text); }

void wifiBrowseFinish()
{
  if(!wifiBrowse) return;
  esp_wifi_scan_stop();
  WiFi.scanDelete();
  wifiBrowse = false;
  WiFi.mode(wifiOriginalMode);
}

void wifiBrowseScan()
{
  WiFi.scanDelete();
  wifiScanCount = -1;
  wifiVisibleCount = 0;
  wifiSelected = 0;
  wifiScroll = 0;
  WiFi.scanNetworks(true, false);
}

void wifiBrowseStart()
{
  wifiOriginalMode = WiFi.getMode();
  wifiBrowse = true;
  wifi_mode_t scanMode = wifiOriginalMode;
  if(scanMode == WIFI_MODE_NULL) scanMode = WIFI_STA;
  else if(scanMode == WIFI_AP) scanMode = WIFI_AP_STA;
  WiFi.mode(scanMode);
  wifiBrowseScan();
}

void wifiBrowseUpdate()
{
  if(!wifiBrowse) return;
  int result = WiFi.scanComplete();
  if(result == WIFI_SCAN_RUNNING || result == wifiScanCount) return;
  wifiScanCount = result;
  wifiVisibleCount = 0;
  if(result > 0)
  {
    for(int i = 0; i < result && wifiVisibleCount < ITEM_COUNT(wifiVisibleAPs); ++i)
      if(WiFi.SSID(i).length()) wifiVisibleAPs[wifiVisibleCount++] = i;
  }
  uint8_t total = wifiVisibleCount + 2;
  if(wifiSelected >= total) wifiSelected = total - 1;
  if(wifiSelected < wifiScroll) wifiScroll = wifiSelected;
  if(wifiSelected >= wifiScroll + 6) wifiScroll = wifiSelected - 5;
}

void wifiBrowseChoose()
{
  if(wifiSelected < wifiVisibleCount)
  {
    String selected = WiFi.SSID(wifiVisibleAPs[wifiSelected]);
    if(!selected.length() || selected.length() > 32) return;
    memcpy(wifiSSID, selected.c_str(), selected.length() + 1);
    wifiBrowseFinish();
    keyboardStartText("Wi-Fi Password", "", 63, wifiPasswordDone, true);
    return;
  }
  if(wifiSelected == wifiVisibleCount)
  {
    wifiBrowseScan();
    return;
  }
  wifiBrowseFinish();
  keyboardStartText("Wi-Fi SSID", "", 32, wifiSSIDDone);
}

void finishKeyboard(bool accept)
{
  if(wifiBrowse) wifiBrowseFinish();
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
  if(!setMemoryLabel(memorySlot, value, &memoryIdentity))
  {
    statusShow("Memory label not saved", "Memory changed or storage unavailable");
    return;
  }
  statusShow("Memory label saved", "Stored in extended label data");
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

void drawKeyLabel(uint8_t index, int x, int y, uint16_t color)
{
  const char *page = keyPages[characterPage];
  char label[5] = {0};
  size_t offset = 0;
  for(uint8_t i = 0; i < index; ++i) offset = utf8Next(page, offset);
  size_t end = utf8Next(page, offset);
  size_t bytes = end - offset;
  if(bytes > sizeof(label) - 1) bytes = sizeof(label) - 1;
  memcpy(label, page + offset, bytes);
  if(characterPage == 3)
    drawPersianText(label, x + 13, y, color);
  else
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
  size_t copyLength = KeyboardUtf8::safePrefix(source, textLimit);
  if(!KeyboardUtf8::valid(source))
  {
    statusShow("Invalid UTF-8 text", "Unsupported text sequence");
    return;
  }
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
  completion = nullptr;
  secretText = false;
  active = true;
  currentCmd = CMD_KEYBOARD;
  strncpy(titleText, "Select Wi-Fi Network", sizeof(titleText) - 1);
  titleText[sizeof(titleText) - 1] = '\0';
  wifiBrowseStart();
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
  char label[49] = {};
  getMemoryLabel(slot, label);
  memorySlot = slot;
  memoryIdentity = memory;
  keyboardStartText("Memory Station Name", label, 48, memoryNameDone);
}

void keyboardRotate(int16_t delta)
{
  if(!active || !delta) return;
  if(wifiBrowse)
  {
    wifiBrowseUpdate();
    int total = wifiVisibleCount + 2;
    int next = (int)wifiSelected + delta;
    while(next < 0) next += total;
    wifiSelected = (uint8_t)(next % total);
    if(wifiSelected < wifiScroll) wifiScroll = wifiSelected;
    if(wifiSelected >= wifiScroll + 6) wifiScroll = wifiSelected - 5;
    return;
  }
  selectedKey = (selectedKey + KEY_COUNT + (delta % KEY_COUNT)) % KEY_COUNT;
}

void keyboardClick(bool shortPress)
{
  if(!active) return;
  if(wifiBrowse)
  {
    if(!shortPress)
    {
      wifiBrowseFinish();
      active = false;
      currentCmd = CMD_NONE;
      statusShow("Wi-Fi selection cancelled");
      return;
    }
    wifiBrowseUpdate();
    if(wifiScanCount == -1)
    {
      statusShow("Wi-Fi scan in progress");
      return;
    }
    wifiBrowseChoose();
    return;
  }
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
        size_t previous = utf8Previous(textBuffer, cursor);
        memmove(textBuffer + previous, textBuffer + cursor, strlen(textBuffer + cursor) + 1);
        cursor = previous;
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

static void drawKeyboardLabel(const char *text, int x, int y, uint16_t color, const lgfx::IFont *font)
{
  const char *label = languageText(text);
  if(uiLanguageIdx == 1) drawPersianText(label, 312, y, color);
  else spr.drawString(label, x, y, font);
}

void drawKeyboard()
{
  spr.fillSprite(TH.bg);
  if(wifiBrowse)
  {
    wifiBrowseUpdate();
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(TH.menu_item);
    drawKeyboardLabel("Select Wi-Fi Network", 8, 3, TH.menu_item, FONT_SMALL);
    drawKeyboardLabel("2.4 GHz networks", 8, 19, TH.menu_item, FONT_DEFAULT);
    if(wifiScanCount == -1)
    {
      drawKeyboardLabel("Scanning nearby access points...", 10, 62, TH.menu_item, FONT_SMALL);
      spr.setTextDatum(TR_DATUM);
      drawKeyboardLabel("Hold: cancel", 10, 161, TH.menu_item, FONT_DEFAULT);
      return;
    }
    else if(wifiScanCount < 0)
      drawKeyboardLabel("Scan failed. Select Rescan.", 10, 43, TH.menu_item, FONT_SMALL);
    else if(!wifiVisibleCount)
      drawKeyboardLabel("No visible networks found.", 10, 43, TH.menu_item, FONT_SMALL);

    for(uint8_t row = 0; row < 6; ++row)
    {
      uint8_t index = wifiScroll + row;
      int y = 37 + row * 19;
      if(index >= wifiVisibleCount + 2) break;
      bool selected = wifiSelected == index;
      spr.fillRoundRect(5, y, 310, 17, 3, selected ? TH.menu_hl_bg : TH.menu_bg);
      spr.setTextColor(selected ? TH.menu_hl_text : TH.menu_item);
      char label[48] = {};
      if(index < wifiVisibleCount)
      {
        int ap = wifiVisibleAPs[index];
        String ssid = WiFi.SSID(ap);
        snprintf(label, sizeof(label), "%s  %lddBm  CH%ld  %s",
                 ssid.c_str(), (long)WiFi.RSSI(ap), (long)WiFi.channel(ap),
                 WiFi.encryptionType(ap) == WIFI_AUTH_OPEN ? (uiLanguageIdx == 1 ? "باز" : "OPEN") : (uiLanguageIdx == 1 ? "قفل" : "LOCK"));
      }
      else if(index == wifiVisibleCount)
        strcpy(label, uiLanguageIdx == 1 ? "پویش دوباره شبکه‌ها" : "Rescan networks");
      else
        strcpy(label, uiLanguageIdx == 1 ? "ورود دستی نام شبکه..." : "Enter SSID manually...");
      if(uiLanguageIdx == 1) drawPersianText(label, 306, y + 3, selected ? TH.menu_hl_text : TH.menu_item);
      else spr.drawString(label, 10, y + 3, FONT_DEFAULT);
    }
    spr.setTextDatum(TR_DATUM);
    spr.setTextColor(TH.menu_item);
    drawKeyboardLabel("Turn: select  Press: choose  Hold: cancel", 8, 161, TH.menu_item, FONT_DEFAULT);
    return;
  }
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.menu_item);
  drawKeyboardLabel(titleText, 8, 3, TH.menu_item, FONT_SMALL);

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
  if(!secretText && !KeyboardUtf8::ascii(visible))
    drawPersianText(visible, 306, 33, TH.menu_item);
  else
    spr.drawString(visible, 12, 28, FONT_DEFAULT);
  if(cursor == strlen(textBuffer))
  {
    int cursorX = 302;
    if(!secretText && !KeyboardUtf8::ascii(visible))
    {
      cursorX = 306 - measurePersianText(visible);
      if(cursorX < 12) cursorX = 12;
    }
    spr.drawLine(cursorX, 26, cursorX, 40, TH.text_warn);
  }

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
      drawKeyLabel(index, x + 13, y + 11, selected ? TH.menu_hl_text : TH.menu_item);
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
  drawKeyboardLabel("Turn: select  Press: choose  Hold: cancel", 8, 161, TH.menu_item, FONT_DEFAULT);
}
