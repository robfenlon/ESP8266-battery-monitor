#pragma once

#define DISABLE_SUPABASE 0 // false: enable Supabase sync after credentials are configured.

// Copy these Supabase definitions into the ignored src/secrets.h used by the firmware.
// Never put a Supabase secret/service-role key here. The publishable key is public; device token is scoped to one device.
#define SUPABASE_URL "https://YOUR_PROJECT_REF.supabase.co"
#define SUPABASE_PUBLISHABLE_KEY "sb_publishable_YOUR_PROJECT_KEY"
#define SUPABASE_DEVICE_ID "00000000-0000-0000-0000-000000000000"
#define SUPABASE_DEVICE_TOKEN "REPLACE_WITH_A_RANDOM_32_BYTE_OR_LONGER_TOKEN"

// PEM root CA trusted by the Supabase Edge Function certificate chain.
// Store PEM lines as escaped C-string fragments so this remains a valid macro.
#define SUPABASE_ROOT_CA \
	"-----BEGIN CERTIFICATE-----\n" \
	"REPLACE_WITH_ROOT_CA_PEM_CONTENT\n" \
	"-----END CERTIFICATE-----\n"
