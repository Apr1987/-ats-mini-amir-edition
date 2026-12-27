#include "Common.h"
#include "History.h"
#include "HistoryJournal.h"
#include <LittleFS.h>
#include <time.h>
#include <mutex>
#include <cstring>

extern uint8_t bandIdx;

namespace
{
using history_journal::Header;
using history_journal::Record;

constexpr char HISTORY_V1_PATH[] = "/amir-history.bin";
constexpr char HISTORY_V2_PATH[] = "/amir-history-v2.bin";
constexpr char HISTORY_TEMP_PATH[] = "/amir-history-v2.tmp";
constexpr uint32_t HISTORY_MAGIC = 0x414D4852; // "AMHR"
constexpr uint16_t HISTORY_V1_VERSION = 1;
constexpr uint16_t HISTORY_CAPACITY = history_journal::LOGICAL_CAPACITY;
constexpr uint16_t HISTORY_PHYSICAL_CAPACITY = history_journal::PHYSICAL_CAPACITY;
constexpr uint32_t STABLE_TIME_MS = 5000;
constexpr uint32_t FLUSH_INTERVAL_MS = 60000;
constexpr uint32_t FLUSH_RETRY_INTERVAL_MS = 5000;
constexpr uint32_t CLOCK_CHECK_INTERVAL_MS = 1000;
constexpr uint8_t PENDING_CAPACITY = 4;
constexpr size_t JOURNAL_DATA_OFFSET = 2 * sizeof(Header);

struct __attribute__((packed)) LegacyHeader
{
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  uint16_t next;
  uint16_t reserved;
};

struct __attribute__((packed)) LegacyRecord
{
  uint32_t timestamp;
  uint32_t frequency;
  uint8_t band;
  uint8_t mode;
  uint8_t rssi;
  uint8_t snr;
  uint32_t reserved;
};

static_assert(sizeof(LegacyHeader) == 12, "Unexpected legacy history header layout");
static_assert(sizeof(LegacyRecord) == sizeof(Record), "Unexpected legacy history record layout");

Header header = {};
uint8_t activeHeaderIndex = 0;
HistoryEntry pending[PENDING_CAPACITY];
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

bool validLegacyHeader(const LegacyHeader &value)
{
  return value.magic == HISTORY_MAGIC &&
         value.version == HISTORY_V1_VERSION &&
         value.count <= HISTORY_CAPACITY &&
         value.next < HISTORY_CAPACITY;
}

bool validJournalRecords(const char *path, const Header &candidate)
{
  File file = LittleFS.open(path, "r");
  if(!file) return false;

  const uint16_t oldest = static_cast<uint16_t>(
    (candidate.next + HISTORY_PHYSICAL_CAPACITY - candidate.count) %
    HISTORY_PHYSICAL_CAPACITY);
  bool ok = true;
  for(uint16_t i = 0; ok && i < candidate.count; ++i)
  {
    const uint16_t slot = static_cast<uint16_t>(
      (oldest + i) % HISTORY_PHYSICAL_CAPACITY);
    const size_t offset = JOURNAL_DATA_OFFSET + (size_t)slot * sizeof(Record);
    Record record = {};
    ok = file.seek(offset) &&
         file.read(reinterpret_cast<uint8_t *>(&record), sizeof(record)) == sizeof(record) &&
         history_journal::validRecord(record);
  }
  file.close();
  return ok;
}

bool loadJournalFile(const char *path, Header &loaded, uint8_t &loadedIndex)
{
  File file = LittleFS.open(path, "r");
  if(!file) return false;

  Header copies[2] = {};
  const bool readOk =
    file.read(reinterpret_cast<uint8_t *>(&copies[0]), sizeof(Header)) == sizeof(Header) &&
    file.read(reinterpret_cast<uint8_t *>(&copies[1]), sizeof(Header)) == sizeof(Header);
  const size_t minimumSize = JOURNAL_DATA_OFFSET +
    (size_t)HISTORY_PHYSICAL_CAPACITY * sizeof(Record);
  const bool sizeOk = file.size() >= minimumSize;
  file.close();
  if(!readOk || !sizeOk) return false;

  int selected = history_journal::selectHeader(copies[0], copies[1]);
  if(selected < 0) return false;

  // A checksummed header is not sufficient if one of its committed records
  // is damaged. Fall back to the older valid header when its record set is intact.
  if(!validJournalRecords(path, copies[selected]))
  {
    const int fallback = 1 - selected;
    if(!history_journal::validHeader(copies[fallback]) ||
       !validJournalRecords(path, copies[fallback]))
      return false;
    selected = fallback;
  }

  loaded = copies[selected];
  loadedIndex = static_cast<uint8_t>(selected);
  return true;
}

bool writeEmptyJournal(const char *path)
{
  LittleFS.remove(path);
  File file = LittleFS.open(path, FILE_WRITE);
  if(!file) return false;

  Header fresh = {};
  fresh.count = 0;
  fresh.next = 0;
  fresh.generation = 0;
  history_journal::sealHeader(fresh);

  bool ok = file.write(reinterpret_cast<const uint8_t *>(&fresh), sizeof(fresh)) == sizeof(fresh);
  if(ok) ok = file.write(reinterpret_cast<const uint8_t *>(&fresh), sizeof(fresh)) == sizeof(fresh);

  Record empty = {};
  history_journal::sealRecord(empty);
  for(uint16_t i = 0; ok && i < HISTORY_PHYSICAL_CAPACITY; ++i)
    ok = file.write(reinterpret_cast<const uint8_t *>(&empty), sizeof(empty)) == sizeof(empty);

  file.flush();
  file.close();
  return ok;
}

// Build a separate v2 file. The v1 file is never modified or removed.
bool migrateLegacyHistory()
{
  File legacy = LittleFS.open(HISTORY_V1_PATH, "r");
  if(!legacy) return false;

  LegacyHeader oldHeader = {};
  bool ok = legacy.read(reinterpret_cast<uint8_t *>(&oldHeader), sizeof(oldHeader)) == sizeof(oldHeader) &&
            validLegacyHeader(oldHeader) &&
            legacy.size() >= sizeof(LegacyHeader) +
              (size_t)HISTORY_CAPACITY * sizeof(LegacyRecord);
  if(!ok)
  {
    legacy.close();
    return false;
  }

  LittleFS.remove(HISTORY_TEMP_PATH);
  File target = LittleFS.open(HISTORY_TEMP_PATH, FILE_WRITE);
  if(!target)
  {
    legacy.close();
    return false;
  }

  Header migrated = {};
  migrated.count = oldHeader.count;
  migrated.next = oldHeader.count % HISTORY_PHYSICAL_CAPACITY;
  migrated.generation = 0;
  history_journal::sealHeader(migrated);

  ok = target.write(reinterpret_cast<const uint8_t *>(&migrated), sizeof(migrated)) == sizeof(migrated);
  if(ok) ok = target.write(reinterpret_cast<const uint8_t *>(&migrated), sizeof(migrated)) == sizeof(migrated);

  const uint16_t oldest = (oldHeader.next + HISTORY_CAPACITY - oldHeader.count) % HISTORY_CAPACITY;
  for(uint16_t i = 0; ok && i < HISTORY_PHYSICAL_CAPACITY; ++i)
  {
    Record record = {};
    if(i < oldHeader.count)
    {
      const uint16_t oldSlot = (oldest + i) % HISTORY_CAPACITY;
      const size_t oldOffset = sizeof(LegacyHeader) + (size_t)oldSlot * sizeof(LegacyRecord);
      LegacyRecord oldRecord = {};
      ok = legacy.seek(oldOffset) &&
           legacy.read(reinterpret_cast<uint8_t *>(&oldRecord), sizeof(oldRecord)) == sizeof(oldRecord);
      if(ok)
      {
        record.timestamp = oldRecord.timestamp;
        record.frequency = oldRecord.frequency;
        record.band = oldRecord.band;
        record.mode = oldRecord.mode;
        record.rssi = oldRecord.rssi;
        record.snr = oldRecord.snr;
        history_journal::sealRecord(record);
      }
    }
    else
    {
      history_journal::sealRecord(record);
    }

    if(ok)
      ok = target.write(reinterpret_cast<const uint8_t *>(&record), sizeof(record)) == sizeof(record);
  }

  target.flush();
  target.close();
  legacy.close();
  if(!ok) return false;

  Header verified = {};
  uint8_t verifiedIndex = 0;
  if(!loadJournalFile(HISTORY_TEMP_PATH, verified, verifiedIndex) ||
     verified.count != oldHeader.count)
    return false;

  // The legacy file remains as a recoverable backup after migration.
  if(LittleFS.exists(HISTORY_V2_PATH) && !LittleFS.remove(HISTORY_V2_PATH))
    return false;
  return LittleFS.rename(HISTORY_TEMP_PATH, HISTORY_V2_PATH);
}

bool prepareJournal()
{
  Header loaded = {};
  uint8_t loadedIndex = 0;
  if(loadJournalFile(HISTORY_V2_PATH, loaded, loadedIndex))
  {
    header = loaded;
    activeHeaderIndex = loadedIndex;
    LittleFS.remove(HISTORY_TEMP_PATH);
    return true;
  }

  // Recover a fully written temporary migration before attempting another one.
  if(loadJournalFile(HISTORY_TEMP_PATH, loaded, loadedIndex))
  {
    if(LittleFS.exists(HISTORY_V2_PATH) && !LittleFS.remove(HISTORY_V2_PATH))
      return false;
    if(!LittleFS.rename(HISTORY_TEMP_PATH, HISTORY_V2_PATH))
      return false;
    if(!loadJournalFile(HISTORY_V2_PATH, loaded, loadedIndex))
      return false;
    header = loaded;
    activeHeaderIndex = loadedIndex;
    return true;
  }

  if(LittleFS.exists(HISTORY_V1_PATH))
  {
    if(!migrateLegacyHistory()) return false;
    if(!loadJournalFile(HISTORY_V2_PATH, loaded, loadedIndex)) return false;
    header = loaded;
    activeHeaderIndex = loadedIndex;
    return true;
  }

  if(!writeEmptyJournal(HISTORY_TEMP_PATH)) return false;
  if(!loadJournalFile(HISTORY_TEMP_PATH, loaded, loadedIndex)) return false;
  if(LittleFS.exists(HISTORY_V2_PATH) && !LittleFS.remove(HISTORY_V2_PATH))
    return false;
  if(!LittleFS.rename(HISTORY_TEMP_PATH, HISTORY_V2_PATH)) return false;
  if(!loadJournalFile(HISTORY_V2_PATH, loaded, loadedIndex)) return false;
  header = loaded;
  activeHeaderIndex = loadedIndex;
  return true;
}

bool writeAndVerifyRecord(File &file, uint16_t slot, const Record &record)
{
  const size_t offset = JOURNAL_DATA_OFFSET + (size_t)slot * sizeof(Record);
  if(!file.seek(offset) ||
     file.write(reinterpret_cast<const uint8_t *>(&record), sizeof(record)) != sizeof(record))
    return false;

  file.flush();
  Record check = {};
  return file.seek(offset) &&
         file.read(reinterpret_cast<uint8_t *>(&check), sizeof(check)) == sizeof(check) &&
         history_journal::validRecord(check) &&
         std::memcmp(&check, &record, sizeof(record)) == 0;
}

bool writeAndVerifyHeader(File &file, uint8_t index, const Header &value)
{
  const size_t offset = (size_t)index * sizeof(Header);
  if(!file.seek(offset) ||
     file.write(reinterpret_cast<const uint8_t *>(&value), sizeof(value)) != sizeof(value))
    return false;

  file.flush();
  Header check = {};
  return file.seek(offset) &&
         file.read(reinterpret_cast<uint8_t *>(&check), sizeof(check)) == sizeof(check) &&
         history_journal::validHeader(check) &&
         std::memcmp(&check, &value, sizeof(value)) == 0;
}

// Caller must hold historyMutex. Each record is committed independently:
// write the spare record first, then commit the alternate checksummed header.
bool historyFlushUnlocked()
{
  if(!ready || !pendingCount) return ready;

  lastFlushAttempt = millis();
  flushAttempted = true;
  File file = LittleFS.open(HISTORY_V2_PATH, "r+");
  if(!file) return false;

  uint8_t committed = 0;
  bool ok = true;
  while(ok && committed < pendingCount)
  {
    Record record = {};
    record.timestamp = pending[committed].timestamp;
    record.frequency = pending[committed].frequency;
    record.band = pending[committed].band;
    record.mode = pending[committed].mode;
    record.rssi = pending[committed].rssi;
    record.snr = pending[committed].snr;
    history_journal::sealRecord(record);

    ok = writeAndVerifyRecord(file, header.next, record);
    if(!ok) break;

    Header updated = history_journal::afterAppend(header);
    const uint8_t targetIndex = 1u - activeHeaderIndex;
    ok = writeAndVerifyHeader(file, targetIndex, updated);
    if(ok)
    {
      header = updated;
      activeHeaderIndex = targetIndex;
      ++committed;
    }
  }

  file.close();
  if(committed)
  {
    pendingCount = static_cast<uint8_t>(pendingCount - committed);
    if(pendingCount)
      std::memmove(pending, pending + committed, pendingCount * sizeof(HistoryEntry));
    lastFlush = millis();
  }

  if(ok && pendingCount == 0)
    flushAttempted = false;
  else
  {
    lastFlushAttempt = millis();
    flushAttempted = true;
  }
  return ok && pendingCount == 0;
}
}

bool historyInit()
{
  std::lock_guard<std::mutex> lock(historyMutex);
  ready = false;
  pendingCount = 0;
  lastFlushAttempt = 0;
  flushAttempted = false;

  if(!prepareJournal()) return false;
  ready = true;
  lastFlush = millis();
  return true;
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
    if(epoch >= 1704067200)
    {
      const bool retryReady = !flushAttempted ||
        (uint32_t)(now - lastFlushAttempt) >= FLUSH_RETRY_INTERVAL_MS;
      if(pendingCount >= PENDING_CAPACITY &&
         (!retryReady || !historyFlushUnlocked())) return;

      HistoryEntry entry = {};
      entry.timestamp = (uint32_t)epoch;
      entry.frequency = currentFrequency;
      entry.band = bandIdx;
      entry.mode = currentMode;
      entry.rssi = rssi;
      entry.snr = snr;

      pending[pendingCount++] = entry;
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
  if(!ready) return 0;

  // A failed flush must not hide records already committed to the journal.
  // Any still-pending entries remain queued for the next retry.
  historyFlushUnlocked();

  const uint16_t amount = header.count < capacity ? header.count : capacity;
  if(!amount) return 0;

  const uint16_t oldest =
    (header.next + HISTORY_PHYSICAL_CAPACITY - header.count) % HISTORY_PHYSICAL_CAPACITY;
  const uint16_t skip = header.count - amount;
  const uint16_t first = (oldest + skip) % HISTORY_PHYSICAL_CAPACITY;

  File file = LittleFS.open(HISTORY_V2_PATH, "r");
  if(!file) return 0;

  uint16_t copied = 0;
  for(uint16_t i = 0; i < amount; ++i)
  {
    const uint16_t slot = (first + i) % HISTORY_PHYSICAL_CAPACITY;
    const size_t offset = JOURNAL_DATA_OFFSET + (size_t)slot * sizeof(Record);
    Record record = {};
    if(!file.seek(offset) ||
       file.read(reinterpret_cast<uint8_t *>(&record), sizeof(record)) != sizeof(record) ||
       !history_journal::validRecord(record))
      break;

    entries[copied++] = {record.timestamp, record.frequency, record.band,
                         record.mode, record.rssi, record.snr};
  }
  file.close();
  return copied;
}
