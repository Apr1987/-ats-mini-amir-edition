# AMIR EDITION DX Discovery

## Reception-history analysis

The authenticated `/dx` page analyzes the receiver's persisted reception history. It keeps measured observations separate from external schedule data and provides:

- The strongest recorded SNR and RSSI observations, shown separately with their frequency and reception details.
- Repeated-observation summaries grouped by exact frequency, band, and receive mode, including record count, median and maximum SNR, mean RSSI, and distinct UTC dates.
- Retrospective local-hour summaries for a frequency/band/mode group when the hour has at least three valid observations across at least two distinct local calendar dates.
- A comparison of historical observations with currently active shortwave broadcast schedule entries from the receiver's EiBi data.

The time-window analysis uses the browser's local time zone and displays that time zone. The schedule correlation uses the receiver's UTC clock and the EiBi schedule already stored in LittleFS.

## Schedule lookup and tuning

The authenticated `/dx/schedule.json` endpoint returns active EiBi schedule entries when the receiver clock is valid and schedule data is available. If either prerequisite is missing, the endpoint reports that the schedule is unavailable rather than fabricating results.

A schedule selection can be sent to the authenticated `/dx/tune` endpoint. The request is validated and queued; the receiver's main loop performs the AM shortwave tune. This keeps radio control on the receiver task rather than changing the radio directly from an asynchronous web request.

The broader DX workflow also includes saved favourites, station labels/metadata, backup and restore, and historical frequency ranking. These are station-management and retrospective-analysis tools, not automatic station identification.

## Interpretation and limitations

- A repeated frequency is a repeated observation, not proof of a distant station or proof that the same station was heard each time.
- RSSI and SNR are receiver-reported values, not calibrated field-strength measurements.
- Median SNR reduces the influence of one unusually high or low observation, but it is not a calibrated reception-quality grade.
- A local-hour summary is retrospective. It does not predict that a station will be available at that hour.
- EiBi entries are schedule references, not proof that the listed station was actually received. Schedules can be incomplete or change.
- Shortwave station identification should be confirmed by listening to the audio and checking independent broadcast information.

Sparse history, an unsynchronized clock, or missing EiBi data should result in unavailable or empty results, not guessed recommendations.
