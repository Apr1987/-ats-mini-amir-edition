#ifndef HISTORY_JOURNAL_H
#define HISTORY_JOURNAL_H

#include <stdint.h>
#include <stddef.h>

namespace history_journal
{
constexpr uint32_t MAGIC = 0x414D4852; // "AMHR"
constexpr uint16_t VERSION = 2;
constexpr uint16_t LOGICAL_CAPACITY = 128;
constexpr uint16_t PHYSICAL_CAPACITY = LOGICAL_CAPACITY + 1;

struct __attribute__((packed)) Header
{
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  uint16_t next;
  uint16_t reserved;
  uint32_t generation;
  uint32_t checksum;
};

struct __attribute__((packed)) Record
{
  uint32_t timestamp;
  uint32_t frequency;
  uint8_t band;
  uint8_t mode;
  uint8_t rssi;
  uint8_t snr;
  uint32_t checksum;
};

static_assert(sizeof(Header) == 20, "Unexpected journal header layout");
static_assert(sizeof(Record) == 16, "Unexpected journal record layout");

inline uint32_t crc32(const uint8_t *data, size_t length)
{
  uint32_t crc = 0xFFFFFFFFu;
  for(size_t i = 0; i < length; ++i)
  {
    crc ^= data[i];
    for(uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

inline void sealHeader(Header &header)
{
  header.magic = MAGIC;
  header.version = VERSION;
  header.checksum = crc32(reinterpret_cast<const uint8_t *>(&header),
                          offsetof(Header, checksum));
}

inline bool validHeader(const Header &header)
{
  return header.magic == MAGIC &&
         header.version == VERSION &&
         header.count <= LOGICAL_CAPACITY &&
         header.next < PHYSICAL_CAPACITY &&
         header.checksum == crc32(reinterpret_cast<const uint8_t *>(&header),
                                  offsetof(Header, checksum));
}

// Generation ordering uses serial-number arithmetic. A delta in the forward
// half of uint32_t space is newer; the ambiguous half-range is not newer.
inline bool isNewerGeneration(uint32_t candidate, uint32_t reference)
{
  const uint32_t delta = candidate - reference;
  return delta != 0u && delta < 0x80000000u;
}

// Returns 0 or 1 for the selected copy, or -1 if neither copy is valid.
inline int selectHeader(const Header &first, const Header &second)
{
  const bool firstValid = validHeader(first);
  const bool secondValid = validHeader(second);
  if(!firstValid) return secondValid ? 1 : -1;
  if(!secondValid) return 0;
  return isNewerGeneration(second.generation, first.generation) ? 1 : 0;
}

// Plan the metadata for one append. The caller must write the record into
// current.next and verify it before committing this alternate header.
inline Header afterAppend(const Header &current)
{
  Header next = current;
  if(next.count < LOGICAL_CAPACITY) ++next.count;
  next.next = static_cast<uint16_t>((next.next + 1) % PHYSICAL_CAPACITY);
  ++next.generation;
  sealHeader(next);
  return next;
}

inline void sealRecord(Record &record)
{
  record.checksum = crc32(reinterpret_cast<const uint8_t *>(&record),
                          offsetof(Record, checksum));
}

inline bool validRecord(const Record &record)
{
  return record.checksum == crc32(reinterpret_cast<const uint8_t *>(&record),
                                  offsetof(Record, checksum));
}
} // namespace history_journal

#endif // HISTORY_JOURNAL_H
