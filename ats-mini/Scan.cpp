#include "Common.h"
#include "Utils.h"
#include "Menu.h"
#include "Memories.h"
#include "Storage.h"

#include <stdio.h>

#define SCAN_POINTS      200 // Number of frequencies to scan

struct ScanPoint
{
  uint8_t rssi;
  uint8_t snr;
};

static ScanPoint *scanData = nullptr;

static bool scanDataReady = false;

static uint32_t scanStartFreq; // Hz
static uint32_t scanStep;      // Hz
static uint16_t scanCount;
static uint8_t  scanMinRSSI;
static uint8_t  scanMaxRSSI;
static uint8_t  scanMinSNR;
static uint8_t  scanMaxSNR;

static inline uint8_t min(uint8_t a, uint8_t b) { return(a<b? a:b); }
static inline uint8_t max(uint8_t a, uint8_t b) { return(a>b? a:b); }

float scanGetRSSI(uint32_t freq)
{
  // Input frequency must be in range of existing data
  if(!scanDataReady || (freq<scanStartFreq) || ((freq-scanStartFreq)/scanStep>=scanCount))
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
  scanData[scanCount++] = {rssi, snr};
  scanMinRSSI = min(rssi, scanMinRSSI);
  scanMaxRSSI = max(rssi, scanMaxRSSI);
  scanMinSNR = min(snr, scanMinSNR);
  scanMaxSNR = max(snr, scanMaxSNR);
  return(true);
}

// Run a local graph scan, retaining up to SCAN_POINTS samples for drawing.
void scanRun(uint32_t centerFreq, uint32_t step)
{
  if(!step) return;
  if(!scanData)
  {
    scanData = static_cast<ScanPoint *>(ps_malloc(SCAN_POINTS * sizeof(*scanData)));
    if(!scanData) return;
  }

  scanDataReady = false;
  scanStep = step;
  scanCount = 0;
  scanMinRSSI = scanMinSNR = 255;
  scanMaxRSSI = scanMaxSNR = 0;

  const Band *band = getCurrentBand();
  int64_t freq = ((int64_t)(centerFreq / step) - SCAN_POINTS / 2) * step;
  const int64_t span = (int64_t)step * (SCAN_POINTS - 1);
  if(freq + span > band->maximumFreq) freq = band->maximumFreq - span;
  if(freq < band->minimumFreq) freq = band->minimumFreq;
  scanStartFreq = freq;
  const uint32_t end = freq + span > band->maximumFreq ? band->maximumFreq : freq + span;

  const uint32_t savedFrequency = currentFrequency;
  muteOn(MUTE_TEMP, true);
  seekStop = false;
  // Scan without the SSB tuning or calibration offset.
  if(isSSB()) rx.setSSBBfo(0);
  scanSweep(scanStartFreq, end, step, scanStore, nullptr);
  if(isSSB()) rx.setFrequencyConfirmed(getReceiverFrequency(savedFrequency));
  // Restore the derived BFO and calibration before unmuting.
  updateFrequency(savedFrequency, false);
  muteOn(MUTE_TEMP, false);
  scanDataReady = scanCount != 0;
}


// Smart shortwave scanner. Candidate metrics are receiver-native SI4732
// RSSI/SNR values; they indicate promising signals, not station identity.
namespace
{
  constexpr uint8_t SMART_SCAN_MAX_CANDIDATES = 12;
  constexpr uint8_t SMART_SCAN_MIN_RSSI = 12;
  constexpr uint8_t SMART_SCAN_MIN_SNR = 3;
  constexpr uint8_t SMART_SCAN_PROMINENCE = 2;
  constexpr uint32_t SMART_SCAN_STEP = 10000;
  constexpr uint32_t SMART_SCAN_MERGE_HZ = 20000;
  constexpr uint32_t SMART_SCAN_MAX_SPAN = 3000000;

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

  static uint16_t smartScore(const SmartCandidate &candidate)
  {
    return (uint16_t)candidate.rssi * 2 + candidate.snr;
  }

  static void smartAddCandidate(SmartScanContext &context, const SmartCandidate &candidate)
  {
    // Merge adjacent detections so one broad carrier does not fill the list.
    for(uint8_t i = 0; i < context.count; i++)
    {
      const uint32_t distance = candidate.freq > context.candidates[i].freq
        ? candidate.freq - context.candidates[i].freq
        : context.candidates[i].freq - candidate.freq;
      if(distance <= SMART_SCAN_MERGE_HZ)
      {
        if(smartScore(candidate) <= smartScore(context.candidates[i])) return;
        for(uint8_t j = i; j + 1 < context.count; j++)
          context.candidates[j] = context.candidates[j + 1];
        context.count--;
        break;
      }
    }

    if(context.count == SMART_SCAN_MAX_CANDIDATES &&
       smartScore(candidate) <= smartScore(context.candidates[context.count - 1])) return;

    uint8_t position = context.count < SMART_SCAN_MAX_CANDIDATES
      ? context.count++ : SMART_SCAN_MAX_CANDIDATES - 1;
    while(position > 0 &&
          smartScore(candidate) > smartScore(context.candidates[position - 1]))
    {
      context.candidates[position] = context.candidates[position - 1];
      position--;
    }
    context.candidates[position] = candidate;
  }

  static bool smartScanSample(uint32_t freq, uint8_t rssi, uint8_t snr, void *data)
  {
    SmartScanContext &context = *static_cast<SmartScanContext *>(data);
    const SmartCandidate sample = {freq, rssi, snr};

    if(!context.haveCenter)
    {
      context.center = sample;
      context.haveCenter = true;
      return true;
    }
    if(!context.haveLeft)
    {
      context.left = context.center;
      context.center = sample;
      context.haveLeft = true;
      return true;
    }

    // Evaluate the middle sample only after its right neighbour is available.
    if(context.center.rssi >= SMART_SCAN_MIN_RSSI &&
       context.center.snr >= SMART_SCAN_MIN_SNR &&
       context.center.rssi >= context.left.rssi + SMART_SCAN_PROMINENCE &&
       context.center.rssi >= sample.rssi + SMART_SCAN_PROMINENCE)
      smartAddCandidate(context, context.center);

    context.left = context.center;
    context.center = sample;
    return true;
  }
}

int scanSmartBand()
{
  const Band *band = getCurrentBand();
  if(!band || band->bandType != SW_BAND_TYPE || currentMode != AM ||
     band->maximumFreq <= band->minimumFreq ||
     band->maximumFreq - band->minimumFreq > SMART_SCAN_MAX_SPAN)
    return -1;

  SmartScanContext context;
  const uint32_t bandwidth = getCurrentBandwidth()->hz;
  const bool complete = scanBandRange(band->minimumFreq, band->maximumFreq,
                                      SMART_SCAN_STEP, bandwidth,
                                      smartScanSample, &context);
  if(!complete) return -2;

  // Never overwrite an existing memory. Store strongest candidates first.
  uint8_t saved = 0;
  for(uint8_t i = 0; i < context.count; i++)
  {
    int slot = -1;
    for(uint8_t j = 0; j < getTotalMemories(); j++)
    {
      if(getMemory(j).freq == 0)
      {
        slot = j;
        break;
      }
    }
    if(slot < 0) break;

    Memory memory = {};
    memory.freq = context.candidates[i].freq;
    memory.band = bandIdx;
    memory.mode = AM;
    snprintf(memory.name, sizeof(memory.name), "DX%02u", (unsigned)(saved + 1));
    setMemory(slot, memory);
    saved++;
  }

  if(saved) prefsRequestSave(SAVE_MEMORIES);
  if(context.count && !saved) return -3;
  return saved;
}
