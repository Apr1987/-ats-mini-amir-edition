#ifndef EIBI_H
#define EIBI_H

#include <stdint.h>
#include <stddef.h>

#pragma pack(push, 1)
struct EiBiEntry
{
  uint32_t freq10;       // Frequency in 100 Hz units
  uint16_t startMinute;  // UTC minutes, 0..1439
  uint16_t endMinute;    // UTC minutes, 0..1440
  char days[16];
  char country[4];
  char station[40];
  char language[8];
  char target[8];
  char remarks[16];
  char priority[4];
  char startDate[10];
  char stopDate[10];
};
#pragma pack(pop)

struct BandLabel
{
  uint16_t freq_start;  // Starting frequency
  uint16_t freq_end;    // Ending frequency
  const char *name;     // Band name
};

struct StationSchedule
{
  uint16_t freq;        // Frequency in kHz
  int8_t   start_h;     // Starting hour (0..23, -1 = any)
  int8_t   start_m;     // Starting minute
  int8_t   end_h;       // Ending hour
  int8_t   end_m;       // Ending minute
  char     name[32];    // Station name (UTF-8)
};

bool eibiAvailable();
bool eibiFullAvailable();
bool eibiLoadFullSchedule();
size_t eibiFullCount();
bool eibiFullRead(size_t index, EiBiEntry *entry);
bool eibiFullIsOnAir(const EiBiEntry *entry);
bool eibiFullIsReceived(const EiBiEntry *entry);
bool eibiLoadSchedule();
const StationSchedule *eibiLookup(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset=NULL);
const StationSchedule *eibiPrev(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset);
const StationSchedule *eibiNext(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset);
const StationSchedule *eibiAtSameFreq(uint8_t hour, uint8_t minute, size_t *offset, bool same);

#endif // EIBI_H
