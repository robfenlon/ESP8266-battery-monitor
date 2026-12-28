#pragma once

// Copy these Supabase definitions into the ignored src/secrets.h used by the firmware.
// Never put a Supabase service-role key here. The anon key is public; device token is scoped to one device.
#define SUPABASE_URL "https://YOUR_PROJECT_REF.supabase.co"
#define SUPABASE_PUBLISHABLE_KEY "sb_publishable_YOUR_PROJECT_KEY"
#define SUPABASE_DEVICE_ID "00000000-0000-0000-0000-000000000000"
#define SUPABASE_DEVICE_TOKEN "REPLACE_WITH_A_RANDOM_32_BYTE_OR_LONGER_TOKEN"

// PEM root CA trusted by the Supabase Edge Function certificate chain.
// Use a raw string literal with actual line breaks; keep it current with the TLS provider's CA chain.
#define SUPABASE_ROOT_CA R"SUPABASE_CA(
-----BEGIN CERTIFICATE-----
REPLACE_WITH_ROOT_CA_PEM_CONTENT
-----END CERTIFICATE-----
)SUPABASE_CA"
