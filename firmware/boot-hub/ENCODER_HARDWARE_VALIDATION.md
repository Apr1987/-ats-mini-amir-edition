# BOOT HUB hardware input validation

## Encoder input adapter

`EspIdfEncoderInput` is the ESP-IDF GPIO implementation of the platform-neutral `IEncoderInput` interface. Quadrature and button timing logic lives in `EncoderDecoder` so it can be host-tested without ESP-IDF headers.

- Uses ATS Mini V4 encoder A/B/button pins from `board_profile.hpp`: GPIO 2, GPIO 1 and GPIO 21.
- Emits one detent per four valid quadrature transitions.
- Uses internal pull-ups and active-low button handling.
- Applies a 25 ms button debounce interval.
- Emits a short press on release below 700 ms and a long press at or above 700 ms.
- Does not install GPIO interrupts; `poll()` is called from the regular UI loop.

## Current application integration

`app_main()` constructs `EspIdfEncoderInput` and calls `initialize()`. If GPIO initialization fails, it logs an error and stays in a safe delay loop. On success, the encoder is polled by `UiRuntime::step()` every 5 ms and its events are routed to the UI controller (or Wi-Fi UI when that page is active).

This adapter is integrated in the current bring-up application, but its behavior has not yet been verified on the physical ATS Mini. It performs no flash writes.

## Hardware validation checklist

1. Confirm encoder GPIO assignments against the exact ATS Mini V4 PCB revision.
2. Verify clockwise and counter-clockwise movement; adjust direction mapping only if physical orientation requires it.
3. Verify one event per mechanical detent at slow and fast rotation speeds.
4. Verify button bounce does not create duplicate events.
5. Verify short and long press boundaries around 700 ms.
6. Verify no event is generated while the encoder is untouched.
7. Leave the UI running for an extended period and check for missed events, stuck input or watchdog resets.

Host tests validate the decoder logic. Only a physical test can confirm the board wiring, direction and real switch behavior.
