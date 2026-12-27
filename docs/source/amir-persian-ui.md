# Persian UI localization

## Status

The receiver currently has no complete text-localization layer. Its menu, status, and overlay strings are drawn directly from English literals. The keyboard accepts Persian UTF-8 input. A first isolated rendering path now draws Persian keycaps and non-ASCII text in the keyboard input field using contextual shaping, a bounded RTL pass, and the bundled U8g2 font. The rest of the interface is still English.

Do not enable a Persian language option until all three display requirements are available. Showing unshaped UTF-8 through the existing bitmap fonts would produce missing glyphs or disconnected letters and would be a regression, not localization.

## First implementation increment

A small allocation-free contextual-shaping and visual-order primitive now exists in `ats-mini/PersianText.cpp`, with a public interface in `PersianText.h`. It validates UTF-8, shapes common Arabic letters and the Persian-specific peh, tcheh, jeh, kaf, gaf, and yeh forms, respects ZWNJ as a joining break, and keeps shaped output in logical order. A separate bounded visual-order pass reverses RTL runs while preserving LTR technical tokens and numerals. Native assertions cover joined letters, ZWNJ, Latin passthrough, mixed Persian/Latin ordering, malformed UTF-8, and output-capacity failure. This is a constrained UI-oriented bidi pass, not a complete implementation of Unicode UAX #9, and the text-preparation helpers are now called by the isolated `drawPersianText()` drawing helper, and the keyboard's Persian keycaps and non-ASCII input preview now use this helper. The normal menu and status rendering paths are not yet localized.

## Rendering findings

The project uses LovyanGFX and its built-in bitmap fonts for the 320 × 170 display. LovyanGFX documents Unicode font support through efont and U8g2 font adapters. The efont language bundles currently exposed by its upstream project cover ASCII, CJK, Chinese, Japanese, Korean, and Traditional Chinese, not Arabic/Persian. Therefore the existing efont bundles are not a ready-made Persian font. LovyanGFX's U8g2 adapter is compatible with the existing U8g2 font format. U8g2 already publishes a compact GNU Unifont Arabic subset (`u8g2_font_unifont_t_arabic`, 8,897 bytes in the upstream generated source), so we can reuse a known font asset instead of introducing a font generator or a large desktop font. The subset is now vendored in `ats-mini/PersianArabicFont.cpp`, with its license notice alongside it. Its upstream glyph ranges include U+0600–06FF, U+FB50–FBB1, and U+FE70–FEFF, but omit the Persian yeh forms U+FBFC–FBFF. To avoid missing glyphs, the shaper maps Persian yeh to the visually compatible Arabic yeh presentation forms U+FEF1–FEF4, which are present in this subset. The upstream font source is [u8g2_font_unifont_t_arabic.c](https://github.com/olikraus/u8g2/blob/master/tools/font/build/single_font_files/u8g2_font_unifont_t_arabic.c). The font lookup itself does not perform Arabic contextual shaping or bidirectional layout.

The first display integration increment is now present: `persianArabicFont()` exposes the vendored glyph subset through LovyanGFX's `lgfx::U8g2font` adapter, and `drawPersianText()` in `Draw.cpp` validates, shapes, visually orders, and draws one right-anchored line using fixed buffers rather than heap allocation. It is an isolated drawing primitive only; existing menu and keyboard screens do not call it yet. The glyph-coverage and physical-display checks remain mandatory before exposing it to users.

The implementation therefore needs two distinct stages:

1. **Text preparation:** validate UTF-8, shape Persian/Arabic letters into the correct contextual presentation forms, preserve combining marks, and apply a bounded bidirectional pass so Latin tokens, numbers, frequencies, and units remain in readable order.
2. **Glyph rendering:** render the shaped presentation-form codepoints through LovyanGFX's `lgfx::U8g2font` adapter using the vendored Unifont Arabic subset. Confirm every required Persian presentation form is present before enabling the font in the UI.

The vendored font subset occupies approximately 8.9 KB of source glyph data, which is a reasonable starting point for the ESP32-S3 target. It must still be checked for all presentation forms emitted by the shaper and measured on the physical display.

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
2. The vendored U8g2 font contains every code point emitted by the shaping stage.
3. Text measurement and drawing agree on glyph advances and baselines.
4. Long menu labels, two-line status messages, and mixed frequency strings fit without clipping or reversed technical tokens.
5. English mode remains visually unchanged.
6. The firmware compiles for the receiver's `esp32s3-ospi` profile and is checked on the actual 320 × 170 display before Persian is made selectable.

## Current release rule

Until these gates pass, English remains the only selectable display language. Persian keyboard input and saved station labels remain separate features; neither implies Persian menu support.


## Language selector and initial menu catalog

The Settings list now includes a persistent Language entry (English/Persian). The selected value is stored in the existing settings Preferences namespace without changing the settings schema version. The first translation catalog covers the main menu and common settings labels. Unknown strings intentionally fall back to English. This is a staged translation, not a claim that every screen is translated.


## Translation coverage increment

The bilingual dictionary now includes common setting values and connection modes (sleep states, layouts, firmware actions, USB/Bluetooth modes, Wi-Fi modes, and FM regions). Unknown strings intentionally fall back to their English source text. The English zoom-menu uppercase transform is bypassed in Persian mode so dictionary keys continue to match and Persian words are not altered. Native tests cover language selection, known translations, safe English fallback, and encoder deltas. This does not yet localize status messages, every submenu value, or the main receiver screen.

## Status and overlay rendering

In Persian mode, the two-line operation status area and zoomed message overlay now pass their text through the translation lookup and the RTL Persian renderer. Unknown or dynamic strings remain readable through the renderer's Latin-run handling, but are not magically translated. English mode retains the original centered bitmap-font path. The main frequency display and radio broadcast text are intentionally unchanged pending a layout-specific review.

## Wi-Fi picker and keyboard localization

The Wi-Fi access-point picker and text-entry title now use the Persian RTL renderer when Persian is selected. Fixed interface prompts (scan state, no networks, rescan, manual SSID entry, and encoder hints) are routed through the bilingual translation catalog. Network names, RSSI, channel numbers, security labels, and user-entered SSIDs remain data and are not translated. English mode retains the original left-to-right bitmap-font path. The keyboard source now includes the utility declarations it uses, fixing the previous firmware compile error where statusShow was undeclared.

Scanner and network operation messages have additional Persian dictionary entries. Translation lookup is exact-string based; dynamic strings and unknown messages safely fall back to their original text.

## Radio option vocabulary

The Persian catalog now also covers common RDS display profiles, AGC/attenuation and AVC labels, squelch terminology, VFO and tuning-step labels, and scanner/network operation prompts. Technical abbreviations (AM, FM, USB, LSB, AGC, AVC, RSSI, SNR, UTC) are intentionally retained where translating them would make receiver operation less precise. All lookups remain exact-key based, with English fallback for unknown or dynamically generated values.

## About help page

The QR/manual help page now uses the same bilingual lookup and RTL renderer for its step-by-step instructions. Product name, firmware version, QR code, author names, URLs, and technical system diagnostics remain unchanged to preserve exact identifiers and useful copy/paste information.

## Final menu-value coverage pass

The final localization pass adds Persian labels for the built-in color themes (while retaining the Bluesky theme name as a proper name), keyboard title, Wi-Fi security states, amplifier class D, date/time UTC caption, and measurement units used in calibration. The UTC abbreviation remains unchanged as a standard time-zone identifier. The memory list title is formatted as Persian directly so its dynamic slot number does not bypass exact dictionary lookup. The keyboard's normal text-entry footer now uses the same translated RTL path as the Wi-Fi picker. Network SSIDs, frequency band identifiers (VHF, ALL, MW, CB), numeric tuning steps, bandwidth values, UTC offsets, protocol names, and technical abbreviations remain unchanged intentionally because they are identifiers or measured values rather than prose.

The language unit test now covers the additional theme, keyboard, security, and measurement labels as well as the existing English fallback and language-toggle behavior.

## Dynamic network status messages

Network status strings contain live SSIDs, receiver names, IP addresses, and host names. These values must not be discarded or replaced by dictionary-only text. The translation lookup therefore supports a small, explicit set of dynamic prefixes and translates only fixed phrases such as the access-point prompt, connection confirmation, IP label, and the words joining alternate addresses. The actual SSID, receiver name, IP, and host-name suffix is preserved. A bounded static buffer prevents heap allocation; its output is capped to 127 bytes.

## Compact sidebar terminology

The receiver sidebar is only 88 pixels wide. Menu and setting labels were shortened deliberately so Persian text stays inside the panel rather than being clipped. Technical mode names, band identifiers, RDS profile IDs, tuning steps, bandwidth figures, protocol names, and UTC offsets remain as compact technical tokens. Longer explanatory sentences are reserved for the full-width keyboard, About help page, and operation-status overlays.

The dynamic Wi-Fi status translator keeps user-provided SSIDs and host names intact while translating only fixed UI wording. The current native tests cover the compact menu terms and dynamic status cases.

The remaining sidebar entries were shortened further (for example, Seek, Date/Time, Off Timer, and Wi-Fi Manager) to keep them within the panel's usable width. These compact labels are intentionally concise; longer explanations remain on full-width screens. The test suite also checks that the RDS profile identifiers stay unchanged.

Dynamic scanner labels such as the DX candidate counter and LIVE/VAR RSSI-SNR summaries now translate their fixed prefixes while preserving the numerical readings and technical R/S/N markers. Tests cover these formatted strings.

The scanner's short in-panel prompts were also reduced to compact Persian forms so they fit the 88-pixel menu column. Longer instructional prompts continue to use the full-width overlay or keyboard canvas.

## Persian Yeh correctness

Farsi Yeh (U+06CC) now maps to its own Unicode Arabic Presentation Forms-A sequence (FBFC–FBFF), rather than reusing Arabic Yeh (U+064A) forms. The native shaping tests distinguish isolated and joined Persian Yeh from Arabic Yeh. This matters for correct glyph selection in fonts that provide distinct Persian letter forms.

## RTL keyboard cursor

The text-entry cursor is now positioned using the measured width of the same shaped and visually reordered string rendered on screen. For pure Persian input, the insertion cursor therefore follows the visual left-to-right edge of the RTL word rather than remaining pinned to the screen margin. Mixed-direction cursor navigation remains subject to the constrained bidi implementation described above.

## Remaining firmware status coverage

A final source audit of every statusShow call added Persian entries for OTA firmware updates, DSP patch fallback/failure, DX frequency selection/tuning errors, and Wi-Fi power configuration errors. Dynamic SSIDs and host names continue to be preserved by prefix handling. Native language tests cover representative OTA, DSP, DX, and Wi-Fi status strings.

The final overlay scan also localized the short DSP patch loading prompts for AM and SSB. The source audit now finds no untranslated fixed strings in the inspected status and message call sites, apart from dynamic data suffixes that are deliberately preserved.

Theme names were included in the narrow-sidebar fit review as well; the eInk label is shortened to «جوهر» while branded names such as Bluesky remain unchanged.

Smart Scan's compact Persian review view formats live RSSI/SNR as paired values, their observed ranges and sample count as a three-part summary, and each candidate as frequency in kHz plus SNR. This keeps the key DX information readable within the 88-pixel sidebar; the English view retains its original RSSI/SNR detail on each candidate row.

The About/QR help screen uses concise Persian phrases sized for the text column beside the QR code. This avoids the longer translated instructions overlapping the QR image or clipping beyond the 320-pixel display.

Wi-Fi picker failure/no-network prompts and encoder hints were shortened to fit the 320-pixel screen without crowding the network list. The About help's final return-path prompt was also reduced to fit beside the QR code. These strings are included in the native translation tests.

## Arabic-script broadcast text

RDS station names, long station labels, radio text, and program information now detect Arabic/Persian script and use the same shaping/RTL renderer. The broadcast content itself is not translated; only its rendering is improved. Non-Arabic scripts continue through the existing font path rather than being incorrectly routed to the Arabic-only font subset.
