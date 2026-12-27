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

int main()
{
  testHeaderValidationAndSelection();
  testGenerationWrap();
  testSpareSlotRing();
  testRecordChecksum();
}
