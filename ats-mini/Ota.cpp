#include "Ota.h"

// OTA is deliberately disabled while AMIR EDITION is used under Diamond Dual Boot.
// The Arduino Update API selects the next OTA partition and can therefore target
// the other firmware slot. Re-enable only after a boot-manager-aware updater exists.

bool otaBegin(size_t) { return false; }
bool otaWrite(uint8_t *, size_t) { return false; }
bool otaFinish() { return false; }
void otaEndUpload() {}
OtaStatus otaStatus()
{
  return {OTA_DISABLED, "OTA is disabled while Diamond Dual Boot is active. Update through Diamond."};
}
bool otaRequestLatest(bool) { return false; }
void otaTick() {}
