#include "../HistoryJournal.h"
#include <cassert>
#include <cstring>

using namespace history_journal;

static Header emptyHeader(uint32_t generation = 0)
{
  Header h = {};
  h.count = 0;
  h.next = 0;
  h.generation = generation;
  sealHeader(h);
  return h;
}

static void testHeaderValidationAndSelection()
{
  Header a = emptyHeader(10);
  Header b = emptyHeader(11);
  assert(validHeader(a) && validHeader(b));
  assert(selectHeader(a, b) == 1);
  assert(selectHeader(b, a) == 0);

  b.checksum ^= 1;
  assert(!validHeader(b));
  assert(selectHeader(a, b) == 0);
  assert(selectHeader(b, b) == -1);
}

static void testGenerationWrap()
{
  assert(isNewerGeneration(0, 0xFFFFFFFFu));
  assert(!isNewerGeneration(0xFFFFFFFFu, 0));

  // Equal generations and the exactly-half-range case are ambiguous.
  assert(!isNewerGeneration(42u, 42u));
  assert(!isNewerGeneration(0x80000000u, 0u));
  assert(!isNewerGeneration(0u, 0x80000000u));

  // The largest unambiguous forward delta is newer.
  assert(isNewerGeneration(0x7FFFFFFFu, 0u));
  assert(!isNewerGeneration(0x80000001u, 0u));
}

static void testSpareSlotRing()
{
  Header h = emptyHeader();
  for(uint16_t i = 1; i <= LOGICAL_CAPACITY; ++i)
  {
    h = afterAppend(h);
    assert(validHeader(h));
    assert(h.count == i);
    assert(h.next == i);
  }

  // At capacity, the next slot is the one spare physical slot.
  assert(h.count == LOGICAL_CAPACITY);
  assert(h.next == LOGICAL_CAPACITY);

  h = afterAppend(h);
  assert(h.count == LOGICAL_CAPACITY);
  assert(h.next == 0);
  assert(h.generation == LOGICAL_CAPACITY + 1);
}

static void testRecordChecksum()
{
  Record record = {};
  record.timestamp = 1800000000u;
  record.frequency = 9870000u;
  record.band = 3;
  record.mode = 2;
  record.rssi = 41;
  record.snr = 17;
  sealRecord(record);
  assert(validRecord(record));

  record.frequency++;
  assert(!validRecord(record));
}


struct JournalModel
{
  Header headers[2];
  Record records[PHYSICAL_CAPACITY];
  uint8_t activeHeader;
};

static void initializeModel(JournalModel &model)
{
  std::memset(&model, 0, sizeof(model));
  model.headers[0] = emptyHeader();
  model.headers[1] = emptyHeader();
  for(uint16_t i = 0; i < PHYSICAL_CAPACITY; ++i)
    sealRecord(model.records[i]);
}

static Record makeRecord(uint32_t timestamp, uint32_t frequency)
{
  Record record = {};
  record.timestamp = timestamp;
  record.frequency = frequency;
  record.band = 2;
  record.mode = 1;
  record.rssi = 37;
  record.snr = 14;
  sealRecord(record);
  return record;
}

// Models the firmware's ordering: write and verify the spare record first,
// then commit the alternate header. A cut before the header must leave the
// previous committed view recoverable.
static void modelAppend(JournalModel &model, const Record &record, bool cutBeforeHeader)
{
  const Header current = model.headers[model.activeHeader];
  model.records[current.next] = record;
  if(cutBeforeHeader) return;

  const Header updated = afterAppend(current);
  const uint8_t target = static_cast<uint8_t>(1u - model.activeHeader);
  model.headers[target] = updated;
  model.activeHeader = target;
}

static bool modelHeaderRecordsValid(const JournalModel &model, const Header &candidate)
{
  if(!validHeader(candidate)) return false;
  const uint16_t oldest = static_cast<uint16_t>(
    (candidate.next + PHYSICAL_CAPACITY - candidate.count) % PHYSICAL_CAPACITY);
  for(uint16_t i = 0; i < candidate.count; ++i)
  {
    const uint16_t slot = static_cast<uint16_t>((oldest + i) % PHYSICAL_CAPACITY);
    if(!validRecord(model.records[slot])) return false;
  }
  return true;
}

static int recoverModel(const JournalModel &model, Header &recovered)
{
  int selected = selectHeader(model.headers[0], model.headers[1]);
  if(selected < 0) return -1;

  if(!modelHeaderRecordsValid(model, model.headers[selected]))
  {
    const int fallback = 1 - selected;
    if(!modelHeaderRecordsValid(model, model.headers[fallback])) return -1;
    selected = fallback;
  }

  recovered = model.headers[selected];
  return selected;
}

static void testPowerLossBeforeHeaderCommit()
{
  JournalModel model;
  initializeModel(model);
  const Record first = makeRecord(1800000001u, 7100000u);
  const Record interrupted = makeRecord(1800000002u, 7200000u);

  modelAppend(model, first, false);
  modelAppend(model, interrupted, true); // Simulated power loss after record write.

  Header recovered = {};
  assert(recoverModel(model, recovered) >= 0);
  assert(recovered.count == 1);
  const uint16_t oldest = static_cast<uint16_t>(
    (recovered.next + PHYSICAL_CAPACITY - recovered.count) % PHYSICAL_CAPACITY);
  assert(model.records[oldest].timestamp == first.timestamp);
  assert(model.records[oldest].frequency == first.frequency);
}

static void testPowerLossDuringSpareRecordWrite()
{
  JournalModel model;
  initializeModel(model);
  const Record first = makeRecord(1800000011u, 8100000u);
  modelAppend(model, first, false);

  // Simulate a torn write in the unused spare slot. Its checksum is invalid,
  // but the active header still describes only the previously committed data.
  const uint16_t spare = model.headers[model.activeHeader].next;
  model.records[spare] = makeRecord(1800000012u, 8200000u);
  model.records[spare].checksum ^= 0x10u;

  Header recovered = {};
  assert(recoverModel(model, recovered) >= 0);
  assert(recovered.count == 1);
}

static void testPowerLossAfterHeaderCommit()
{
  JournalModel model;
  initializeModel(model);
  const Record first = makeRecord(1800000021u, 9100000u);
  const Record second = makeRecord(1800000022u, 9200000u);

  modelAppend(model, first, false);
  modelAppend(model, second, false); // Header commit completed before power loss.

  Header recovered = {};
  assert(recoverModel(model, recovered) >= 0);
  assert(recovered.count == 2);
  const uint16_t oldest = static_cast<uint16_t>(
    (recovered.next + PHYSICAL_CAPACITY - recovered.count) % PHYSICAL_CAPACITY);
  assert(model.records[oldest].timestamp == first.timestamp);
  assert(model.records[(oldest + 1) % PHYSICAL_CAPACITY].timestamp == second.timestamp);
}


static void testFallbackToOlderHeaderWhenNewestRecordIsCorrupt()
{
  JournalModel model;
  initializeModel(model);
  const Record first = makeRecord(1800000031u, 10100000u);
  const Record second = makeRecord(1800000032u, 10200000u);

  modelAppend(model, first, false);
  modelAppend(model, second, false);

  // The newest header commits both records. Damage its newest record and
  // verify recovery falls back to the older header's one-record view.
  const uint16_t newestSlot = static_cast<uint16_t>(
    (model.headers[model.activeHeader].next + PHYSICAL_CAPACITY - 1) %
    PHYSICAL_CAPACITY);
  model.records[newestSlot].checksum ^= 0x80u;

  Header recovered = {};
  assert(recoverModel(model, recovered) >= 0);
  assert(recovered.count == 1);
  const uint16_t oldest = static_cast<uint16_t>(
    (recovered.next + PHYSICAL_CAPACITY - recovered.count) % PHYSICAL_CAPACITY);
  assert(model.records[oldest].timestamp == first.timestamp);
}

int main()
{
  testHeaderValidationAndSelection();
  testGenerationWrap();
  testSpareSlotRing();
  testRecordChecksum();
  testPowerLossBeforeHeaderCommit();
  testPowerLossDuringSpareRecordWrite();
  testPowerLossAfterHeaderCommit();
  testFallbackToOlderHeaderWhenNewestRecordIsCorrupt();
}
