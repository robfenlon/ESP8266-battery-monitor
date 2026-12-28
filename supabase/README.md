# Supabase telemetry setup

The ESP8266 keeps LittleFS as its local source of truth and sends retained CSV samples plus its current selected-battery state to an Edge Function. External applications read the resulting tables with Supabase Auth; RLS grants access only to users explicitly associated with a device. No remote charger-control path is added.

## 1. Apply the migration

Link the Supabase CLI to the existing project and apply the migrations with `supabase db push`. The first migration creates the schema; the second enables a scheduled cleanup that deletes voltage samples older than 30 days every 15 minutes. It also adds a timestamp index so cleanup can find expired records efficiently. Configure Edge Function secrets `SUPABASE_URL` and `SUPABASE_SERVICE_ROLE_KEY` through Supabase's secret manager. The service-role key is server-only and must never be copied into firmware, browser code, source control, or an external application.

Deploy `functions/ingest-battery-telemetry` with `supabase functions deploy ingest-battery-telemetry`. Use the project publishable key (`sb_publishable_...`) as the `apikey` header value. Do not use a secret key (`sb_secret_...`) in firmware. This function validates its own per-device `x-device-token`; it does not use Supabase user JWTs for device authentication. The `supabase/config.toml` setting disables gateway JWT verification for this function only. Keep the token secret and rotate it if exposed. The function also declines to insert submitted samples older than 30 days, so a first-device backfill cannot temporarily repopulate expired history.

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

Copy the Supabase definitions from `src/secrets.example.h` into the ignored `src/secrets.h`; preserve the existing Wi-Fi settings there. Fill in the project URL, publishable key (`sb_publishable_...`), device UUID, per-device random token, and a valid PEM root CA for the Edge Function HTTPS certificate. Use a multiline C++ raw string literal for the CA. Do not use insecure TLS mode or install a secret key (`sb_secret_...`) or service-role key in the device.

Build and flash the firmware. Once Wi-Fi and NTP are available, it checks for Supabase work every 15 minutes, matching the local voltage-history sampling interval, and uploads at most 24 samples per request. Current selected-battery state is included with an upload when history is pending, when the selection changes, or at the 15-minute status heartbeat. Local monitoring/history continues when cloud settings are empty or the cloud is unavailable. The persistent cursor is checkpointed every eight successful non-empty batches; a reboot may therefore resend recent samples, which the database accepts idempotently.

The `cloud_history_cursor` key in LittleFS config stores the timestamp and 1-based battery index as one comma-separated value. To intentionally repeat a complete retained-history backfill, remove that key from the device config while it is powered down, then reboot. Do not erase LittleFS just to reset cloud sync.

## 4. Read from an external authenticated application

Use the official Supabase client with a normal project URL and anon/publishable key, and sign in the user. RLS exposes only device IDs granted in `battery_device_access`.

```ts
const { data: samples, error } = await supabase
  .from("battery_voltage_samples")
  .select("device_id,battery_index,sampled_at,voltage")
  .eq("device_id", deviceId)
  .order("sampled_at", { ascending: true });

const { data: status, error: statusError } = await supabase
  .from("battery_device_status")
  .select("device_id,selected_battery_index,observed_at,received_at")
  .eq("device_id", deviceId)
  .maybeSingle();
```

`battery_index` is stable, 1-based wiring order (1–7); `selected_battery_index` is 1–7 or 0 for no selected battery. Editable display names are intentionally not used as identifiers. Voltage sample timestamps and status observation timestamps are UTC `timestamptz` values derived from device Unix epoch seconds. The device does not create samples until its clock is valid.

## Operational notes

- LittleFS retains only its current and previous bounded history files. Cloud outages longer than the local retention window can lose samples before upload; existing history backfill starts on first configured sync.
- Supabase retains voltage sample rows for 30 days. A database cron job prunes older rows every 15 minutes; the ingestion function also excludes out-of-window samples from backfill. The latest selected-battery status row is not historical and is kept as the current status.
- Selected battery is a latest reported observation. It is not a remote desired state, and external applications cannot command the charger.
- Use Supabase Auth for client reads. Do not grant public/anonymous access to telemetry tables. Device upload credentials authenticate ingestion only and do not authorize client reads.
