# AMIR EDITION DX Discovery

## First data-driven milestone

The authenticated `/dx` page analyzes the receiver's own persisted reception history. It reports:
- The highest recorded SNR and its frequency.
- The highest recorded RSSI and its frequency.
- Frequencies logged more than once, with count, best SNR, average RSSI, and the number of distinct UTC hours represented.
- The highest-SNR individual reception records.

The page reads the authenticated `/history.json` endpoint. It does not create synthetic propagation data or infer a station identity from signal metrics.

## Interpretation and limitations

- A repeated frequency is a repeat observation, not proof of a distant station or even proof that the same station was heard each time.
- RSSI and SNR are receiver-reported values and are not calibrated field-strength measurements.
- The best SNR in a personal log is useful for comparing observations made on the same receiver, but it is not an absolute reception-quality grade.
- The dashboard does not predict ionospheric propagation, solar conditions, or broadcast schedules.
- Confirm a DX reception by listening to the audio and checking station identification and an independent schedule/reference source.

## Next steps

Future work can correlate dated reception observations with trusted broadcast schedules and propagation references. Measured observations must remain clearly separated from external schedule data and estimates. Validate the dashboard against real ATS Mini V4 reception logs before treating its rankings as operational guidance.
