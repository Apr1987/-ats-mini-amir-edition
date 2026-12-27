#pragma once

#include <cstdint>

namespace amir::boot_hub {

enum class Locale : std::uint8_t { English = 0, Persian = 1 };
enum class TextDirection : std::uint8_t { LeftToRight, RightToLeft };

enum class TextKey : std::uint8_t {
  Brand, InstalledProjects, OnlineCatalog, StorageManager, Wifi,
  BackupRestore, Settings, Recovery, Language, About,
  ScanNetworks, SavedNetworks, ConnectionStatus, CheckForUpdates,
  UpdateBootHub, Confirm, Cancel, Ready, NoProjects,
  Connecting, Connected, Disconnected, UpdateAvailable,
  VerifyingUpdate, InstallingUpdate, UpdateFailed, Count
};

const char* localizedText(Locale locale, TextKey key);
TextDirection textDirection(Locale locale);
const char* localeCode(Locale locale);

}  // namespace amir::boot_hub
