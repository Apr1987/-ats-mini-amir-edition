#ifndef HISTORY_H
#define HISTORY_H

#include <stdint.h>

struct HistoryEntry
{
  uint32_t timestamp;
  uint32_t frequency;
  uint8_t band;
  uint8_t mode;
  uint8_t rssi;
  uint8_t snr;
};

// Initialize the bounded reception history stored in LittleFS.
bool historyInit();

// Observe receiver state from the main loop. A reception is recorded only
// after the same frequency/mode/band has remained selected for five seconds.
void historyTick();

// Flush pending records to flash. Safe to call during orderly shutdown.
bool historyFlush();

// Number of persisted records currently available (0..128).
uint16_t historyCount();

// Copy the newest committed records into caller-owned memory, oldest first.
// A pending flush is attempted first; committed records remain readable if it fails.
uint16_t historyReadRecent(HistoryEntry *entries, uint16_t capacity);

#endif // HISTORY_H
