#ifndef EIBI_H
#define EIBI_H

#include <stdint.h>
#include <stddef.h>

#pragma pack(push, 1)
enum EiBiFilterField : uint8_t { EIBI_FILTER_ALL, EIBI_FILTER_STATION, EIBI_FILTER_COUNTRY, EIBI_FILTER_LANGUAGE, EIBI_FILTER_TARGET, EIBI_FILTER_DAYS, EIBI_FILTER_TX_SITE, EIBI_FILTER_FREQUENCY, EIBI_FILTER_PERSISTENCE, EIBI_FILTER_COUNT };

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
  char txSite[16];
  char persistence[4];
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
void eibiFullSetFilter(uint8_t field, const char *query);
const char *eibiFullFilterQuery();
const char *eibiFullFilterQueryForField(uint8_t field);
uint8_t eibiFullFilterField();
uint8_t eibiFullActiveFilterCount();
void eibiFullClearFilters();
size_t eibiFullFilteredCount();
bool eibiFullFilteredRead(size_t position, EiBiEntry *entry);
bool eibiLoadSchedule();
const StationSchedule *eibiLookup(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset=NULL);
const StationSchedule *eibiPrev(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset);
const StationSchedule *eibiNext(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset);
const StationSchedule *eibiAtSameFreq(uint8_t hour, uint8_t minute, size_t *offset, bool same);

#endif // EIBI_H
