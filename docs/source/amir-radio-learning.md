# AMIR EDITION Radio Learning Mode

## First milestone

The authenticated `/learn` page is a self-contained bilingual (Persian/English) learning guide designed for phone and desktop browsers. It contains ten short lessons with interactive knowledge checks and browser-local completion tracking:

1. Band selection and shortwave propagation.
2. AM, FM, USB, and LSB.
3. RSSI and SNR interpretation.
4. Bandwidth and adjacent-channel interference.
5. Antenna placement and indoor noise.
6. A repeatable weak-reception troubleshooting sequence.
7. USB/LSB selection and careful SSB fine tuning.
8. UTC broadcast schedules and realistic DX expectations.
9. Memory, reception history, and station-identification evidence.
10. Local electrical-noise isolation.

The page is educational. It does not change receiver settings automatically or claim to identify stations.

## On-device learning cards

A first six-topic learning mode is also available directly on the receiver under **Menu → Radio Learn**. It covers shortwave, AM, SSB, bandwidth, RSSI/SNR, and DX listening in concise bilingual cards.

- Rotate the encoder to browse topics.
- Short-press the encoder to advance to the next topic.
- Long-press to leave the learning screen.
- The display follows the receiver's selected UI language.

These compact cards are a quick-reference introduction, not a replacement for the ten-lesson browser guide. They do not alter receiver settings.

## Accuracy notes

- Shortwave propagation varies with frequency, time, season, solar conditions, and the path.
- RSSI and SNR are receiver-reported indicators, not calibrated field-strength measurements.
- Narrower bandwidth can improve selectivity but may reduce audio fidelity.
- External antenna connections must follow the actual receiver input design. Do not connect a long wire to unidentified internal pins.

## Next steps

Add context-aware lessons on the radio display, and later connect recommendations to measured signal observations without presenting estimates as facts. Validate the guidance against the actual ATS Mini V4 hardware and receiver behavior.


## Learning progress

A lesson is marked complete after its correct knowledge-check answer is selected. Completed lessons are marked in the navigation and the total appears in the lesson counter. Progress is stored in the current browser's local storage under a versioned key; it is not synchronized to the receiver or other browsers. If browser storage is unavailable, lessons still work for the current page session but progress may not persist.
