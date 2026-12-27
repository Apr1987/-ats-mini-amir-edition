# AMIR Smart Keyboard

The on-device keyboard is operated with the existing rotary encoder and push button; no touchscreen is required.

## Character pages

- lowercase English
- uppercase English
- numbers and common symbols
- Persian letters (UTF-8 input)

The Persian page accepts UTF-8 code points. Cursor movement and Backspace operate on complete UTF-8 code points, and input truncation respects character boundaries. A native unit test covers Persian text, mixed Latin/Persian strings, malformed sequences, cursor movement, and safe truncation.

**Display limitation:** the current LovyanGFX built-in Font0/Font2 fonts are not a complete Persian shaping and bidirectional text stack. The keyboard can store and pass UTF-8 input, but correct contextual joining, right-to-left visual ordering, and glyph coverage still require a dedicated font/rendering implementation. Do not treat Persian text rendering as complete yet.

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

## Wi-Fi entry

Open **Settings → Wi-Fi Manager**. Enter the SSID, press **OK**, then enter its password. Password characters are masked. SSIDs are limited to 32 bytes and passphrases to 63 bytes by the existing ESP32/network interface. Persian UTF-8 SSIDs are accepted only when the complete encoded byte sequence fits the limit. The ESP32-S3 supports 2.4 GHz Wi-Fi only.

The Wi-Fi manager scans nearby visible 2.4 GHz access points and shows their SSID, signal level, channel, and security status. Select a network with the encoder, then enter its password. A Rescan option refreshes the list, and manual SSID entry remains available for hidden networks. The scan temporarily enables station mode; an existing access point is preserved in AP+Station mode, and the previous Wi-Fi mode is restored when the picker is cancelled or a network is selected.

## Memory labels

The legacy memory structure still stores its original nine-byte ASCII field. AMIR EDITION stores extended labels separately in non-volatile preferences, supports up to 48 UTF-8 bytes, and clears a label when its memory slot is erased or reassigned to a different frequency, mode, or band. This preserves compatibility with the original memory-record layout. Persian labels can be entered and persisted, but correct Persian glyph rendering, contextual joining, and right-to-left layout are still pending; until that renderer is added, Persian text may not display correctly on the radio.

## Scope

UTF-8 editing primitives are now isolated in `KeyboardUtf8.h` and covered by `make test`. This is not a Persian glyph renderer or Arabic shaping engine. Firmware build and on-device validation remain pending.
