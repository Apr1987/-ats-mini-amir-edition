# Persian UI localization

## Status

The receiver currently has no complete text-localization layer. Its menu, status, and overlay strings are drawn directly from English literals. The keyboard accepts Persian UTF-8 input, but that does not provide Persian glyph rendering, Arabic joining, or right-to-left layout.

Do not enable a Persian language option until all three display requirements are available. Showing unshaped UTF-8 through the existing bitmap fonts would produce missing glyphs or disconnected letters and would be a regression, not localization.

## First implementation increment\n\nA small allocation-free contextual-shaping primitive now exists in `ats-mini/PersianText.cpp`, with a public interface in `PersianText.h`. It validates UTF-8, shapes common Arabic letters and the Persian-specific peh, tcheh, jeh, kaf, gaf, and yeh forms, respects ZWNJ as a joining break, and keeps output in logical order. Native assertions cover a joined beh-alef sequence, ZWNJ, Latin passthrough, malformed UTF-8, and output-capacity failure. This is a foundational text-preparation step only: it is not yet wired into drawing, does not implement the Unicode bidirectional algorithm, and does not provide a Persian glyph font.\n\n## Rendering findings

The project uses LovyanGFX and its built-in bitmap fonts for the 320 × 170 display. LovyanGFX documents Unicode font support through efont and U8g2 font adapters. The efont language bundles currently exposed by its upstream project cover ASCII, CJK, Chinese, Japanese, Korean, and Traditional Chinese, not Arabic/Persian. Therefore the existing efont bundles are not a ready-made Persian font. LovyanGFX's U8g2 adapter is a more promising route for a custom generated Arabic/Persian glyph subset, but Unicode glyph lookup alone does not perform Arabic contextual shaping or bidirectional layout.

The implementation therefore needs two distinct stages:

1. **Text preparation:** validate UTF-8, shape Persian/Arabic letters into the correct contextual presentation forms, preserve combining marks, and apply a bounded bidirectional pass so Latin tokens, numbers, frequencies, and units remain in readable order.
2. **Glyph rendering:** generate and include a compact, licensed U8g2-compatible font subset containing the required Persian/Arabic presentation forms and punctuation, then render the prepared text through LovyanGFX's U8g2 font adapter.

The font must be subsetted for the actual UI vocabulary and supported characters. Loading a full desktop font into internal RAM is not appropriate for this ESP32-S3 target.

## Integration strategy

- Keep English as the default and preserve every existing English label.
- Add a persisted language setting only after the Persian renderer is ready.
- Centralize translated strings behind stable message IDs. Do not scatter language-specific ternaries through menu code.
- Route menu labels, settings, overlays, operation status, scanner/review screens, learning pages, and AMIR EDITION web-independent display text through the same localization interface.
- Keep technical identifiers such as AM, FM, USB, LSB, SSB, MHz, kHz, RSSI, and SNR stable where translating them would reduce clarity.
- Use right-aligned layout for Persian prose while retaining deliberate left-to-right islands for frequencies, numbers, and technical abbreviations.
- Measure each rendered string against the 320-pixel display and provide shorter Persian variants where needed.
- Keep the existing English interface as a safe fallback whenever a translation or glyph is unavailable.

## Validation gates

A Persian menu build is not complete until all of these pass:

1. UTF-8 decoding and shaping cover the Persian alphabet, joined and isolated forms, hamza variants, ZWNJ, punctuation, and mixed Persian/Latin/numeric strings.
2. The font contains every code point emitted by the shaping stage.
3. Text measurement and drawing agree on glyph advances and baselines.
4. Long menu labels, two-line status messages, and mixed frequency strings fit without clipping or reversed technical tokens.
5. English mode remains visually unchanged.
6. The firmware compiles for the receiver's `esp32s3-ospi` profile and is checked on the actual 320 × 170 display before Persian is made selectable.

## Current release rule

Until these gates pass, English remains the only selectable display language. Persian keyboard input and saved station labels remain separate features; neither implies Persian menu support.
