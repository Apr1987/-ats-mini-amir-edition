# AMIR Smart Keyboard

AMIR EDITION includes a full-screen QWERTY keyboard designed for the 320×170 receiver display. It is operated with the existing rotary encoder and push button; no touchscreen is required.

## Controls

- Rotate the encoder to move the highlight.
- Short press to choose a character or action.
- Long press to cancel the current text entry.
- **ABC** cycles lowercase, uppercase, and symbol/number pages.
- **SPC** inserts a space.
- **<** and **>** move the insertion cursor.
- **DEL** removes the character before the cursor.
- **CLR** clears the complete input.
- **OK** accepts the text; **X** cancels.

## Connect to a Wi-Fi network

Open **Settings → Wi-Fi Manager**. Enter the network SSID, press **OK**, then enter its password. Password characters are masked on screen. An empty password is accepted for an open network; secured WPA/WPA2 passphrases must be 8–63 characters.

The entered network is saved in the receiver's existing three-network credential list. If the SSID already exists, its credentials are updated. Otherwise the first empty slot is used; when all three slots are occupied, slot 1 is replaced. The firmware enables station mode automatically when Wi-Fi was Off or Sync Only. If the receiver was running its own access point, AP+Station mode is selected so the receiver's access point remains available.

This first version accepts a manually entered SSID and enables hidden-network probing for the saved network. It does not yet show a live scan list of nearby access points. The ESP32-S3 radio supports 2.4 GHz Wi-Fi only; a 5 GHz-only network cannot be used. The keyboard uses ASCII letters, digits, and common symbols; non-ASCII SSIDs are not supported in this initial version.

## Edit a saved station name

Select an occupied Memory slot, then long-press the encoder button to open the name editor. Enter the label and choose **OK** to save it to receiver memory. The existing memory format provides nine printable bytes for the label, so this initial editor is limited to nine ASCII characters. Empty memory slots must first be populated with a frequency.

## Scope and safety

The password is masked while typing and stored using the receiver's existing network Preferences storage, matching the existing web Wi-Fi configuration mechanism. This feature does not display saved passwords. The keyboard is a local receiver UI and does not send typed text to a remote service.

The keyboard module is reusable for future editable text fields. Browser-side DX favorite metadata remains managed on the web page and is not automatically edited by this on-device keyboard yet.
