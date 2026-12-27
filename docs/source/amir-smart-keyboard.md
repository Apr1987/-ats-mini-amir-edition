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

The Wi-Fi manager first scans nearby visible 2.4 GHz access points and shows their SSID, signal level, channel, and whether they are open or secured. Select a network with the encoder, then enter its password. A Rescan option refreshes the list, and a manual SSID option remains available for hidden networks. The scan temporarily uses station mode; an existing access point is preserved in AP+Station mode, and the previous Wi-Fi mode is restored if the picker is cancelled.

## Memory labels

The legacy memory structure stores a nine-byte label field. That field cannot safely hold general Persian labels, whose UTF-8 encoding requires multiple bytes per character. Until a separate versioned label store is implemented, the editor explicitly rejects non-ASCII labels instead of silently truncating them. Persian entry remains available for Wi-Fi SSIDs and reusable text input.

## Scope

UTF-8 editing primitives are now isolated in `KeyboardUtf8.h` and covered by `make test`. This is not a Persian glyph renderer or Arabic shaping engine. Firmware build and on-device validation remain pending.
