# BOOT HUB Wi-Fi hardware integration

## Current implementation

- `WifiService` remains platform-neutral and is covered by host-side tests.
- `EspIdfWifiDriver` is the ESP-IDF station-mode adapter for scanning,
  connecting, disconnecting, reading the active SSID and reading the IPv4
  address.
- The adapter does not persist credentials. Credential storage is a separate
  interface and must not be backed by plaintext NVS in a production build.
- The adapter is compiled as part of the ESP-IDF component but is not started
  from `app_main()` yet. This avoids silently enabling Wi-Fi before the
  manager UI and credential policy are ready.

## Hardware validation checklist

1. Confirm the exact ESP-IDF version used by the target build.
2. Build the OSPI profile and QSPI profile independently.
3. On a backed-up development unit, initialize the station adapter.
4. Scan visible and hidden access points; compare SSID, RSSI, channel and
   security classification with a second device.
5. Connect to a WPA2 network and verify the active SSID and DHCP IPv4 address.
6. Verify open-network handling, wrong-password failure and access-point loss.
7. Verify disconnect, reconnect and repeated scan/connect cycles.
8. Verify that no password or credential bytes appear in logs or crash output.

## Safety boundary

Do not write Wi-Fi credentials to persistent storage until a dedicated
credential-store implementation and its flash-encryption / NVS-encryption
requirements have been validated for the actual device configuration.
No partition table or device flash operation is part of this change.
