# AMIR Smart Keyboard

The on-device keyboard is operated with the existing rotary encoder and push button; no touchscreen is required.

## Character pages

- lowercase English
- uppercase English
- numbers and common symbols
- Persian letters

Input is stored as UTF-8. Cursor movement, Backspace, and truncation operate on complete UTF-8 code points. Persian keyboard text is passed through the AMIR contextual-shaping and bounded RTL rendering path when displayed. The RTL implementation is intentionally limited and is not a complete Unicode Bidirectional Algorithm.

## Controls

- Rotate the encoder to move the highlight.
- Short press to choose a character or action.
- Long press to cancel the current text entry.
- **FA/EN** cycles lowercase, uppercase, symbols, and Persian pages.
- **SPC** inserts a space.
- **<** and **>** move the insertion cursor.
- **DEL** removes the character before the cursor.
- **CLR** clears the complete input.
- **OK** accepts the text; **X** cancels.

## Wi-Fi manager

Open **Settings → Wi-Fi Manager**. The manager scans visible 2.4 GHz access points and displays SSID, signal level, channel, and security status. Select a network with the encoder, then enter its password. A Rescan option refreshes the list; manual SSID entry remains available for hidden networks.

The scan temporarily enables station mode. An existing access point is preserved in AP+Station mode, and the previous Wi-Fi mode is restored when the picker is cancelled or a network is selected. Password characters are masked. SSIDs are limited to 32 bytes and passphrases to 63 bytes by the existing ESP32/network interface. Persian UTF-8 SSIDs are accepted only when the complete encoded byte sequence fits the limit. ESP32-S3 Wi-Fi is 2.4 GHz only.

## Extended memory labels

The legacy memory structure retains its original nine-byte ASCII field. AMIR EDITION stores extended labels separately in non-volatile Preferences, supports up to 48 UTF-8 bytes, and clears a label when its memory slot is erased or reassigned to a different frequency, mode, or band. This preserves compatibility with the original memory-record layout. Long-press an occupied memory slot to open its label editor. Persian labels use the Persian shaping/RTL rendering path, subject to the limitations described above.

## Automated checks and remaining validation

The UTF-8 helpers are isolated in `KeyboardUtf8.h` and have native unit tests for Persian and mixed text, malformed sequences, cursor movement, and safe truncation. Firmware CI and physical-device checks remain separate gates. On ATS Mini V4, verify AP+Station behavior, hidden-network entry, credential handling, memory-label persistence, and Persian text fit on the LCD.
