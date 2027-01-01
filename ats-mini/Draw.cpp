#include "Common.h"
#include "Themes.h"
#include "Storage.h"
#include "Utils.h"
#include "Menu.h"
#include "EIBI.h"
#include "BleMode.h"
#include "Draw.h"
#include "Keyboard.h"
#include "PersianText.h"
#include "PersianArabicFont.h"
#include "Language.h"

static bool containsUtf8(const char *text);

//
// Draw preferences write indicator
//
void drawSaveIndicator(int x, int y)
{
  if(prefsAreWritten() || switchThemeEditor())
  {
    // Draw preferences write request icon
    spr.fillRect(x+3, y+2, 3, 5, TH.save_icon);
    spr.fillTriangle(x+1, y+7, x+7, y+7, x+4, y+10, TH.save_icon);
    spr.drawLine(x, y+12, x, y+13, TH.save_icon);
    spr.drawLine(x, y+13, x+8, y+13, TH.save_icon);
    spr.drawLine(x+8, y+13, x+8, y+12, TH.save_icon);
  }
}

//
// Draw Bluetooth indicator
//
void drawBleIndicator(int x, int y)
{
  int8_t status = getBleStatus();

  // If need to draw BLE icon...
  if(status || switchThemeEditor())
  {
    uint16_t color = (status>0) ? TH.rf_icon_conn : TH.rf_icon;

    // For the editor, alternate between BLE states every ~8 seconds
    if(switchThemeEditor())
      color = millis()&0x2000? TH.rf_icon_conn : TH.rf_icon;

    spr.drawLine(x+3, y+1, x+3, y+13, color);
    spr.drawLine(x+3, y+1, x+6, y+4, color);
    spr.drawLine(x+6, y+4, x, y+10, color);
    spr.drawLine(x, y+4, x+6, y+10, color);
    spr.drawLine(x+6, y+10, x+3, y+13, color);
  }
}

//
// Draw WiFi indicator
//
void drawWiFiIndicator(int x, int y)
{
  int8_t status = getWiFiStatus();

  // If need to draw WiFi icon...
  if(status || switchThemeEditor())
  {
    uint16_t color = (status>0) ? TH.rf_icon_conn : TH.rf_icon;

    // For the editor, alternate between WiFi states every ~8 seconds
    if(switchThemeEditor())
      color = millis()&0x2000? TH.rf_icon_conn : TH.rf_icon;

    spr.fillArc(x, 15+y, 14, 13, 240, 300, color);
    spr.fillArc(x, 15+y, 9, 8, 240, 300, color);
    spr.fillArc(x, 15+y, 4, 3, 240, 300, color);
  }
}

//
// Draw operation status
//
bool drawStatus(int x, int y)
{
  if(statusLines[0][0] || statusLines[1][0])
  {
    // Draw two lines of operation status
    if(uiLanguageIdx == 1)
    {
      drawPersianText(languageText(statusLines[0]), DISPLAY_WIDTH - 8, y, TH.rds_text);
      drawPersianText(languageText(statusLines[1]), DISPLAY_WIDTH - 8, y + 17, TH.rds_text);
    }
    else
    {
      spr.setTextDatum(TC_DATUM);
      spr.setTextColor(TH.rds_text);
      spr.drawString(statusLines[0], x, y, FONT_SMALL);
      spr.drawString(statusLines[1], x, y+17, FONT_SMALL);
    }
    return(true);
  }

  return(false);
}

static void drawTextBox(const char *text)
{
  const int left = MENU_OFFSET_X + MENU_WIDTH + 2;
  const int width = 176;
  spr.fillSmoothRoundRect(left + 1, RDS_OFFSET_Y - 2, width - 2, 26, 4, TH.menu_bg);
  if(uiLanguageIdx == 1)
    drawPersianText(languageText(text), left + width - 8, RDS_OFFSET_Y, TH.menu_item);
  else
  {
    spr.setTextDatum(TC_DATUM);
    spr.setTextColor(TH.menu_item);
    spr.drawString(text, left + width / 2, RDS_OFFSET_Y, FONT_LARGE);
  }
  spr.drawRoundRect(left, RDS_OFFSET_Y - 3, width, 28, 4, TH.menu_border);
}

//
// Draw zoomed menu item
//
void drawZoomedMenu(const char *text)
{
  if(!zoomMenu) return;
  drawTextBox(text);
}

//
// Show overlay message in large letters
//
void drawMessage(const char *msg)
{
  if(sleepOn()) return;

  drawTextBox(msg);
  spr.pushSprite(0, 0);
}

//
// Draw band and mode indicators
//
void drawBandAndMode(const char *band, const char *mode, int x, int y)
{
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(TH.band_text);
  uint16_t band_width = spr.drawString(band, x, y);

  const int modeX = x + band_width / 2 + 8;
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.mode_text);
  uint16_t mode_width = spr.textWidth(mode, FONT_SMALL);
  // Filled compact badges visually separate modulation and active VFO.
  spr.fillRoundRect(modeX, y + 7, mode_width + 8, 17, 4, TH.box_bg);
  spr.drawRoundRect(modeX, y + 7, mode_width + 8, 17, 4, TH.mode_border);
  spr.drawString(mode, modeX + 4, y + 8, FONT_SMALL);

  int vfoX = modeX + mode_width + 12;
  spr.fillRoundRect(vfoX, y + 7, 17, 17, 4, TH.box_bg);
  spr.drawRoundRect(vfoX, y + 7, 17, 17, 4, TH.mode_border);
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(TH.band_text);
  spr.drawString(vfoIdx ? "B" : "A", vfoX + 9, y + 8, FONT_SMALL);
}

//
// Draw radio text
//
void drawRadioText(int y, int ymax)
{
  const char *rt = getRadioText();

  // Draw potentially multi-line radio text
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(TH.rds_text);
  for(; *rt && (y<ymax) ; y+=17, rt+=strlen(rt)+1)
  {
    if(containsUtf8(rt)) drawPersianTextCentered(rt, 160, y, TH.rds_text);
    else spr.drawString(rt, 160, y, FONT_SMALL);
  }

  // Show program info if we have it and there is enough space
  if((y<ymax) && *getProgramInfo())
  {
    if(containsUtf8(getProgramInfo())) drawPersianTextCentered(getProgramInfo(), 160, y, TH.rds_text);
    else spr.drawString(getProgramInfo(), 160, y, FONT_SMALL);
  }
}

//
// Draw frequency
//
void drawFrequency(uint32_t freq, int x, int y, int ux, int uy, uint8_t hl)
{
  struct Line { int x, y, w; };

  const Line hlDigitsFM[] =
  {
    { x - 30 - 32 * 0 -  0, y + 28, 27 }, //         .01
    { x - 30 - 32 * 0 - 16, y + 28, 27 + 16 }, //    .05
    { x - 30 - 32 * 1 -  0, y + 28, 27 }, //         .10
    { x - 30 - 32 * 1 - 22, y + 28, 27 + 22 }, //    .50
    { x - 30 - 32 * 2 - 12, y + 28, 27 }, //        1.00
    { x - 30 - 32 * 2 - 28, y + 28, 27 + 16 }, //   5.00
    { x - 30 - 32 * 3 - 12, y + 28, 27 }, //       10.00
    { x - 30 - 32 * 3 - 28, y + 28, 27 + 16 }, //  50.00
    { x - 30 - 32 * 4 +  4, y + 28, 11 }, //      100.00
  };

  const Line hlDigitsAMSSB[] =
  {
    { x + 12 + 14 * 2 -  0, y + 28, 12 }, //           .001
    { x + 12 + 14 * 2 -  7, y + 28, 12 + 7 }, //       .005
    { x + 12 + 14 * 1 -  0, y + 28, 12 }, //           .010
    { x + 12 + 14 * 1 -  7, y + 28, 12 + 7 }, //       .050
    { x + 12 + 14 * 0 -  0, y + 28, 12 }, //           .100
    { x + 12 + 14 * 0 - 11, y + 28, 12 + 11 }, //      .500
    { x - 30 - 32 * 0 -  0, y + 28, 27 }, //          1.000
    { x - 30 - 32 * 0 - 16, y + 28, 27 + 16 }, //     5.000
    { x - 30 - 32 * 1 -  0, y + 28, 27 }, //         10.000
    { x - 30 - 32 * 1 - 16, y + 28, 27 + 16 }, //    50.000
    { x - 30 - 32 * 2 -  0, y + 28, 27 }, //        100.000
    { x - 30 - 32 * 2 - 16, y + 28, 27 + 16 }, //   500.000
    { x - 30 - 32 * 3 -  0, y + 28, 27 }, //       1000.000
    { x - 30 - 32 * 3 - 16, y + 28, 27 + 16 }, //  5000.000
    { x - 30 - 32 * 4 -  0, y + 28, 27 }, //      10000.000
  };

  // Top bit specifies if the digit selector is on
  bool selectOn = hl & 0x80;
  const struct Line *li;

  // Lower 7 bits specify the selected digit
  hl &= 0x7F;

  spr.setTextDatum(MR_DATUM);
  spr.setTextColor(TH.freq_text);

  if(currentMode==FM)
  {
    // Determine where underscore is located
    li = hl<ITEM_COUNT(hlDigitsFM)? &hlDigitsFM[hl] : 0;

    // FM frequency
    spr.drawFloat(freq/1000000.0, 2, x, y, FONT_DIGITS);
    spr.setTextDatum(L_BASELINE);
    spr.setTextColor(TH.funit_text);
    // Orbitron's M/H extend 17 pixels above the baseline.
    spr.drawString("MHz", ux, uy + 17);
  }
  else
  {
    // Determine where underscore is located
    li = hl<ITEM_COUNT(hlDigitsAMSSB)? &hlDigitsAMSSB[hl] : 0;

    if(isSSB())
    {
      // SSB frequency
      char text[32];
      sprintf(text, "%3.3lu", freq / 1000);
      spr.drawString(text, x, y, FONT_DIGITS);
      spr.setTextDatum(ML_DATUM);
      sprintf(text, ".%3.3lu", freq % 1000);
      spr.drawString(text, 4+x, 17+y, FONT_LARGE);
    }
    else
    {
      // AM frequency
      spr.drawNumber(freq / 1000, x, y, FONT_DIGITS);
      spr.setTextDatum(ML_DATUM);
      spr.drawString(".000", 4+x, 17+y, FONT_LARGE);
    }

    // SSB/AM frequencies are measured in kHz
    spr.setTextDatum(L_BASELINE);
    spr.setTextColor(TH.funit_text);
    // The lowercase k extends 19 pixels above the baseline.
    spr.drawString("kHz", ux, uy + 19);
  }

  // If drawing an underscore...
  if(li)
  {
    if(selectOn)
    {
      spr.fillRoundRect(li->x + 1, li->y - 1, li->w - 2, 3, 1, TH.freq_hl_sel);
      spr.fillTriangle(li->x, li->y, li->x + 2, li->y - 2, li->x + 2, li->y + 2, TH.freq_hl_sel);
      spr.fillTriangle(li->x + li->w - 1, li->y, li->x + li->w - 3, li->y - 2, li->x + li->w - 3, li->y + 2, TH.freq_hl_sel);
    }
    else
    {
      spr.fillRoundRect(li->x, li->y - 1, li->w, 3, 1, TH.freq_hl);
    }
  }
}

//
// Draw tuner scale
//
void drawScale(uint32_t freq)
{
  // Scale pointer
  spr.fillTriangle(156, 120, 160, 130, 164, 120, TH.scale_pointer);
  spr.drawLine(160, 130, 160, 169, TH.scale_pointer);

  spr.setTextDatum(MC_DATUM);
  spr.setTextColor(TH.scale_text);

  // Extra frequencies to draw outside the screen boundaries
  // (ensures frequency numbers don't disappear at the edges)
  int16_t slack = 3;

  // Scale offset
  const uint32_t step = currentMode == FM ? 100000 : 10000;
  int16_t offset = (uint64_t)(freq % step) * 8 / step + slack * 8;

  // Start drawing frequencies from the left
  int64_t tickFreq = ((int64_t)(freq / step) - 20 - slack) * step;

  // Get band edges
  const Band *band = getCurrentBand();
  uint32_t minFreq = band->minimumFreq;
  uint32_t maxFreq = band->maximumFreq;

  for(int i=0 ; i<(slack + 41 + slack) ; i++, tickFreq+=step)
  {
    int16_t x = i * 8 - offset;
    if(tickFreq >= minFreq && tickFreq <= maxFreq)
    {
      uint16_t lineColor = (i==20) && (!offset || (!(tickFreq % (5 * step)) && offset==1))?
        TH.scale_pointer : TH.scale_line;

      if((tickFreq % (10 * step)) == 0)
      {
        spr.drawLine(x, 169, x, 150, lineColor);
        spr.drawLine(x + 1, 169, x + 1, 150, lineColor);
        if(currentMode == FM)
          spr.drawFloat(tickFreq / 1000000.0, 1, x, 140, FONT_SMALL);
        else if(tickFreq >= 1000000)
          spr.drawFloat(tickFreq / 1000000.0, 3, x, 140, FONT_SMALL);
        else
          spr.drawNumber(tickFreq / 1000, x, 140, FONT_SMALL);
      }
      else if((tickFreq % (5 * step)) == 0 && (tickFreq % (10 * step)) != 0)
      {
        spr.drawLine(x, 169, x, 155, lineColor);
        spr.drawLine(x + 1, 169, x + 1, 155, lineColor);
      }
      else
      {
        spr.drawLine(x, 169, x, 160, lineColor);
      }
    }
  }
}

//
// Draw S-meter
//
void drawSMeter(int strength, int x, int y)
{
  spr.drawTriangle(x + 1, y + 1, x + 11, y + 1, x + 6, y + 6, TH.smeter_icon);
  spr.drawLine(x + 6, y + 1, x + 6, y + 14, TH.smeter_icon);

  for(int i=0 ; i<17 ; i++)
  {
    if(i<10 && i<strength)
      spr.fillRect(15+x + (i*4), 2+y, 2, 12, TH.smeter_bar);
    else if(i<strength)
      spr.fillRect(15+x + (i*4), 2+y, 2, 12, TH.smeter_bar_plus);
    else
      spr.fillRect(15+x + (i*4), 2+y, 2, 12, TH.smeter_bar_empty);
  }
}

//
// Draw stereo indicator
//
void drawStereoIndicator(int x, int y, bool stereo)
{
  if(stereo)
  {
    // Split S-meter into two rows
    spr.fillRect(15 + x, 7 + y, 4 * 17 - 2, 2, TH.bg);
  }
  // Add an "else" statement here to draw a mono indicator
}

//
// Draw RDS station name (also CB channel, etc)
//
static bool containsUtf8(const char *text)
{
  if(!text) return false;
  const uint8_t *p = (const uint8_t *)text;
  while(*p)
  {
    uint32_t cp;
    const uint8_t first = *p++;
    if(first < 0x80) cp = first;
    else if(first >= 0xC2 && first <= 0xDF)
    {
      if((p[0] & 0xC0) != 0x80) return false;
      cp = ((uint32_t)(first & 0x1F) << 6) | (p[0] & 0x3F);
      ++p;
    }
    else if(first >= 0xE0 && first <= 0xEF)
    {
      if(!p[0] || !p[1] || (p[0] & 0xC0) != 0x80 || (p[1] & 0xC0) != 0x80)
        return false;
      cp = ((uint32_t)(first & 0x0F) << 12) |
           ((uint32_t)(p[0] & 0x3F) << 6) | (p[1] & 0x3F);
      p += 2;
      if(cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    }
    else if(first >= 0xF0 && first <= 0xF4)
    {
      if(!p[0] || !p[1] || !p[2] ||
         (p[0] & 0xC0) != 0x80 || (p[1] & 0xC0) != 0x80 ||
         (p[2] & 0xC0) != 0x80) return false;
      cp = ((uint32_t)(first & 0x07) << 18) |
           ((uint32_t)(p[0] & 0x3F) << 12) |
           ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
      p += 3;
      if(cp < 0x10000 || cp > 0x10FFFF) return false;
    }
    else return false;

    if((cp >= 0x0600 && cp <= 0x08FF) ||
       (cp >= 0xFB50 && cp <= 0xFDFF) ||
       (cp >= 0xFE70 && cp <= 0xFEFF))
      return true;
  }
  return false;
}

bool drawPersianTextCentered(const char *text, int x, int y, uint16_t color)
{
  static char shaped[1025];
  static char visual[1025];
  if(!PersianText::shape(text, shaped, sizeof(shaped)) ||
     !PersianText::visualOrder(shaped, visual, sizeof(visual)))
    return false;
  const float oldSizeX = spr.getTextSizeX();
  const float oldSizeY = spr.getTextSizeY();
  spr.setTextSize(oldSizeX * 0.88f, oldSizeY * 0.88f);
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(color);
  spr.drawString(visual, x, y, persianArabicFont());
  spr.setTextSize(oldSizeX, oldSizeY);
  return true;
}

void drawStationName(const char *name, int x, int y)
{
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(TH.rds_text);
  if(containsUtf8(name)) drawPersianTextCentered(name, x, y, TH.rds_text);
  else spr.drawString(name, x, y, FONT_LARGE);
}

//
// Draw long (EIBI) station name
//
void drawLongStationName(const char *name, int x, int y)
{
  const bool rtlText = containsUtf8(name);
  int width = rtlText ? measurePersianText(name) : spr.textWidth(name, FONT_SMALL);
  spr.setTextColor(TH.rds_text);

  if((x + width) >= 320)
  {
    if(rtlText) drawPersianText(name, 318, y, TH.rds_text);
    else
    {
      spr.setTextDatum(TL_DATUM);
      spr.drawString(name, x, y, FONT_SMALL);
    }
  }
  else if(width <= 60)
  {
    if(rtlText) drawPersianTextCentered(name, x + (320 - x) / 3, y, TH.rds_text);
    else
    {
      spr.setTextDatum(TC_DATUM);
      spr.drawString(name, x + (320 - x) / 3, y, FONT_SMALL);
    }
  }
  else
  {
    if(rtlText) drawPersianTextCentered(name, x + (320 - x + width) / 4, y, TH.rds_text);
    else
    {
      spr.setTextDatum(TC_DATUM);
      spr.drawString(name, x + (320 - x + width) / 4, y, FONT_SMALL);
    }
  }
}

//
// Draw scan graphs
//
void drawScanGraphs(uint32_t freq)
{
  // The upper 12 pixels show recent repeated sweeps; the lower 30 pixels
  // retain the live RSSI/SNR trace and its frequency cursor.
  const uint32_t step = currentMode == FM ? 100000 : 10000;
  int16_t offset = (uint64_t)(freq % step) * 8 / step;
  int64_t tickFreq = ((int64_t)(freq / step) - 20) * step;

  const Band *band = getCurrentBand();
  uint32_t minFreq = band->minimumFreq;
  uint32_t maxFreq = band->maximumFreq;

  for(int i = 0; i < 41; i++, tickFreq += step)
  {
    int16_t x = i * 8 - offset;
    if(tickFreq < minFreq || tickFreq > maxFreq) continue;

    if((tickFreq % (5 * step)) == 0)
      for(int y = 0; y < 30; y += 2)
        spr.drawPixel(x, 169 - y, TH.scan_grid);

    if((tickFreq + step) <= maxFreq)
    {
      for(int xd = x; xd < x + 8; xd += 2)
      {
        spr.drawPixel(xd, 169 - 28, TH.scan_grid);
        spr.drawPixel(xd, 169 - 20, TH.scan_grid);
        spr.drawPixel(xd, 169 - 10, TH.scan_grid);
        spr.drawPixel(xd, 169, TH.scan_grid);
      }
      int snr1 = 28 * scanGetSNR(tickFreq);
      int snr2 = 28 * scanGetSNR(tickFreq + step);
      spr.drawLine(x, 169 - snr1, x + 8, 169 - snr2, TH.scan_snr);
      int rssi1 = 28 * scanGetRSSI(tickFreq);
      int rssi2 = 28 * scanGetRSSI(tickFreq + step);
      spr.drawLine(x, 169 - rssi1, x + 8, 169 - rssi2, TH.scan_rssi);

      if(scanIsPeak(tickFreq))
        spr.fillTriangle(x + 1, 169 - rssi1 - 5, x + 7, 169 - rssi1 - 5,
                         x + 4, 169 - rssi1, TH.scale_pointer);
    }
  }

  // Draw only rows with the same frequency window as the latest sweep. This
  // prevents a waterfall from comparing unrelated frequency bins after retuning.
  uint32_t windowStart = 0, windowStep = 0;
  uint8_t rowBuffer[200];
  if(scanWaterfallRead(0, &windowStart, &windowStep, rowBuffer, 1))
  {
    const uint8_t rows = scanWaterfallCount();
    for(uint8_t age = rows; age > 0; --age)
    {
      uint32_t rowStart = 0, rowStep = 0;
      const uint16_t count = scanWaterfallRead(age - 1, &rowStart, &rowStep,
                                               rowBuffer, sizeof(rowBuffer));
      if(!count || rowStart != windowStart || rowStep != windowStep) continue;
      const int y = 139 - (age - 1);
      for(uint16_t i = 0; i < count; ++i)
      {
        const int x = count > 1 ? (int)((uint32_t)i * (DISPLAY_WIDTH - 1) / (count - 1)) : DISPLAY_WIDTH / 2;
        const uint8_t level = rowBuffer[i];
        const uint16_t color = level >= 25 ? TH.scan_rssi
                              : level >= 12 ? TH.scan_snr : TH.scan_grid;
        spr.drawPixel(x, y, color);
      }
    }
  }

  spr.fillTriangle(156, 136, 160, 140, 164, 136, TH.scale_pointer);
  spr.drawLine(160, 140, 160, 169, TH.scale_pointer);
}

// Context-aware advice based only on the receiver's current mode and telemetry.
void drawSignalCoach()
{
  const bool persian = uiLanguageIdx == 1;
  const bool sw = getCurrentBand()->bandType == SW_BAND_TYPE;
  const char *titleEn = "Signal Coach";
  const char *titleFa = "راهنمای دریافت";
  const char *line1En = "Keep antenna position stable while comparing.";
  const char *line2En = "RSSI is level; SNR is signal quality vs noise.";
  const char *line3En = "Try one change at a time and compare again.";
  const char *line1Fa = "جای آنتن را ثابت نگه دار";
  const char *line2Fa = "RSSI قدرت؛ SNR کیفیت سیگنال است";
  const char *line3Fa = "هر بار یک تنظیم را تغییر بده";

  if(isSSB())
  {
    line1En = "For SSB, tune slowly until speech sounds natural.";
    line2En = "A narrow filter can reduce adjacent-channel noise.";
    line3En = "USB/LSB selection depends on the station and band.";
    line1Fa = "در SSB آرام تنظیم کن";
    line2Fa = "فیلتر باریک، تداخل را کم می‌کند";
    line3Fa = "USB یا LSB را درست انتخاب کن";
  }
  else if(currentMode == FM)
  {
    line1En = "For FM, keep the telescopic antenna upright.";
    line2En = "Move away from chargers and switching power supplies.";
    line3En = "Check RDS or station audio; RSSI alone is not proof.";
    line1Fa = "آنتن FM را عمودی نگه دار";
    line2Fa = "از شارژر و منابع نویز دور شو";
    line3Fa = "صدای ایستگاه را هم بررسی کن";
  }
  else if(sw)
  {
    if(snr < 6)
    {
      line1En = "Low SNR: try a narrower AM bandwidth.";
      line2En = "Move the wire antenna away from indoor electronics.";
      line3En = "Recheck at the same frequency after each change.";
      line1Fa = "SNR پایین: پهنای باند AM را کمتر کن";
      line2Fa = "آنتن سیمی را از وسایل الکترونیکی دور کن";
      line3Fa = "پس از هر تغییر، همان فرکانس را دوباره بسنج";
    }
    else if(rssi < 18)
    {
      line1En = "Low received level: inspect antenna connection.";
      line2En = "Try a higher or clearer antenna position.";
      line3En = "Compare RSSI and SNR, not RSSI alone.";
      line1Fa = "سطح دریافت پایین: اتصال آنتن را بسنج";
      line2Fa = "جای بلندتر و خلوت‌تر را امتحان کن";
      line3Fa = "RSSI و SNR را با هم مقایسه کن";
    }
    else
    {
      line1En = "Shortwave AM: note frequency, time and station ID.";
      line2En = "A stable SNR is more useful than a brief RSSI peak.";
      line3En = "Repeat the observation later to confirm reception.";
      line1Fa = "فرکانس، زمان و شناسه را ثبت کن";
      line2Fa = "SNR پایدار از جهش RSSI مفیدتر است";
      line3Fa = "دریافت را در زمان دیگری دوباره بررسی کن";
    }
  }

  spr.fillRect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT, TH.bg);
  spr.drawRoundRect(5, 5, DISPLAY_WIDTH - 10, DISPLAY_HEIGHT - 10, 7, TH.menu_border);
  spr.fillRoundRect(8, 8, DISPLAY_WIDTH - 16, 29, 4, TH.menu_bg);
  spr.setTextColor(TH.menu_hdr);
  if(persian) drawPersianTextCentered(titleFa, 160, 18, TH.menu_hdr);
  else
  {
    spr.setTextDatum(MC_DATUM);
    spr.drawString(titleEn, 160, 18, FONT_SMALL);
  }

  char telemetry[48];
  snprintf(telemetry, sizeof(telemetry), "%lu kHz   RSSI %u   SNR %u",
           (unsigned long)(currentFrequency / 1000), (unsigned)rssi, (unsigned)snr);
  spr.setTextDatum(MC_DATUM);
  spr.setTextColor(TH.menu_param);
  spr.drawString(telemetry, 160, 52, FONT_SMALL);

  const char *linesEn[] = {line1En, line2En, line3En};
  const char *linesFa[] = {line1Fa, line2Fa, line3Fa};
  for(uint8_t i = 0; i < 3; ++i)
  {
    const int y = 78 + i * 22;
    spr.fillCircle(17, y + 4, 2, TH.menu_param);
    if(persian) drawPersianText(linesFa[i], 302, y, TH.menu_item);
    else
    {
      spr.setTextDatum(ML_DATUM);
      spr.setTextColor(TH.menu_item);
      spr.drawString(linesEn[i], 27, y, FONT_SMALL);
    }
  }

  spr.drawLine(14, 146, 306, 146, TH.menu_border);
  if(persian) drawPersianTextCentered("راهنما بر پایه داده زنده گیرنده است", 160, 153, TH.menu_hdr);
  else
  {
    spr.setTextDatum(MC_DATUM);
    spr.setTextColor(TH.menu_hdr);
    spr.drawString("Advice only; no automatic tuning is applied.", 160, 153, FONT_SMALL);
  }
}

//
// Draw screen according to given command
//
// Compact bilingual learning cards for the receiver's 320x170 display.
void drawLearningMode(uint8_t lesson)
{
  static const char *const titlesEn[] = {
    "Shortwave (SW)", "AM reception", "SSB: USB / LSB",
    "Bandwidth", "RSSI and SNR", "DX listening"
  };
  static const char *const titlesFa[] = {
    "موج کوتاه", "دریافت AM", "مدولاسیون SSB",
    "پهنای باند", "قدرت و کیفیت", "شنود دوربرد"
  };
  static const char *const linesEn[][3] = {
    {"2.3-30 MHz carries distant broadcasts", "Try 5-10 kHz scan steps", "Use a long wire away from noise"},
    {"AM carries audio in signal amplitude", "Start with 5-10 kHz bandwidth", "Fine tune for the clearest audio"},
    {"USB and LSB are sideband modes", "Voice sounds wrong when off frequency", "Adjust BFO slowly until natural"},
    {"Narrow filters reduce adjacent noise", "Too narrow removes audio detail", "Match bandwidth to signal quality"},
    {"RSSI estimates received signal level", "SNR compares signal against noise", "Clear audio depends on SNR too"},
    {"Log frequency, mode, time and ID", "Compare repeat receptions using UTC", "Confirm station identity independently"}
  };
  static const char *const linesFa[][3] = {
    {"۲٫۳ تا ۳۰ MHz، پخش‌های دوربرد", "گام جست‌وجو: ۵ یا ۱۰ kHz", "سیم بلند، دور از منابع نویز"},
    {"در AM صدا روی دامنه موج است", "با پهنای باند ۵ تا ۱۰ kHz شروع کن", "برای صدای واضح، آرام تنظیم کن"},
    {"USB و LSB دو باند جانبی‌اند", "خطای فرکانس، صدا را خراب می‌کند", "BFO را آرام تنظیم کن تا صدا طبیعی شود"},
    {"فیلتر باریک، نویز مجاور را کم می‌کند", "باریکی زیاد، جزئیات صدا را می‌گیرد", "پهنای باند را با سیگنال هماهنگ کن"},
    {"RSSI سطح سیگنال دریافتی را می‌سنجد", "SNR نسبت سیگنال به نویز است", "وضوح صدا به SNR هم وابسته است"},
    {"فرکانس، مد، زمان و شناسه را ثبت کن", "دریافت‌های تکراری را با UTC بسنج", "شناسه ایستگاه را جداگانه تأیید کن"}
  };
  const uint8_t index = lesson % ITEM_COUNT(titlesEn);
  const bool persian = uiLanguageIdx == 1;

  spr.fillRect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT, TH.bg);
  spr.drawRoundRect(5, 5, DISPLAY_WIDTH - 10, DISPLAY_HEIGHT - 10, 7, TH.menu_border);
  spr.fillRoundRect(8, 8, DISPLAY_WIDTH - 16, 28, 4, TH.menu_bg);

  char counter[20];
  snprintf(counter, sizeof(counter), "%u / %u", (unsigned)(index + 1),
           (unsigned)ITEM_COUNT(titlesEn));
  spr.setTextColor(TH.menu_item);
  spr.setTextDatum(TR_DATUM);
  spr.drawString(counter, 305, 17, FONT_DEFAULT);

  if(persian) drawPersianTextCentered(titlesFa[index], 160, 18, TH.menu_hdr);
  else
  {
    spr.setTextColor(TH.menu_hdr);
    spr.setTextDatum(MC_DATUM);
    spr.drawString(titlesEn[index], 160, 18, FONT_SMALL);
  }

  spr.drawLine(14, 42, 306, 42, TH.menu_border);
  for(uint8_t row = 0; row < 3; ++row)
  {
    const int y = 57 + row * 27;
    spr.fillCircle(18, y + 3, 2, TH.menu_param);
    if(persian) drawPersianText(linesFa[index][row], 300, y, TH.menu_item);
    else
    {
      spr.setTextColor(TH.menu_item);
      spr.setTextDatum(ML_DATUM);
      spr.drawString(linesEn[index][row], 27, y, FONT_SMALL);
    }
  }

  spr.drawLine(14, 139, 306, 139, TH.menu_border);
  const char *hint = persian
    ? "چرخش: درس | فشار: بعدی | نگه‌دار: خروج"
    : "Turn: topic   Click: next   Hold: exit";
  if(persian) drawPersianTextCentered(hint, 160, 148, TH.menu_hdr);
  else
  {
    spr.setTextColor(TH.menu_hdr);
    spr.setTextDatum(MC_DATUM);
    spr.drawString(hint, 160, 148, FONT_DEFAULT);
  }
}


static const char *eibiFilterFieldName(uint8_t field)
{
  static const char *const names[] =
  {"All fields", "Station", "Country", "Language", "Target", "Days", "TX site", "Frequency", "Persistence"};
  return field < ITEM_COUNT(names) ? names[field] : names[0];
}

void drawEiBiGuide()
{
  const bool persian = uiLanguageIdx == 1;
  spr.fillSprite(TH.bg);
  spr.fillRect(0, 0, DISPLAY_WIDTH, 24, TH.menu_bg);
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.menu_hdr);
  if(persian) drawPersianText("راهنمای ایستگاه‌های EiBi", 306, 5, TH.menu_hdr);
  else spr.drawString("EiBi Station Explorer", 12, 5, FONT_LARGE);

  const size_t count = eibiFullFilteredCount();
  const size_t selected = eibiGuideIndex();
  char line[88];
  snprintf(line, sizeof(line), "%u / %u", (unsigned)(count ? selected + 1 : 0), (unsigned)count);
  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(TH.text_muted);
  spr.drawString(line, 308, 7, FONT_SMALL);

  // Three-row station browser. The selected station's metadata stays visible below.
  const size_t first = count > 3 && selected > 1 ? min(selected - 1, count - 3) : 0;
  for(uint8_t row = 0; row < 3; ++row)
  {
    const size_t index = first + row;
    if(index >= count) break;
    EiBiEntry item = {};
    if(!eibiFullFilteredRead(index, &item)) continue;
    const int y = 28 + row * 20;
    const bool active = index == selected;
    if(active) spr.fillRoundRect(8, y, 304, 18, 3, TH.menu_hl_bg);
    spr.setTextColor(active ? TH.menu_hl_text : TH.menu_item);
    spr.setTextDatum(TL_DATUM);
    snprintf(line, sizeof(line), "%lu.%lu kHz  %s",
             (unsigned long)(item.freq10 / 10),
             (unsigned long)(item.freq10 % 10), item.station);
    spr.drawString(line, 14, y + 2, FONT_SMALL);
    if(active) spr.fillCircle(304, y + 9, 3, TH.menu_param);
  }

  spr.drawLine(12, 91, 308, 91, TH.menu_border);
  EiBiEntry entry = {};
  const bool valid = count && eibiFullFilteredRead(selected, &entry);
  if(valid)
  {
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(TH.menu_hdr);
    snprintf(line, sizeof(line), "%s  |  %s", entry.country, entry.language);
    spr.drawString(line, 14, 96, FONT_SMALL);

    spr.setTextColor(TH.menu_item);
    snprintf(line, sizeof(line), "UTC %02u:%02u-%02u:%02u   Days %s",
             entry.startMinute / 60, entry.startMinute % 60,
             entry.endMinute / 60, entry.endMinute % 60, entry.days);
    spr.drawString(line, 14, 112, FONT_SMALL);

    snprintf(line, sizeof(line), "Target: %s   TX: %s", entry.target, entry.txSite);
    spr.drawString(line, 14, 127, FONT_SMALL);

    snprintf(line, sizeof(line), "Persistence: %s   %s-%s",
             entry.persistence[0] ? entry.persistence : "-",
             entry.startDate[0] ? entry.startDate : "--",
             entry.stopDate[0] ? entry.stopDate : "--");
    spr.drawString(line, 14, 142, FONT_SMALL);

    if(eibiFullIsReceived(&entry))
    {
      spr.fillCircle(17, 157, 4, 0x07E0);
      spr.setTextColor(0x07E0);
      if(persian) drawPersianText("سیگنال شناسایی شد", 300, 151, 0x07E0);
      else spr.drawString("SIGNAL DETECTED", 28, 151, FONT_SMALL);
    }
    else if(eibiFullIsOnAir(&entry))
    {
      spr.fillCircle(17, 157, 4, 0xFFE0);
      spr.setTextColor(0xFFE0);
      if(persian) drawPersianText("برنامه فعال، دریافت تأیید نشده", 300, 151, 0xFFE0);
      else spr.drawString("ON AIR - NOT CONFIRMED", 28, 151, FONT_SMALL);
    }
    else
    {
      spr.fillCircle(17, 157, 4, TH.menu_border);
      spr.setTextColor(TH.text_muted);
      if(persian) drawPersianText("اکنون خارج از زمان پخش", 300, 151, TH.text_muted);
      else spr.drawString("OFF AIR", 28, 151, FONT_SMALL);
    }
  }
  else
  {
    spr.setTextColor(TH.menu_item);
    spr.setTextDatum(MC_DATUM);
    if(persian) drawPersianTextCentered("رکوردی پیدا نشد", 160, 115, TH.menu_item);
    else spr.drawString("No matching EiBi entries", 160, 115, FONT_SMALL);
  }

  spr.drawLine(12, 165, 308, 165, TH.menu_border);
  spr.setTextDatum(MC_DATUM);
  spr.setTextColor(TH.text_muted);
  if(persian) drawPersianTextCentered("چرخش: مرور  |  فشار: تنظیم فرکانس  |  نگه‌داشتن: فیلتر", 160, 168, TH.text_muted);
  else spr.drawString("Turn: browse  |  Click: tune  |  Hold: filters", 160, 168, FONT_SMALL);
}

void drawEiBiFilter()
{
  const bool persian = uiLanguageIdx == 1;
  const uint8_t field = eibiGuideFilterField();
  const char *query = eibiFullFilterQueryForField(field);
  static const char *const fieldNamesFa[] =
  {"همه فیلدها", "نام ایستگاه", "کشور", "زبان", "مقصد پخش", "روزهای پخش", "محل فرستنده", "فرکانس", "ماندگاری"};
  spr.fillSprite(TH.bg);
  spr.fillRect(0, 0, DISPLAY_WIDTH, 25, TH.menu_bg);
  spr.setTextColor(TH.menu_hdr);
  if(persian) drawPersianText("جست‌وجو و فیلتر EiBi", 306, 5, TH.menu_hdr);
  else
  {
    spr.setTextDatum(TL_DATUM);
    spr.drawString("EiBi Search & Filters", 12, 6, FONT_LARGE);
  }
  spr.drawLine(12, 30, 308, 30, TH.menu_border);

  if(persian)
  {
    drawPersianText("فیلد مورد جست‌وجو", 304, 43, TH.menu_item);
    drawPersianText(fieldNamesFa[field < ITEM_COUNT(fieldNamesFa) ? field : 0], 304, 64, TH.menu_hdr);
    drawPersianText("عبارت جست‌وجو", 304, 91, TH.menu_item);
  }
  else
  {
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(TH.menu_item);
    spr.drawString("Filter field", 16, 43, FONT_SMALL);
    spr.setTextColor(TH.menu_hdr);
    spr.drawString(eibiFilterFieldName(field), 16, 64, FONT_LARGE);
    spr.setTextColor(TH.menu_item);
    spr.drawString("Search text", 16, 91, FONT_SMALL);
  }

  spr.fillRoundRect(10, 109, 300, 27, 4, TH.menu_bg);
  spr.drawRoundRect(10, 109, 300, 27, 4, TH.menu_border);
  if(query[0])
  {
    if(containsUtf8(query)) drawPersianText(query, 298, 115, TH.menu_hdr);
    else
    {
      spr.setTextDatum(TL_DATUM);
      spr.setTextColor(TH.menu_hdr);
      spr.drawString(query, 18, 115, FONT_SMALL);
    }
  }
  else if(persian) drawPersianText("بدون شرط", 298, 115, TH.text_muted);
  else
  {
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(TH.text_muted);
    spr.drawString("(empty: no condition)", 18, 115, FONT_SMALL);
  }

  char filterSummary[48];
  snprintf(filterSummary, sizeof(filterSummary), "%u / %u",
           eibiFullActiveFilterCount(), (unsigned)eibiFullFilteredCount());
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.menu_param);
  if(persian)
  {
    drawPersianText("فیلترهای فعال / نتایج", 304, 145, TH.menu_item);
    spr.drawString(filterSummary, 12, 146, FONT_SMALL);
  }
  else
  {
    spr.drawString("Active filters / matches", 16, 145, FONT_SMALL);
    spr.setTextDatum(TR_DATUM);
    spr.drawString(filterSummary, 304, 145, FONT_SMALL);
  }

  spr.drawLine(12, 164, 308, 164, TH.menu_border);
  if(persian) drawPersianTextCentered("چرخش: انتخاب فیلد  |  فشار: نوشتن  |  نگه‌داشتن: بازگشت", 160, 168, TH.text_muted);
  else
  {
    spr.setTextDatum(MC_DATUM);
    spr.setTextColor(TH.text_muted);
    spr.drawString("Turn: field  |  Click: type  |  Hold: back", 160, 168, FONT_SMALL);
  }
}


void drawHomeUI(uint8_t selected)
{
  static const char *const labelsEn[] = {"Radio", "Stations", "Signal", "Explore", "Memory", "Settings"};
  static const char *const labelsFa[] = {"رادیو", "ایستگاه‌ها", "سیگنال", "پویش", "حافظه", "تنظیمات"};
  static const char *const hintsEn[] = {"Receiver control", "EiBi directory", "Live signal tools", "Smart scan", "Saved frequencies", "Device setup"};
  static const char *const hintsFa[] = {"کنترل گیرنده", "فهرست جهانی EiBi", "ابزارهای دریافت", "پویش هوشمند", "فرکانس‌های ذخیره", "تنظیم دستگاه"};
  const uint16_t accent = TH.menu_param;
  spr.fillSprite(TH.bg);
  spr.fillRect(0, 0, 320, 25, TH.menu_bg);
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.menu_hdr);
  spr.drawString("AMIR EDITION", 12, 6, FONT_SMALL);
  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(TH.text_muted);
  char status[32];
  if(currentMode == FM)
    snprintf(status, sizeof(status), "%.2f MHz | R%u S%u",
             currentFrequency / 1000000.0f, (unsigned)rssi, (unsigned)snr);
  else
    snprintf(status, sizeof(status), "%lu kHz | R%u S%u",
             (unsigned long)(currentFrequency / 1000), (unsigned)rssi, (unsigned)snr);
  spr.drawString(status, 308, 6, FONT_SMALL);
  for(uint8_t i=0; i<6; ++i)
  {
    const int col=i%3, row=i/3, x=9+col*103, y=33+row*67;
    const bool active=i==selected;
    const uint16_t edge=active?accent:TH.menu_border;
    spr.fillRoundRect(x,y,96,59,7,active?TH.menu_hl_bg:TH.menu_bg);
    spr.drawRoundRect(x,y,96,59,7,edge);
    if(active) spr.fillRoundRect(x+4,y+5,3,49,1,accent);
    const int cx=x+48, cy=y+18;
    switch(i)
    {
      case 0:
        spr.drawCircle(cx,cy,10,edge); spr.drawCircle(cx,cy,3,edge);
        spr.drawLine(cx,cy-14,cx,cy-10,edge); spr.drawLine(cx-14,cy,cx-10,cy,edge);
        spr.drawLine(cx+10,cy,cx+14,cy,edge); break;
      case 1:
        spr.drawArc(cx,cy+4,12,12,205,335,edge); spr.drawLine(cx,cy-11,cx,cy+3,edge);
        spr.drawLine(cx,cy-11,cx+7,cy-4,edge); spr.drawLine(cx,cy-11,cx-7,cy-4,edge); break;
      case 2:
        spr.drawLine(cx-13,cy+5,cx-7,cy+5,edge); spr.drawLine(cx-7,cy+5,cx-2,cy-7,edge);
        spr.drawLine(cx-2,cy-7,cx+4,cy+8,edge); spr.drawLine(cx+4,cy+8,cx+9,cy-2,edge);
        spr.drawLine(cx+9,cy-2,cx+14,cy-2,edge); break;
      case 3:
        spr.drawCircle(cx,cy,10,edge); spr.drawLine(cx-7,cy+7,cx+7,cy-7,edge);
        spr.drawLine(cx+3,cy-7,cx+7,cy-7,edge); spr.drawLine(cx+7,cy-7,cx+7,cy-3,edge); break;
      case 4:
        spr.drawRoundRect(cx-10,cy-12,20,24,3,edge); spr.drawLine(cx-5,cy-5,cx+5,cy-5,edge);
        spr.drawLine(cx-5,cy,cx+5,cy,edge); spr.drawLine(cx-5,cy+5,cx+2,cy+5,edge); break;
      default:
        spr.drawCircle(cx,cy,10,edge); spr.drawCircle(cx,cy,3,edge);
        for(int a=0;a<8;++a)
        {
          const int dx=(a==0||a==4)?0:(a<4?7:-7);
          const int dy=(a==2||a==6)?0:((a<2||a>6)?-7:7);
          if(dx||dy) spr.drawLine(cx+dx,cy+dy,cx+dx*2/3,cy+dy*2/3,edge);
        }
        break;
    }
    const uint16_t tc=active?TH.menu_hl_text:TH.menu_item;
    spr.setTextDatum(TC_DATUM);
    if(uiLanguageIdx==1)
    {
      drawPersianTextCentered(labelsFa[i],cx,y+34,tc);
      drawPersianTextCentered(hintsFa[i],cx,y+47,active?TH.menu_hl_text:TH.text_muted);
    }
    else
    {
      spr.setTextColor(tc); spr.drawString(labelsEn[i],cx,y+32,FONT_SMALL);
      spr.setTextColor(active?TH.menu_hl_text:TH.text_muted);
      spr.drawString(hintsEn[i],cx,y+46,FONT_SMALL);
    }
  }
  spr.drawLine(10,168,310,168,TH.menu_border);
  spr.setTextDatum(MC_DATUM); spr.setTextColor(TH.text_muted);
  if(uiLanguageIdx==1)
    drawPersianTextCentered("چرخش: انتخاب   فشار: ورود   نگه‌داشتن: منوی کامل",
                            160,170,TH.text_muted);
  else
  {
    spr.setTextDatum(MC_DATUM);
    spr.setTextColor(TH.text_muted);
    spr.drawString("Turn: select   Click: open   Hold: full menu",
                   160,170,FONT_SMALL);
  }
}

void drawScreen()
{
  if(sleepOn()) return;

  // Clear screen buffer
  spr.fillSprite(TH.bg);

  if(currentCmd == CMD_HOME || currentCmd == CMD_NONE)
  {
    drawHomeUI(homeUiIndex());
    spr.pushSprite(0, 0);
    return;
  }

  // Full-screen on-device keyboard takes ownership of the display.
  if(keyboardActive())
  {
    drawKeyboard();
    spr.pushSprite(0, 0);
    return;
  }

  // Learning cards use the full display rather than the narrow sidebar.
  if(currentCmd == CMD_LEARN)
  {
    drawLearningMode(learningLessonIndex());
    spr.pushSprite(0, 0);
    return;
  }

  if(currentCmd == CMD_EIBI)
  {
    drawEiBiGuide();
    spr.pushSprite(0, 0);
    return;
  }
  if(currentCmd == CMD_EIBI_FILTER)
  {
    drawEiBiFilter();
    spr.pushSprite(0, 0);
    return;
  }

  // Context-aware signal advice owns the full display.
  if(currentCmd == CMD_COACH)
  {
    drawSignalCoach();
    spr.pushSprite(0, 0);
    return;
  }

  // About screen is a special case
  if(currentCmd==CMD_ABOUT)
  {
    drawAbout();
    return;
  }

  switch(uiLayoutIdx)
  {
    case UI_SMETER:
      drawLayoutSmeter();
      break;
    default:
      drawLayoutDefault();
      break;
  }

  spr.pushSprite(0, 0);
}


// Draw a prepared Persian/Arabic line using the bundled Unicode font.
 // The two fixed buffers avoid heap allocation and keep the radio UI predictable.
bool drawPersianText(const char *text, int x, int y, uint16_t color)
{
  static char shaped[1025];
  static char visual[1025];
  if(!PersianText::shape(text, shaped, sizeof(shaped)) ||
     !PersianText::visualOrder(shaped, visual, sizeof(visual)))
    return false;

  // Call sites pass the top-right anchor. MR_DATUM shifted short labels
  // upward and clipped headings at the top edge of the display.
  const float oldSizeX = spr.getTextSizeX();
  const float oldSizeY = spr.getTextSizeY();
  spr.setTextSize(oldSizeX * 0.88f, oldSizeY * 0.88f);
  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(color);
  spr.drawString(visual, x, y, persianArabicFont());
  spr.setTextSize(oldSizeX, oldSizeY);
  return true;
}

// Measure the same scaled visual string used by drawPersianText. This keeps
// station clipping and the RTL keyboard cursor aligned with the rendered text.
int measurePersianText(const char *text)
{
  static char shaped[1025];
  static char visual[1025];
  if(!PersianText::shape(text, shaped, sizeof(shaped)) ||
     !PersianText::visualOrder(shaped, visual, sizeof(visual)))
    return 0;
  const float oldSizeX = spr.getTextSizeX();
  const float oldSizeY = spr.getTextSizeY();
  spr.setTextSize(oldSizeX * 0.88f, oldSizeY * 0.88f);
  const int width = spr.textWidth(visual, persianArabicFont());
  spr.setTextSize(oldSizeX, oldSizeY);
  return width;
}
