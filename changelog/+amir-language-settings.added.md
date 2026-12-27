Add Persian translations for common settings values and connection modes. Preserve dictionary lookup when the English zoom-menu capitalization feature is enabled, and add native tests for language selection, translated labels, and English fallback.
Persian mode also renders translated operation-status lines and zoomed overlay messages through the RTL text renderer; English mode retains its original centered rendering.
The Wi-Fi picker and text keyboard now display their fixed prompts in Persian RTL mode, while preserving network names and measured values. Additional scanner, connection, and operation-status messages are translated. A missing utility header in the keyboard module was added after the firmware CI exposed an undeclared statusShow compile error.
The Persian terminology was refined for receiver concepts (VFO, tuning step, squelch, AGC/attenuation, and AVC) and additional RDS profile and operation labels were translated. Technical abbreviations remain unchanged for clarity.
The About help page now displays its user instructions in Persian RTL mode; firmware identifiers, URLs, author names, and technical diagnostics remain unchanged.
Additional menu-value coverage includes built-in themes, keyboard title and hints, Wi-Fi security labels, amplifier class, UTC label, and calibration units. The memory page title is now Persian in Persian mode. Native language tests cover the added dictionary entries and English fallback.
Dynamic network status messages now translate fixed prefixes and connector words while preserving the live SSID, receiver name, IP address, and host name. Added native tests for these dynamic strings and their value preservation.
Persian menu wording was shortened to suit the 88-pixel sidebar. Technical identifiers and numerical receiver values remain unchanged. Unit tests cover the compact labels and dynamic network status translation.
Final sidebar-fit adjustments shorten Seek, Date/Time, Off Timer, and Wi-Fi Manager labels further. RDS profile identifiers remain unchanged as technical selections.
Smart Scan's dynamic DX, LIVE, and VAR labels now translate their fixed prefixes while retaining measured RSSI/SNR values and counters.
Short scanner prompts were tightened for the narrow sidebar and added to the language unit tests.
The Persian text-entry cursor now follows the measured visual end of shaped RTL input instead of remaining pinned to the screen edge.
Completed the remaining status-message catalog for OTA updates, DSP patch errors/fallback, DX tune status, and Wi-Fi power errors. Added unit assertions for representative messages.
Localized the remaining AM/SSB DSP patch loading overlays; added corresponding native language assertions.
Shortened the eInk theme label to fit the sidebar; retained branded theme names.
Smart Scan's Persian review rows now use compact RSSI/SNR summaries and frequency-plus-SNR candidate labels to avoid clipping in the narrow sidebar.
Shortened Persian About/QR help prompts to fit the narrow text column beside the QR code; added tests for representative labels.
Shortened Wi-Fi scan/error prompts and encoder hints to fit the full-width picker; tightened the About return-path instruction and added tests.
Arabic/Persian broadcast station names, RDS radio text, and program information now use contextual shaping and RTL rendering when their script is detected; the broadcast wording itself remains unchanged.
