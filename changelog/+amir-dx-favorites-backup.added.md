# Added DX Favorites JSON backup and restore

The DX Favorites page can export a versioned JSON backup and import it with strict validation and duplicate-safe merge. Invalid files, oversized files, and imports exceeding the 100-item cap do not replace the existing list.


DX Station Manager adds editable country, language, and notes to each favorite, a grouped station overview, and shared-frequency visibility. JSON v2 preserves metadata while retaining v1 import compatibility.


DX frequency intelligence adds a historical AM SNR median/sample count to saved favorites and ranks each station label's saved frequencies by the best observed median when matching history exists. It is explicitly retrospective, not a propagation forecast.

The station manager includes a live search across station, country, language, notes, and frequency.

Favorite add/edit/remove operations now roll back in-memory changes when browser storage fails.

The best-frequency hint requires at least three valid AM history samples per candidate frequency to avoid ranking on a single observation.
