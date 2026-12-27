#ifndef HISTORY_H
#define HISTORY_H

#include <stdint.h>

// Initialize the bounded reception history stored in LittleFS.
bool historyInit();

// Observe receiver state from the main loop. A reception is recorded only
// after the same frequency/mode/band has remained selected for five seconds.
void historyTick();

// Flush pending records to flash. Safe to call during orderly shutdown.
bool historyFlush();

// Number of persisted records currently available (0..128).
uint16_t historyCount();

#endif // HISTORY_H
