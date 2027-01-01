#include "Common.h"
#include "Storage.h"
#include "Themes.h"
#include "Utils.h"
#include "Menu.h"
#include "Draw.h"
#include "Language.h"
#include <LittleFS.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <qrcode.h>

static void displayQRCode(esp_qrcode_handle_t qrcode)
{
  const int size = esp_qrcode_get_size(qrcode);
  const int scale = size > 28 ? 3 : 4;
  const int originX = 18;
  const int originY = 76;
  for(int y = 0; y < size; ++y)
    for(int x = 0; x < size; ++x)
      if(esp_qrcode_get_module(qrcode, x, y))
        spr.fillRect(originX + x * scale, originY + y * scale,
                     scale, scale, TH.text);
}

static void drawAboutText(const char *text, int x, int y, uint16_t color = TH.text)
{
  const char *label = languageText(text);
  if(uiLanguageIdx == 1) drawPersianText(label, 308, y, color);
  else
  {
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(color);
    spr.drawString(label, x, y, FONT_SMALL);
  }
}

static void drawAboutCommon(uint8_t page, uint8_t arrow)
{
  spr.fillSprite(TH.bg);
  spr.fillRoundRect(5, 5, 310, 31, 6, TH.menu_bg);
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.menu_hdr);
  spr.drawString(RECEIVER_DESC, 14, 11, FONT_SMALL);
  spr.setTextColor(TH.text);
  spr.drawString(getVersion(), 245, 11, FONT_SMALL);

  const char *pages[] = {"HELP", "PROJECT", "SYSTEM"};
  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(TH.text_muted);
  spr.drawString(pages[page % 3], 307, 43, FONT_SMALL);
  for(uint8_t i = 0; i < 3; ++i)
    spr.fillCircle(143 + i * 12, 226, 3, i == page ? TH.menu_hdr : TH.menu_border);

  if(arrow & 2) spr.fillTriangle(10, 17, 16, 11, 16, 23, TH.text_muted);
  if(arrow & 1) spr.fillTriangle(310, 17, 304, 11, 304, 23, TH.text_muted);
}

void drawAboutHelp(uint8_t arrow)
{
  drawAboutCommon(0, arrow);
  spr.fillRoundRect(10, 57, 118, 151, 6, TH.menu_bg);
  spr.drawRoundRect(10, 57, 118, 151, 6, TH.menu_border);
  esp_qrcode_config_t config = ESP_QRCODE_CONFIG_DEFAULT();
  config.display_func = displayQRCode;
  esp_qrcode_generate(&config, MANUAL_URL);

  spr.fillRoundRect(137, 57, 173, 151, 6, TH.menu_bg);
  spr.drawRoundRect(137, 57, 173, 151, 6, TH.menu_border);
  drawAboutText("Scan the QR code to read", 147, 76);
  drawAboutText("the User Manual.", 147, 94);
  drawAboutText("Click the encoder button", 147, 120);
  drawAboutText("to continue.", 147, 138);
  if(arrow)
  {
    drawAboutText("Rotate the encoder to see", 147, 164);
    drawAboutText("the next page.", 147, 182);
  }
  else
  {
    drawAboutText("Menu > Settings > About", 147, 174);
    drawAboutText("opens this screen again.", 147, 192);
  }
  spr.pushSprite(0, 0);
}

static void drawAboutSystem(uint8_t arrow)
{
  drawAboutCommon(2, arrow);
  spr.fillRoundRect(10, 57, 300, 151, 6, TH.menu_bg);
  spr.drawRoundRect(10, 57, 300, 151, 6, TH.menu_border);

  char line[112];
  const int y[] = {68, 91, 114, 137, 160, 183};
  snprintf(line, sizeof(line), "CPU  %s r%i  |  %lu MHz",
           ESP.getChipModel(), ESP.getChipRevision(), ESP.getCpuFreqMHz());
  drawAboutText(line, 20, y[0]);
  snprintf(line, sizeof(line), "FLASH  %lu MB  |  APP FREE %lu KB",
           ESP.getFlashChipSize() / (1024U * 1024U),
           ESP.getFreeSketchSpace() / 1024U);
  drawAboutText(line, 20, y[1]);
  snprintf(line, sizeof(line), "FS  %lu KB total  |  %lu KB free",
           (unsigned long)LittleFS.totalBytes() / 1024U,
           (unsigned long)(LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024U);
  drawAboutText(line, 20, y[2]);

  nvs_stats_t stats;
  if(nvs_get_stats(STORAGE_PARTITION, &stats) == ESP_OK)
    snprintf(line, sizeof(line), "NVS  %u total  |  %u used  |  %u free",
             stats.total_entries, stats.used_entries, stats.free_entries);
  else
    snprintf(line, sizeof(line), "NVS  unavailable");
  drawAboutText(line, 20, y[3]);

  snprintf(line, sizeof(line), "RAM  %lu KB free  |  PSRAM %lu KB free",
           ESP.getFreeHeap() / 1024U, ESP.getFreePsram() / 1024U);
  drawAboutText(line, 20, y[4]);
  snprintf(line, sizeof(line), "DISPLAY ID  %06lX", (unsigned long)tft.getDisplayId());
  drawAboutText(line, 20, y[5]);

  spr.pushSprite(0, 0);
}

static void drawAboutAuthors(uint8_t arrow)
{
  drawAboutCommon(1, arrow);
  spr.fillRoundRect(10, 57, 300, 151, 6, TH.menu_bg);
  spr.drawRoundRect(10, 57, 300, 151, 6, TH.menu_border);
  drawAboutText(FIRMWARE_URL, 20, 72);
  drawAboutText(AUTHORS_LINE1, 20, 105);
  drawAboutText(AUTHORS_LINE2, 20, 126);
  drawAboutText(AUTHORS_LINE3, 20, 147);
  drawAboutText(AUTHORS_LINE4, 20, 168);
  spr.pushSprite(0, 0);
}

void drawAbout()
{
  switch(doAbout(0))
  {
    case 0: drawAboutHelp(1); break;
    case 1: drawAboutAuthors(3); break;
    case 2: drawAboutSystem(2); break;
    default: break;
  }
}
