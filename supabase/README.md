# Supabase telemetry setup

The ESP8266 keeps LittleFS as its local source of truth and sends one complete timestamped snapshot per sync to an Edge Function. Each snapshot contains all seven battery voltage slots (invalid readings are `null`) and the selected-battery index. External applications read snapshots with Supabase Auth; RLS grants access only to users explicitly associated with a device. No remote charger-control path is added.

## 1. Apply the migration

Link the Supabase CLI to the existing project and run `npm run supabase:deploy` from the repository root to apply pending migrations and then deploy the telemetry ingestion function. The steps are also available separately as `npm run supabase:migrate` and `npm run supabase:deploy-function`. If needed, link first with `supabase link --project-ref <your-project-ref>`. The migrations create the device/access and legacy per-battery tables, schedule 30-day cleanup, and add the one-row-per-log `battery_voltage_snapshots` table with its own retention job. Configure Edge Function secrets `SUPABASE_URL` and `SUPABASE_SERVICE_ROLE_KEY` through Supabase's secret manager. The service-role key is server-only and must never be copied into firmware, browser code, source control, or an external application.

Deploy `functions/ingest-battery-telemetry` with `supabase functions deploy ingest-battery-telemetry`. Use the project publishable key (`sb_publishable_...`) as the `apikey` header value. Do not use a secret key (`sb_secret_...`) in firmware. This function validates its own per-device `x-device-token`; it does not use Supabase user JWTs for device authentication. The `supabase/config.toml` setting disables gateway JWT verification for this function only. Keep the token secret and rotate it if exposed. The function ignores snapshots older than 30 days, preventing old local history from repopulating expired cloud history.

## 2. Create a device and authorize a user

Create a random device UUID and a unique random token with at least 32 bytes of entropy. Keep the token private. Insert its SHA-256 hash into `battery_devices`, then grant a signed-in user's UUID access. Run this only from the Supabase SQL editor or another trusted administrator context; never expose the token hash or service-role key to ordinary clients.

```sql
insert into public.battery_devices (id, name, device_token_sha256)
values (
  'YOUR_DEVICE_UUID',
  'Laurel Battery Monitor',
  encode(digest(convert_to('YOUR_RANDOM_DEVICE_TOKEN', 'UTF8'), 'sha256'), 'hex')
);

insert into public.battery_device_access (device_id, user_id)
values ('YOUR_DEVICE_UUID', 'YOUR_AUTH_USER_UUID');
```

If `digest` is unavailable in the SQL editor, enable the `pgcrypto` extension from Supabase Database > Extensions. Give each physical device a unique token. To rotate it, update `device_token_sha256` through an administrator session and replace the device's local token.

## 3. Configure firmware

Copy the Supabase definitions from `src/secrets.example.h` into the ignored `src/secrets.h`; preserve the existing Wi-Fi settings there. Set `DISABLE_SUPABASE` to `0` after configuring the project URL, publishable key (`sb_publishable_...`), device UUID, per-device random token, and valid PEM root CA for the Edge Function HTTPS certificate. Set it to `1` to pause cloud uploads while local monitoring continues. Do not use insecure TLS mode or install a secret key (`sb_secret_...`) or service-role key in the device.

Build and flash the firmware. Once Wi-Fi and NTP are available, it checks for Supabase work every 15 minutes and uploads at most one snapshot row per sync. A row represents one local log timestamp, contains all seven battery voltage fields, and includes the selected-battery state. On first sync it advances through retained local timestamps one per interval; repeated uploads are idempotent by device and timestamp. The snapshot cursor is checkpointed every eight successful uploads, so a reboot may resend up to eight snapshots without creating duplicates. Local monitoring/history continues when cloud settings are empty or the cloud is unavailable.

The `cloud_snapshot_cursor_s` key in LittleFS config stores the latest uploaded timestamp. To intentionally repeat a retained-history backfill, remove that key while the device is powered down, then reboot. Do not erase LittleFS just to reset cloud sync.

## 4. Read from an external authenticated application

Use the official Supabase client with a normal project URL and anon/publishable key, and sign in the user. RLS exposes only device IDs granted in `battery_device_access`.

```ts
const { data: snapshots, error } = await supabase
  .from("battery_voltage_snapshots")
  .select("device_id,sampled_at,observed_at,selected_battery_index,actively_charging_battery_index,voltage_1,voltage_2,voltage_3,voltage_4,voltage_5,voltage_6,voltage_7")
  .eq("device_id", deviceId)
  .order("sampled_at", { ascending: true });
```

Each row is one timestamped snapshot. `voltage_1` through `voltage_7` correspond to stable 1-based wiring order; a `null` value means that battery had no valid reading for that log. `selected_battery_index` is 1–7 or 0 for no selected battery. `actively_charging_battery_index` is 1–7 only when that battery's charger relay was on at sample time, or 0 otherwise; it records relay state, not measured charging current. Editable display names are intentionally not used as identifiers. `sampled_at` and `observed_at` are UTC `timestamptz` values derived from device Unix epoch seconds. The device does not create snapshots until its clock is valid.

## Operational notes

- Serial diagnostics persist the latest 20 completed messages in a LittleFS ring across resets. There is no age-based expiry; each new message displaces the oldest once the ring is full. The serial monitor should still be used to capture full exception stack traces.
- Local battery voltage history uses a 750 KiB (768,000-byte) LittleFS file-budget ring, including segment headers. Snapshots are stored only as compact 18-byte binary records: a 32-bit Unix timestamp plus seven packed 15-bit millivolt readings (zero means missing) and a 3-bit active-battery index. Each versioned segment is capped at 32,000 bytes, and the ring replaces old slots oldest-first. There is no fixed history-interval limit. Current usage and capacity are shown in the Maintenance drawer. Cloud outages longer than the retained local history can still lose samples before upload.
- Voltage-history rows record which battery had its charger relay on at sample time. The graph colors intervals green only when both endpoint samples indicate the relay was active; it does not measure charging current. Historical rows created before this field was added are treated as inactive/unknown.
- Supabase retains snapshot rows for 30 days. A database cron job prunes older rows every 15 minutes; the ingestion function also excludes out-of-window snapshots from backfill. Earlier per-battery sample/status tables remain for legacy records, but new firmware writes snapshots.
- Selected battery is reported in each snapshot as an observation. It is not a remote desired state, and external applications cannot command the charger.
- Use Supabase Auth for client reads. Do not grant public/anonymous access to telemetry tables. Device upload credentials authenticate ingestion only and do not authorize client reads.
