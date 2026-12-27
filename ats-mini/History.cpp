#include "Common.h"
#include "History.h"
#include <LittleFS.h>
#include <time.h>

extern uint8_t bandIdx;

namespace
{
constexpr char HISTORY_PATH[] = "/amir-history.bin";
constexpr uint32_t HISTORY_MAGIC = 0x414D4852; // "AMHR"
constexpr uint16_t HISTORY_VERSION = 1;
constexpr uint16_t HISTORY_CAPACITY = 128;
constexpr uint32_t STABLE_TIME_MS = 5000;
constexpr uint32_t FLUSH_INTERVAL_MS = 60000;
constexpr uint8_t PENDING_CAPACITY = 4;

struct __attribute__((packed)) HistoryHeader
{
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  uint16_t next;
  uint16_t reserved;
};

struct __attribute__((packed)) HistoryRecord
{
  uint32_t timestamp;
  uint32_t frequency;
  uint8_t band;
  uint8_t mode;
  uint8_t rssi;
  uint8_t snr;
  uint32_t reserved;
};

static_assert(sizeof(HistoryHeader) == 12, "Unexpected history header layout");
static_assert(sizeof(HistoryRecord) == 16, "Unexpected history record layout");

HistoryHeader header = {HISTORY_MAGIC, HISTORY_VERSION, 0, 0, 0};
HistoryRecord pending[PENDING_CAPACITY];
uint8_t pendingCount = 0;
uint32_t lastFlush = 0;
uint32_t observedSince = 0;
uint32_t observedFrequency = 0;
uint8_t observedMode = 0xff;
uint8_t observedBand = 0xff;
bool observedRecorded = false;
bool ready = false;

bool validHeader(const HistoryHeader &value)
{
  return value.magic == HISTORY_MAGIC &&
         value.version == HISTORY_VERSION &&
         value.count <= HISTORY_CAPACITY &&
         value.next < HISTORY_CAPACITY;
}

bool writeHeader(File &file, const HistoryHeader &value)
{
  return file.seek(0) && file.write(reinterpret_cast<const uint8_t *>(&value), sizeof(value)) == sizeof(value);
}
}

bool historyInit()
{
  ready = false;
  pendingCount = 0;
  File file = LittleFS.open(HISTORY_PATH, "r+");
  if(file)
  {
    HistoryHeader stored = {};
    bool ok = file.read(reinterpret_cast<uint8_t *>(&stored), sizeof(stored)) == sizeof(stored) &&
              validHeader(stored) &&
              file.size() >= sizeof(HistoryHeader) + HISTORY_CAPACITY * sizeof(HistoryRecord);
    file.close();
    if(ok)
    {
      header = stored;
      ready = true;
      lastFlush = millis();
      return true;
    }
    LittleFS.remove(HISTORY_PATH);
  }

  file = LittleFS.open(HISTORY_PATH, FILE_WRITE);
  if(!file) return false;
  HistoryHeader fresh = {HISTORY_MAGIC, HISTORY_VERSION, 0, 0, 0};
  bool ok = file.write(reinterpret_cast<const uint8_t *>(&fresh), sizeof(fresh)) == sizeof(fresh);
  HistoryRecord empty = {};
  for(uint16_t i = 0; ok && i < HISTORY_CAPACITY; ++i)
    ok = file.write(reinterpret_cast<const uint8_t *>(&empty), sizeof(empty)) == sizeof(empty);
  file.close();
  if(ok)
  {
    header = fresh;
    ready = true;
    lastFlush = millis();
  }
  return ok;
}

bool historyFlush()
{
  if(!ready || !pendingCount) return ready;
  File file = LittleFS.open(HISTORY_PATH, "r+");
  if(!file) return false;

  HistoryHeader updated = header;
  bool ok = true;
  for(uint8_t i = 0; ok && i < pendingCount; ++i)
  {
    size_t offset = sizeof(HistoryHeader) + (size_t)updated.next * sizeof(HistoryRecord);
    ok = file.seek(offset) &&
         file.write(reinterpret_cast<const uint8_t *>(&pending[i]), sizeof(HistoryRecord)) == sizeof(HistoryRecord);
    if(ok)
    {
      updated.next = (updated.next + 1) % HISTORY_CAPACITY;
      if(updated.count < HISTORY_CAPACITY) ++updated.count;
    }
  }
  if(ok) ok = writeHeader(file, updated);
  file.close();

  if(ok)
  {
    header = updated;
    pendingCount = 0;
    lastFlush = millis();
  }
  return ok;
}

void historyTick()
{
  if(!ready) return;
  const uint32_t now = millis();

  if(observedFrequency != currentFrequency ||
     observedMode != currentMode ||
     observedBand != bandIdx)
  {
    observedFrequency = currentFrequency;
    observedMode = currentMode;
    observedBand = bandIdx;
    observedSince = now;
    observedRecorded = false;
  }
  else if(!observedRecorded && (uint32_t)(now - observedSince) >= STABLE_TIME_MS)
  {
    const time_t epoch = time(nullptr);
    // Do not store meaningless timestamps when network time has not been set.
    if(epoch >= 1704067200)
    {
      // Never overrun the bounded RAM queue if flash writes fail.
      // Keep this reception pending for a later loop pass when possible.
      if(pendingCount >= PENDING_CAPACITY && !historyFlush()) return;

      HistoryRecord record = {};
      record.timestamp = (uint32_t)epoch;
      record.frequency = currentFrequency;
      record.band = bandIdx;
      record.mode = currentMode;
      record.rssi = rssi;
      record.snr = snr;

      pending[pendingCount++] = record;
      observedRecorded = true;
      if(pendingCount >= PENDING_CAPACITY) historyFlush();
    }
  }

  if(pendingCount && (uint32_t)(now - lastFlush) >= FLUSH_INTERVAL_MS)
    historyFlush();
}

uint16_t historyCount()
{
  return ready ? header.count : 0;
}
