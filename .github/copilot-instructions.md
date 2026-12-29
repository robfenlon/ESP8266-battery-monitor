# Project requirements for agents

These retention requirements are intentional and must not be changed or reintroduced as time/count-based behavior without explicit user approval:

- **Battery voltage history (device-local LittleFS):** cap the combined history-segment files at 750 KiB (768,000 bytes, including segment/CSV headers). Retain the newest data and overwrite/evict the oldest history first when capacity is reached. Do not impose a fixed number of history intervals as the retention limit. Expose battery-history storage usage and capacity in the Maintenance drawer. Keep cloud/Supabase retention policies separate from this local limit.
- **Serial/device log history (device-local LittleFS):** persist exactly the latest 20 completed log messages. When a 21st arrives, overwrite/evict the oldest. There is no age-based expiry; messages remain until displaced by newer messages, including across reboot. UI/API copy and metadata must describe count-based retention, not minutes or RAM-only storage.

When changing either store, preserve chronological ordering in readers and cloud backfill, account for existing on-device data where practical, and update user-facing documentation and API/UI descriptions together with the implementation.
