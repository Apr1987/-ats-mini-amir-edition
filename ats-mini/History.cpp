#include "Common.h"
#include "History.h"
#include <LittleFS.h>
#include <time.h>
#include <mutex>

extern uint8_t bandIdx;

namespace
{
constexpr char HISTORY_PATH[] = "/amir-history.bin";
constexpr uint32_t HISTORY_MAGIC = 0x414D4852; // "AMHR"
constexpr uint16_t HISTORY_VERSION = 1;
constexpr uint16_t HISTORY_CAPACITY = 128;
constexpr uint32_t STABLE_TIME_MS = 5000;
constexpr uint32_t FLUSH_INTERVAL_MS = 60000;
constexpr uint32_t FLUSH_RETRY_INTERVAL_MS = 5000;
constexpr uint32_t CLOCK_CHECK_INTERVAL_MS = 1000;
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
uint32_t lastFlushAttempt = 0;
bool flushAttempted = false;
uint32_t lastClockCheck = 0;
uint32_t observedSince = 0;
uint32_t observedFrequency = 0;
uint8_t observedMode = 0xff;
uint8_t observedBand = 0xff;
bool observedRecorded = false;
bool ready = false;
std::mutex historyMutex;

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

// Caller must hold historyMutex.
bool historyFlushUnlocked()
{
  if(!ready || !pendingCount) return ready;
  lastFlushAttempt = millis();
  flushAttempted = true;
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
    flushAttempted = false;
  }
  return ok;
}
}

bool historyInit()
{
  std::lock_guard<std::mutex> lock(historyMutex);
  ready = false;
  pendingCount = 0;
  lastFlushAttempt = 0;
  flushAttempted = false;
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
  std::lock_guard<std::mutex> lock(historyMutex);
  return historyFlushUnlocked();
}

void historyTick()
{
  std::lock_guard<std::mutex> lock(historyMutex);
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
    lastClockCheck = 0;
  }
  else if(!observedRecorded &&
          (uint32_t)(now - observedSince) >= STABLE_TIME_MS &&
          (uint32_t)(now - lastClockCheck) >= CLOCK_CHECK_INTERVAL_MS)
  {
    lastClockCheck = now;
    const time_t epoch = time(nullptr);
    // Do not store meaningless timestamps when network time has not been set.
    if(epoch >= 1704067200)
    {
      // Never overrun the bounded RAM queue if flash writes fail. Avoid
      // hammering LittleFS on every main-loop iteration after a failed flush.
      const bool retryReady = !flushAttempted ||
        (uint32_t)(now - lastFlushAttempt) >= FLUSH_RETRY_INTERVAL_MS;
      if(pendingCount >= PENDING_CAPACITY &&
         (!retryReady || !historyFlushUnlocked())) return;

      HistoryRecord record = {};
      record.timestamp = (uint32_t)epoch;
      record.frequency = currentFrequency;
      record.band = bandIdx;
      record.mode = currentMode;
      record.rssi = rssi;
      record.snr = snr;

      pending[pendingCount++] = record;
      observedRecorded = true;
      if(pendingCount >= PENDING_CAPACITY)
      {
        const bool retryReady = !flushAttempted ||
          (uint32_t)(now - lastFlushAttempt) >= FLUSH_RETRY_INTERVAL_MS;
        if(retryReady) historyFlushUnlocked();
      }
    }
  }

  if(pendingCount &&
     (pendingCount >= PENDING_CAPACITY ||
      (uint32_t)(now - lastFlush) >= FLUSH_INTERVAL_MS))
  {
    const bool retryReady = !flushAttempted ||
      (uint32_t)(now - lastFlushAttempt) >= FLUSH_RETRY_INTERVAL_MS;
    if(retryReady) historyFlushUnlocked();
  }
}

uint16_t historyCount()
{
  std::lock_guard<std::mutex> lock(historyMutex);
  return ready ? header.count : 0;
}

uint16_t historyReadRecent(HistoryEntry *entries, uint16_t capacity)
{
  if(!entries || !capacity) return 0;
  std::lock_guard<std::mutex> lock(historyMutex);
  if(!ready || !historyFlushUnlocked()) return 0;

  const uint16_t amount = header.count < capacity ? header.count : capacity;
  if(!amount) return 0;

  // Ring buffer order: header.next is the next write slot.
  const uint16_t oldest = (header.next + HISTORY_CAPACITY - header.count) % HISTORY_CAPACITY;
  const uint16_t skip = header.count - amount;
  const uint16_t first = (oldest + skip) % HISTORY_CAPACITY;

  File file = LittleFS.open(HISTORY_PATH, "r");
  if(!file) return 0;
  uint16_t copied = 0;
  for(uint16_t i = 0; i < amount; ++i)
  {
    const uint16_t slot = (first + i) % HISTORY_CAPACITY;
    const size_t offset = sizeof(HistoryHeader) + (size_t)slot * sizeof(HistoryRecord);
    HistoryRecord record = {};
    if(!file.seek(offset) ||
       file.read(reinterpret_cast<uint8_t *>(&record), sizeof(record)) != sizeof(record))
      break;
    entries[copied++] = {record.timestamp, record.frequency, record.band,
                         record.mode, record.rssi, record.snr};
  }
  file.close();
  return copied;
}
