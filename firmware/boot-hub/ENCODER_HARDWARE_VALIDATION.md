# BOOT HUB hardware input validation

## Encoder input adapter

EspIdfEncoderInput is the ESP-IDF GPIO implementation of the platform-neutral IEncoderInput interface. The quadrature and button timing logic lives in EncoderDecoder so it can be host-tested without ESP-IDF headers.

- Uses the ATS Mini V4 encoder A/B/button pins from board_profile.hpp.
- Emits one detent per four valid quadrature transitions.
- Uses internal pull-ups and active-low button handling.
- Applies a 25 ms button debounce interval.
- Emits a short press on release below 700 ms and a long press at or above 700 ms.
- Does not install GPIO interrupts; poll() is intended for a regular UI input task and should not be called from an ISR.

## Hardware validation checklist

1. Confirm encoder GPIO assignments against the exact ATS Mini V4 PCB revision.
2. Build OSPI and QSPI profiles independently with the selected ESP-IDF version.
3. Verify clockwise and counter-clockwise movement; invert direction mapping if the physical encoder orientation requires it.
4. Verify one event per mechanical detent at slow and fast rotation speeds.
5. Verify button bounce does not create duplicate events.
6. Verify short and long press boundaries around 700 ms.
7. Verify no event is generated while the encoder is untouched.

The adapter is not activated from app_main() yet. The UI runtime and display backend must be integrated before enabling a continuous input loop. No flash writes or partition changes are part of this adapter.
