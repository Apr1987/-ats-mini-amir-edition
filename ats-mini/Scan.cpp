#include "Common.h"
#include "Utils.h"
#include "Menu.h"
#include "Memories.h"
#include "Storage.h"

#include <stdio.h>
#include <string.h>
#include <Preferences.h>

#define SCAN_POINTS      200 // Number of frequencies to scan

struct ScanPoint
{
  uint8_t rssi;
  uint8_t snr;
};

static ScanPoint *scanData = nullptr;
static ScanPoint *scanWorkData = nullptr;

static bool scanDataReady = false;

// Keep the last complete sweep visible while the next sweep is in progress.
static uint32_t scanStartFreq; // Hz, committed graph
static uint32_t scanStep;      // Hz, committed graph
static uint16_t scanCount;
static uint8_t  scanMinRSSI;
static uint8_t  scanMaxRSSI;
static uint8_t  scanMinSNR;
static uint8_t  scanMaxSNR;
static uint32_t scanWorkStartFreq;
static uint16_t scanWorkCount;
static uint8_t  scanWorkMinRSSI;
static uint8_t  scanWorkMaxRSSI;
static uint8_t  scanWorkMinSNR;
static uint8_t  scanWorkMaxSNR;

// A compact history of completed local sweeps. Sample rows live in PSRAM;
// only small row metadata remains in internal RAM.
static constexpr uint8_t WATERFALL_ROWS = 12;
static uint8_t *waterfallData = nullptr;
static uint32_t waterfallStart[WATERFALL_ROWS] = {};
static uint32_t waterfallStep[WATERFALL_ROWS] = {};
static uint16_t waterfallLength[WATERFALL_ROWS] = {};
static uint8_t waterfallNext = 0;
static uint8_t waterfallUsed = 0;

static void waterfallStoreCurrentScan()
{
  if(!scanDataReady || !scanData || !scanCount || scanCount > SCAN_POINTS) return;
  if(!waterfallData)
    waterfallData = static_cast<uint8_t *>(ps_malloc(WATERFALL_ROWS * SCAN_POINTS));
  if(!waterfallData) return;

  uint8_t *row = waterfallData + (size_t)waterfallNext * SCAN_POINTS;
  for(uint16_t i = 0; i < scanCount; ++i) row[i] = scanData[i].rssi;
  waterfallStart[waterfallNext] = scanStartFreq;
  waterfallStep[waterfallNext] = scanStep;
  waterfallLength[waterfallNext] = scanCount;
  waterfallNext = (waterfallNext + 1) % WATERFALL_ROWS;
  if(waterfallUsed < WATERFALL_ROWS) ++waterfallUsed;
}

static inline uint8_t min(uint8_t a, uint8_t b) { return(a<b? a:b); }
static inline uint8_t max(uint8_t a, uint8_t b) { return(a>b? a:b); }

float scanGetRSSI(uint32_t freq)
{
  // Input frequency must be in range of existing data
  if(!scanDataReady || !scanStep || (freq<scanStartFreq) || ((freq-scanStartFreq)/scanStep>=scanCount))
    return(0.0);

  uint8_t result = scanData[(freq - scanStartFreq) / scanStep].rssi;
  return((result - scanMinRSSI) / (float)(scanMaxRSSI - scanMinRSSI + 1));
}

float scanGetSNR(uint32_t freq)
{
  // Input frequency must be in range of existing data
  if(!scanDataReady || !scanStep || (freq<scanStartFreq) || ((freq-scanStartFreq)/scanStep>=scanCount))
    return(0.0);

  uint8_t result = scanData[(freq - scanStartFreq) / scanStep].snr;
  return((result - scanMinSNR) / (float)(scanMaxSNR - scanMinSNR + 1));
}

// Identify a distinct local RSSI peak, rather than treating every noisy
// sample as a station. Edge samples are excluded because they have no
// neighbours on both sides.
bool scanIsPeak(uint32_t freq)
{
  if(!scanDataReady || !scanStep || freq < scanStartFreq) return(false);

  const uint32_t index = (freq - scanStartFreq) / scanStep;
  if(index == 0 || index + 1 >= scanCount) return(false);

  const uint8_t level = scanData[index].rssi;
  const uint8_t left = scanData[index - 1].rssi;
  const uint8_t right = scanData[index + 1].rssi;
  const uint8_t higherNeighbour = max(left, right);

  // Require a strict local maximum, at least 3 dB above both neighbours,
  // and a usable SNR reading. Strict comparison avoids duplicate markers
  // on flat-topped responses.
  return(level > left && level > right &&
         level - higherNeighbour >= 3 && scanData[index].snr >= 2);
}

// Tune and sample one point, yielding while waiting for completion.
static bool scanMeasure(uint32_t freq, uint8_t& rssi, uint8_t& snr)
{
  if(consumeAbortPending()) return(false);
  const uint32_t started = millis();
  uint32_t lastPoll = started;
  const uint16_t target = freqFromHz(freq, currentMode);
  rx.setFrequency(target);

  for(;;)
  {
    if(consumeAbortPending() || millis() - started >= TUNE_TIMEOUT_MS) return(false);
    if(millis() - lastPoll >= TUNE_POLL_INTERVAL_MS)
    {
      lastPoll = millis();
      if(rx.pollTuneStatus()) break;
    }
    delay(1);
  }

  // Do not attach measurements to a stale or unexpected frequency.
  if(rx.getCurrentFrequency() != target) return(false);
  rx.getCurrentReceivedSignalQuality();
  rssi = rx.getCurrentRSSI();
  snr = rx.getCurrentSNR();
  return(true);
}

bool scanSweep(uint32_t from, uint32_t to, uint32_t step, ScanSample sample, void *context)
{
  const Band *band = getCurrentBand();
  if(!step || !sample || from > to ||
     !isFreqInBand(band, from) || !isFreqInBand(band, to)) return(false);

  for(uint32_t freq = from;; freq += step)
  {
    uint8_t rssi, snr;
    if(!scanMeasure(freq, rssi, snr)) return(false);
    if(!sample(freqToHz(freqFromHz(freq, currentMode), currentMode), rssi, snr, context)) return(false);
    // Subtraction avoids overflow and allows an end not aligned to the step.
    if(to - freq < step) return(true);
    delay(1);
  }
}

static bool scanStore(uint32_t freq, uint8_t rssi, uint8_t snr, void *context)
{
  (void)freq;
  (void)context;
  scanWorkData[scanWorkCount++] = {rssi, snr};
  scanWorkMinRSSI = min(rssi, scanWorkMinRSSI);
  scanWorkMaxRSSI = max(rssi, scanWorkMaxRSSI);
  scanWorkMinSNR = min(snr, scanWorkMinSNR);
  scanWorkMaxSNR = max(snr, scanWorkMaxSNR);
  return(true);
}

// Run a local graph scan, retaining up to SCAN_POINTS samples for drawing.
void scanRun(uint32_t centerFreq, uint32_t step)
{
  if(!step) return;
  if(!scanData)
    scanData = static_cast<ScanPoint *>(ps_malloc(SCAN_POINTS * sizeof(*scanData)));
  if(!scanWorkData)
    scanWorkData = static_cast<ScanPoint *>(ps_malloc(SCAN_POINTS * sizeof(*scanWorkData)));
  if(!scanData || !scanWorkData) return;

  scanWorkCount = 0;
  scanWorkMinRSSI = scanWorkMinSNR = 255;
  scanWorkMaxRSSI = scanWorkMaxSNR = 0;

  const Band *band = getCurrentBand();
  if(!band || band->maximumFreq <= band->minimumFreq) return;
  int64_t freq = ((int64_t)(centerFreq / step) - SCAN_POINTS / 2) * step;
  const int64_t span = (int64_t)step * (SCAN_POINTS - 1);
  if(freq + span > band->maximumFreq) freq = band->maximumFreq - span;
  if(freq < band->minimumFreq) freq = band->minimumFreq;
  scanWorkStartFreq = static_cast<uint32_t>(freq);
  const uint32_t end = freq + span > band->maximumFreq ? band->maximumFreq : static_cast<uint32_t>(freq + span);

  const uint32_t savedFrequency = currentFrequency;
  const bool savedTemporaryMute = muteOn(MUTE_TEMP);
  muteOn(MUTE_TEMP, true);
  seekStop = false;
  // Scan without the SSB tuning or calibration offset.
  if(isSSB()) rx.setSSBBfo(0);
  const bool completed = scanSweep(scanWorkStartFreq, end, step, scanStore, nullptr);
  if(isSSB()) rx.setFrequencyConfirmed(getReceiverFrequency(savedFrequency));
  // Restore the derived BFO and calibration while retaining the original mute
  // state. Do not briefly unmute a receiver that was muted before the scan.
  updateFrequency(savedFrequency, false);
  muteOn(MUTE_TEMP, savedTemporaryMute);
  // Publish the staging buffer only after a complete sweep. An aborted or
  // timed-out scan leaves the previous graph and its metadata untouched.
  if(completed && scanWorkCount)
  {
    ScanPoint *previous = scanData;
    scanData = scanWorkData;
    scanWorkData = previous;
    scanStartFreq = scanWorkStartFreq;
    scanStep = step;
    scanCount = scanWorkCount;
    scanMinRSSI = scanWorkMinRSSI;
    scanMaxRSSI = scanWorkMaxRSSI;
    scanMinSNR = scanWorkMinSNR;
    scanMaxSNR = scanWorkMaxSNR;
    scanDataReady = true;
    waterfallStoreCurrentScan();
  }
}

uint8_t scanWaterfallCount()
{
  return waterfallUsed;
}

uint16_t scanWaterfallRead(uint8_t age, uint32_t *startHz, uint32_t *stepHz,
                           uint8_t *samples, uint16_t capacity)
{
  if(age >= waterfallUsed || !waterfallData || !samples || !capacity) return 0;
  const uint8_t index = (waterfallNext + WATERFALL_ROWS - 1 - age) % WATERFALL_ROWS;
  const uint16_t amount = waterfallLength[index] < capacity ? waterfallLength[index] : capacity;
  const uint8_t *row = waterfallData + (size_t)index * SCAN_POINTS;
  memcpy(samples, row, amount);
  if(startHz) *startHz = waterfallStart[index];
  if(stepHz) *stepHz = waterfallStep[index];
  return amount;
}


// Cooperative smart shortwave scanner. Each main-loop tick polls or samples
// one frequency so encoder, display, network and receiver tasks remain responsive.
namespace
{
  constexpr uint8_t SMART_SCAN_MAX_CANDIDATES = 12;
  constexpr uint8_t SMART_SCAN_PROMINENCE = 2;
  constexpr uint32_t SMART_SCAN_MAX_SPAN = 3000000;
  static const uint32_t smartStepOptions[] = {5000, 10000, 20000};
  static const uint16_t smartDwellOptions[] = {120, 250, 400, 600};

  struct SmartScanConfig
  {
    uint8_t minRSSI = 12;
    uint8_t minSNR = 3;
    uint8_t stepIndex = 1;
    uint8_t dwellIndex = 0;
    uint8_t startPercent = 0;
    uint8_t endPercent = 100;
  };
  static SmartScanConfig smartConfig;
  static bool smartConfigLoaded = false;
  static uint8_t smartConfigSelection = 0;

  static void smartConfigLoad()
  {
    if(smartConfigLoaded) return;
    Preferences store;
    if(store.begin("smartscan", true, STORAGE_PARTITION))
    {
      const uint8_t rssi = store.getUChar("rssi", 12);
      const uint8_t snr = store.getUChar("snr", 3);
      const uint8_t step = store.getUChar("step", 1);
      const uint8_t dwell = store.getUChar("dwell", 0);
      const uint8_t start = store.getUChar("start", 0);
      const uint8_t end = store.getUChar("end", 100);
      if(rssi >= 8 && rssi <= 40 && !(rssi & 1)) smartConfig.minRSSI = rssi;
      if(snr >= 1 && snr <= 20) smartConfig.minSNR = snr;
      if(step < ITEM_COUNT(smartStepOptions)) smartConfig.stepIndex = step;
      if(dwell < ITEM_COUNT(smartDwellOptions)) smartConfig.dwellIndex = dwell;
      if(start <= 95 && start % 5 == 0) smartConfig.startPercent = start;
      if(end >= 5 && end <= 100 && end % 5 == 0 && end > smartConfig.startPercent)
        smartConfig.endPercent = end;
      store.end();
    }
    smartConfigLoaded = true;
  }

  static void smartConfigSave()
  {
    Preferences store;
    if(!store.begin("smartscan", false, STORAGE_PARTITION)) return;
    store.putUChar("rssi", smartConfig.minRSSI);
    store.putUChar("snr", smartConfig.minSNR);
    store.putUChar("step", smartConfig.stepIndex);
    store.putUChar("dwell", smartConfig.dwellIndex);
    store.putUChar("start", smartConfig.startPercent);
    store.putUChar("end", smartConfig.endPercent);
    store.end();
  }

  static uint32_t smartScanStepHz()
  {
    return smartStepOptions[smartConfig.stepIndex];
  }

  static uint16_t smartScanDwellMs()
  {
    return smartDwellOptions[smartConfig.dwellIndex];
  }

  struct SmartCandidate
  {
    uint32_t freq;
    uint8_t rssi;
    uint8_t snr;
  };

  struct SmartScanContext
  {
    SmartCandidate candidates[SMART_SCAN_MAX_CANDIDATES] = {};
    uint8_t count = 0;
    SmartCandidate left = {};
    SmartCandidate center = {};
    bool haveCenter = false;
    bool haveLeft = false;
  };

  enum SmartScanState : uint8_t { SMART_IDLE, SMART_TUNING, SMART_SETTLING, SMART_PAUSED, SMART_REVIEW };
  static SmartScanState smartState = SMART_IDLE;
  static SmartScanContext smartContext;
  static uint32_t smartStartFreq = 0;
  static uint32_t smartNextFreq = 0;
  static uint32_t smartEndFreq = 0;
  static uint32_t smartTuneStarted = 0;
  static uint32_t smartSettleStarted = 0;
  static uint32_t smartLastPoll = 0;
  static uint32_t smartSavedFrequency = 0;
  static bool smartSavedMute = false;
  static uint16_t smartSamples = 0;
  static uint8_t smartSelected = 0;
  static uint32_t smartPreviewLastSample = 0;
  static uint8_t smartPreviewRSSI = 0, smartPreviewSNR = 0;
  static uint8_t smartPreviewMinRSSI = 0, smartPreviewMaxRSSI = 0;
  static uint8_t smartPreviewMinSNR = 0, smartPreviewMaxSNR = 0;
  static uint16_t smartPreviewSamples = 0;

  static uint16_t smartScore(const SmartCandidate &candidate)
  {
    return (uint16_t)candidate.rssi * 2 + candidate.snr;
  }

  static void smartAddCandidate(const SmartCandidate &candidate)
  {
    // Merge adjacent detections so one broad carrier does not fill the list.
    for(uint8_t i = 0; i < smartContext.count; i++)
    {
      const uint32_t distance = candidate.freq > smartContext.candidates[i].freq
        ? candidate.freq - smartContext.candidates[i].freq
        : smartContext.candidates[i].freq - candidate.freq;
      if(distance <= max((uint32_t)20000, smartScanStepHz() * 2))
      {
        if(smartScore(candidate) <= smartScore(smartContext.candidates[i])) return;
        for(uint8_t j = i; j + 1 < smartContext.count; j++)
          smartContext.candidates[j] = smartContext.candidates[j + 1];
        smartContext.count--;
        break;
      }
    }

    if(smartContext.count == SMART_SCAN_MAX_CANDIDATES &&
       smartScore(candidate) <= smartScore(smartContext.candidates[smartContext.count - 1])) return;

    uint8_t position = smartContext.count < SMART_SCAN_MAX_CANDIDATES
      ? smartContext.count++ : SMART_SCAN_MAX_CANDIDATES - 1;
    while(position > 0 &&
          smartScore(candidate) > smartScore(smartContext.candidates[position - 1]))
    {
      smartContext.candidates[position] = smartContext.candidates[position - 1];
      position--;
    }
    smartContext.candidates[position] = candidate;
  }

  static void smartProcessSample(uint32_t freq, uint8_t level, uint8_t quality)
  {
    const SmartCandidate sample = {freq, level, quality};
    if(!smartContext.haveCenter)
    {
      smartContext.center = sample;
      smartContext.haveCenter = true;
      return;
    }
    if(!smartContext.haveLeft)
    {
      smartContext.left = smartContext.center;
      smartContext.center = sample;
      smartContext.haveLeft = true;
      return;
    }

    // Evaluate the middle sample only after its right neighbour is available.
    if(smartContext.center.rssi >= smartConfig.minRSSI &&
       smartContext.center.snr >= smartConfig.minSNR &&
       smartContext.center.rssi >= smartContext.left.rssi + SMART_SCAN_PROMINENCE &&
       smartContext.center.rssi >= sample.rssi + SMART_SCAN_PROMINENCE)
      smartAddCandidate(smartContext.center);

    smartContext.left = smartContext.center;
    smartContext.center = sample;
  }

  static void smartRestore()
  {
    // The scan is AM-only, so no BFO or mode transition needs restoration.
    rx.setFrequencyConfirmed(getReceiverFrequency(smartSavedFrequency));
    updateFrequency(smartSavedFrequency, false);
    muteOn(MUTE_TEMP, smartSavedMute);
    smartState = SMART_IDLE;
  }

  static bool smartStoreSelectedCandidate()
  {
    if(smartSelected >= smartContext.count) return false;

    int slot = -1;
    for(uint8_t j = 0; j < getTotalMemories(); j++)
    {
      if(getMemory(j).freq == 0)
      {
        slot = j;
        break;
      }
    }
    if(slot < 0) return false;

    Memory memory = {};
    memory.freq = smartContext.candidates[smartSelected].freq;
    memory.band = bandIdx;
    memory.mode = AM;
    snprintf(memory.name, sizeof(memory.name), "DX%02u", (unsigned)(smartSelected + 1));
    setMemory(slot, memory);
    prefsRequestSave(SAVE_MEMORIES);
    return true;
  }

  static void smartResetPreviewQuality()
  {
    smartPreviewLastSample = millis();
    smartPreviewRSSI = smartPreviewSNR = 0;
    smartPreviewMinRSSI = smartPreviewMinSNR = 255;
    smartPreviewMaxRSSI = smartPreviewMaxSNR = 0;
    smartPreviewSamples = 0;
  }

  static void smartTunePreview()
  {
    if(smartSelected >= smartContext.count) return;
    // Preview is an intentional tune inside the active AM shortwave band.
    // updateFrequency confirms the tune and keeps the receiver/UI in sync.
    if(updateFrequency(smartContext.candidates[smartSelected].freq, false))
      smartResetPreviewQuality();
  }
}

bool scanSmartActive()
{
  return smartState != SMART_IDLE;
}

bool scanSmartProgress(uint8_t *percent, uint32_t *frequencyHz,
                       uint16_t *completed, uint16_t *total, bool *paused)
{
  smartConfigLoad();
  if(smartState == SMART_IDLE || smartState == SMART_REVIEW) return false;
  // Include completed measurements plus the remaining current-to-end range.
  const uint32_t boundedTotal = (smartEndFreq - smartStartFreq) / smartScanStepHz() + 1;
  const uint32_t done = smartSamples > boundedTotal ? boundedTotal : smartSamples;
  if(percent) *percent = (uint8_t)(boundedTotal ? (done * 100UL) / boundedTotal : 0);
  if(frequencyHz) *frequencyHz = smartNextFreq;
  if(completed) *completed = smartSamples;
  if(total) *total = (uint16_t)(boundedTotal > 65535 ? 65535 : boundedTotal);
  if(paused) *paused = smartState == SMART_PAUSED;
  return true;
}

void scanSmartConfigCommit()
{
  smartConfigLoad();
  smartConfigSave();
}

void scanSmartConfigNext()
{
  smartConfigLoad();
  smartConfigSelection = (smartConfigSelection + 1) % 6;
}

void scanSmartConfigAdjust(int16_t delta)
{
  if(!delta) return;
  smartConfigLoad();
  switch(smartConfigSelection)
  {
    case 0:
    {
      int index = ((int)smartConfig.minRSSI - 8) / 2;
      index = (index + (int)(delta % 17) + 17) % 17;
      smartConfig.minRSSI = 8 + index * 2;
      break;
    }
    case 1:
      smartConfig.minSNR = 1 + ((smartConfig.minSNR - 1 + (int)(delta % 20) + 20) % 20);
      break;
    case 2:
      smartConfig.stepIndex = (smartConfig.stepIndex + (int)(delta % 3) + 3) % 3;
      break;
    case 3:
      smartConfig.dwellIndex = (smartConfig.dwellIndex + (int)(delta % 4) + 4) % 4;
      break;
    case 4:
    {
      int next = (int)smartConfig.startPercent + (int)(delta * 5);
      next = ((next % 100) + 100) % 100;
      if(next >= smartConfig.endPercent) next = smartConfig.endPercent - 5;
      smartConfig.startPercent = (uint8_t)(next < 0 ? 0 : next);
      break;
    }
    default:
    {
      int next = (int)smartConfig.endPercent + (int)(delta * 5);
      next = ((next % 105) + 105) % 105;
      if(next <= smartConfig.startPercent) next = smartConfig.startPercent + 5;
      smartConfig.endPercent = (uint8_t)(next > 100 ? 100 : next);
      break;
    }
  }
}

void scanSmartConfigDescribe(char *label, uint8_t labelSize,
                             char *value, uint8_t valueSize)
{
  smartConfigLoad();
  static const char *const labelsEn[] = {"RSSI min", "SNR min", "Step kHz", "Dwell ms", "Start %", "End %"};
  static const char *const labelsFa[] = {"حداقل RSSI", "حداقل SNR", "گام kHz", "مکث ms", "شروع %", "پایان %"};
  if(label && labelSize)
    snprintf(label, labelSize, "%s", (uiLanguageIdx == 1 ? labelsFa : labelsEn)[smartConfigSelection]);
  if(!value || !valueSize) return;
  switch(smartConfigSelection)
  {
    case 0: snprintf(value, valueSize, "%u", (unsigned)smartConfig.minRSSI); break;
    case 1: snprintf(value, valueSize, "%u", (unsigned)smartConfig.minSNR); break;
    case 2: snprintf(value, valueSize, "%lu kHz", (unsigned long)(smartScanStepHz() / 1000)); break;
    case 3: snprintf(value, valueSize, "%u ms", (unsigned)smartScanDwellMs()); break;
    case 4: snprintf(value, valueSize, "%u%%", (unsigned)smartConfig.startPercent); break;
    default: snprintf(value, valueSize, "%u%%", (unsigned)smartConfig.endPercent); break;
  }
}

bool scanSmartStart()
{
  smartConfigLoad();
  if(scanSmartActive()) return false;
  const Band *band = getCurrentBand();
  if(!band || band->bandType != SW_BAND_TYPE || currentMode != AM ||
     band->maximumFreq <= band->minimumFreq ||
     band->maximumFreq - band->minimumFreq > SMART_SCAN_MAX_SPAN ||
     band->minimumFreq % 1000 || band->maximumFreq % 1000)
    return false;

  memset(&smartContext, 0, sizeof(smartContext));
  smartSelected = 0;
  const uint32_t bandSpan = band->maximumFreq - band->minimumFreq;
  const uint32_t rangeStart = (uint32_t)(((uint64_t)bandSpan * smartConfig.startPercent / 100) / 1000) * 1000;
  const uint32_t rangeEnd = (uint32_t)(((uint64_t)bandSpan * smartConfig.endPercent / 100) / 1000) * 1000;
  smartStartFreq = band->minimumFreq + rangeStart;
  smartEndFreq = band->minimumFreq + rangeEnd;
  if(smartEndFreq <= smartStartFreq || smartEndFreq - smartStartFreq < smartScanStepHz())
    return false;
  smartNextFreq = smartStartFreq;
  smartSamples = 0;
  smartSavedFrequency = currentFrequency;
  smartSavedMute = muteOn(MUTE_TEMP);
  muteOn(MUTE_TEMP, true);
  seekStop = false;

  rx.setFrequency(freqFromHz(smartNextFreq, AM));
  smartTuneStarted = smartLastPoll = millis();
  smartState = SMART_TUNING;
  statusShow("Smart scan active", "Click: pause  Short: stop", 0);
  return true;
}

bool scanSmartPauseToggle()
{
  if(smartState == SMART_TUNING || smartState == SMART_SETTLING)
  {
    smartState = SMART_PAUSED;
    statusShow("Smart scan paused", "Click to resume  Short: stop", 0);
    return true;
  }
  if(smartState == SMART_PAUSED)
  {
    // A tune may have completed while polling was paused. Retune the same
    // point so the resumed scan always measures a confirmed fresh sample.
    rx.setFrequency(freqFromHz(smartNextFreq, AM));
    smartState = SMART_TUNING;
    smartTuneStarted = smartLastPoll = millis();
    statusShow("Smart scan active", "Click: pause  Short: stop", 0);
    return true;
  }
  return false;
}

bool scanSmartCancel()
{
  if(!scanSmartActive()) return false;
  if(smartState == SMART_REVIEW)
  {
    updateFrequency(smartSavedFrequency, false);
    muteOn(MUTE_TEMP, smartSavedMute);
    smartState = SMART_IDLE;
    memset(&smartContext, 0, sizeof(smartContext));
    return true;
  }
  smartRestore();
  statusShow("Smart scan cancelled", "Radio settings restored", 4000);
  return true;
}

bool scanSmartTick()
{
  if(smartState == SMART_IDLE || smartState == SMART_PAUSED) return false;
  const uint32_t now = millis();

  // During candidate review, periodically sample the live receiver metrics.
  // This state must not fall through into the scan tune-timeout handler.
  if(smartState == SMART_REVIEW)
  {
    if(now - smartPreviewLastSample < 1000) return false;
    smartPreviewLastSample = now;
    rx.getCurrentReceivedSignalQuality();
    smartPreviewRSSI = rx.getCurrentRSSI();
    smartPreviewSNR = rx.getCurrentSNR();
    if(smartPreviewSamples == 0)
    {
      smartPreviewMinRSSI = smartPreviewMaxRSSI = smartPreviewRSSI;
      smartPreviewMinSNR = smartPreviewMaxSNR = smartPreviewSNR;
    }
    else
    {
      smartPreviewMinRSSI = min(smartPreviewMinRSSI, smartPreviewRSSI);
      smartPreviewMaxRSSI = max(smartPreviewMaxRSSI, smartPreviewRSSI);
      smartPreviewMinSNR = min(smartPreviewMinSNR, smartPreviewSNR);
      smartPreviewMaxSNR = max(smartPreviewMaxSNR, smartPreviewSNR);
    }
    if(smartPreviewSamples < 65535) smartPreviewSamples++;
    return true;
  }

  // Let the receiver front-end and signal-quality readings settle after
  // a confirmed tune before recording RSSI/SNR.
  if(smartState == SMART_SETTLING)
  {
    if(now - smartSettleStarted < smartScanDwellMs()) return false;
    rx.getCurrentReceivedSignalQuality();
    smartProcessSample(smartNextFreq, rx.getCurrentRSSI(), rx.getCurrentSNR());
    smartSamples++;

    if(smartEndFreq - smartNextFreq < smartScanStepHz())
    {
      smartRestore();
      if(smartContext.count)
      {
        smartState = SMART_REVIEW;
        smartSelected = 0;
        currentCmd = CMD_SMARTSCAN;
        smartTunePreview();
        statusShow("Listening to candidate", "Rotate: next  Click: save", 0);
      }
      else
      {
        statusShow("Scan complete", "No clear signals found", 5000);
        currentCmd = CMD_NONE;
      }
      return true;
    }

    smartNextFreq += smartScanStepHz();
    rx.setFrequency(freqFromHz(smartNextFreq, AM));
    smartTuneStarted = smartLastPoll = now;
    smartState = SMART_TUNING;
    if((smartSamples % 10) == 0)
    {
      char progress[32];
      snprintf(progress, sizeof(progress), "%lu kHz", (unsigned long)(smartNextFreq / 1000));
      statusShow("Smart scan active", progress, 0);
      return true;
    }
    return false;
  }

  if(now - smartTuneStarted >= TUNE_TIMEOUT_MS)
  {
    smartRestore();
    statusShow("Smart scan failed", "Radio settings restored", 5000);
    currentCmd = CMD_NONE;
    return true;
  }
  if(now - smartLastPoll < TUNE_POLL_INTERVAL_MS) return false;
  smartLastPoll = now;
  if(!rx.pollTuneStatus()) return false;

  const uint16_t target = freqFromHz(smartNextFreq, AM);
  if(rx.getCurrentFrequency() != target)
  {
    smartRestore();
    statusShow("Smart scan failed", "Frequency check failed", 5000);
    currentCmd = CMD_NONE;
    return true;
  }

  smartSettleStarted = now;
  smartState = SMART_SETTLING;
  return false;

}


bool scanSmartReviewing()
{
  return smartState == SMART_REVIEW;
}

uint8_t scanSmartCandidateCount()
{
  return smartContext.count;
}

bool scanSmartCandidate(uint8_t index, uint32_t *frequency, uint8_t *rssi, uint8_t *snr)
{
  if(index >= smartContext.count) return false;
  const SmartCandidate &candidate = smartContext.candidates[index];
  if(frequency) *frequency = candidate.freq;
  if(rssi) *rssi = candidate.rssi;
  if(snr) *snr = candidate.snr;
  return true;
}

void scanSmartSelect(int16_t delta)
{
  if(smartState != SMART_REVIEW || !smartContext.count || !delta) return;
  int16_t next = (int16_t)smartSelected + delta;
  while(next < 0) next += smartContext.count;
  const uint8_t selected = (uint8_t)(next % smartContext.count);
  if(selected == smartSelected) return;
  smartSelected = selected;
  smartTunePreview();
}

uint8_t scanSmartSelected()
{
  return smartSelected;
}

bool scanSmartQuality(uint8_t *rssiValue, uint8_t *snrValue,
                      uint8_t *rssiRange, uint8_t *snrRange,
                      uint16_t *sampleCount)
{
  if(smartState != SMART_REVIEW || !smartPreviewSamples) return false;
  if(rssiValue) *rssiValue = smartPreviewRSSI;
  if(snrValue) *snrValue = smartPreviewSNR;
  if(rssiRange) *rssiRange = smartPreviewMaxRSSI - smartPreviewMinRSSI;
  if(snrRange) *snrRange = smartPreviewMaxSNR - smartPreviewMinSNR;
  if(sampleCount) *sampleCount = smartPreviewSamples;
  return true;
}

bool scanSmartSaveSelected()
{
  if(smartState != SMART_REVIEW) return false;
  if(!smartStoreSelectedCandidate()) return false;
  for(uint8_t i = smartSelected; i + 1 < smartContext.count; i++)
    smartContext.candidates[i] = smartContext.candidates[i + 1];
  smartContext.count--;
  if(!smartContext.count)
  {
    updateFrequency(smartSavedFrequency, false);
    muteOn(MUTE_TEMP, smartSavedMute);
    smartState = SMART_IDLE;
    currentCmd = CMD_NONE;
    statusShow("Candidate saved", "All results reviewed", 4000);
  }
  else
  {
    if(smartSelected >= smartContext.count) smartSelected = smartContext.count - 1;
    smartTunePreview();
    statusShow("Listening to candidate", "Rotate: next  Click: save", 0);
  }
  return true;
}
