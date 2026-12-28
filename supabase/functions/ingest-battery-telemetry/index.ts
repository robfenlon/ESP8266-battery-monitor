import { createClient } from "npm:@supabase/supabase-js@2";

const corsHeaders = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Headers": "authorization, apikey, content-type, x-device-token",
  "Access-Control-Allow-Methods": "POST, OPTIONS",
};

const jsonHeaders = { ...corsHeaders, "Content-Type": "application/json" };
const maxBodyBytes = 16_384;
const maxSamples = 24;
const retentionWindowMs = 30 * 24 * 60 * 60 * 1000;

function response(status: number, message: string): Response {
  return new Response(JSON.stringify({ error: message }), { status, headers: jsonHeaders });
}

async function sha256Hex(value: string): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(value));
  return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

Deno.serve(async (request: Request): Promise<Response> => {
  if (request.method === "OPTIONS") {
    return new Response("ok", { headers: corsHeaders });
  }
  if (request.method !== "POST") {
    return response(405, "Method not allowed");
  }

  const supabaseUrl = Deno.env.get("SUPABASE_URL");
  const serviceRoleKey = Deno.env.get("SUPABASE_SERVICE_ROLE_KEY");
  if (!supabaseUrl || !serviceRoleKey) {
    console.error("Missing Supabase server environment configuration");
    return response(500, "Ingestion is not configured");
  }

  const deviceToken = request.headers.get("x-device-token") ?? "";
  if (deviceToken.length < 32 || deviceToken.length > 128) {
    return response(401, "Invalid device credentials");
  }

  const contentLength = Number(request.headers.get("content-length") ?? 0);
  if (contentLength > maxBodyBytes) {
    return response(413, "Request body is too large");
  }

  let payload: unknown;
  try {
    const body = await request.text();
    if (new TextEncoder().encode(body).length > maxBodyBytes) {
      return response(413, "Request body is too large");
    }
    payload = JSON.parse(body);
  } catch {
    return response(400, "Invalid JSON body");
  }

  if (!isRecord(payload) || typeof payload.deviceId !== "string" ||
      !Array.isArray(payload.samples) || payload.samples.length > maxSamples ||
      !Number.isInteger(payload.selectedBatteryIndex) ||
      (payload.selectedBatteryIndex as number) < 0 || (payload.selectedBatteryIndex as number) > 7 ||
      !Number.isInteger(payload.observedAt) || (payload.observedAt as number) < 1_704_067_200) {
    return response(400, "Invalid telemetry payload");
  }

  const samples = payload.samples;
  for (const sample of samples) {
    if (!isRecord(sample) || !Number.isInteger(sample.batteryIndex) ||
        (sample.batteryIndex as number) < 1 || (sample.batteryIndex as number) > 7 ||
        !Number.isInteger(sample.timestamp) || (sample.timestamp as number) < 1_704_067_200 ||
        typeof sample.voltage !== "number" || !Number.isFinite(sample.voltage) ||
        sample.voltage < 2 || sample.voltage > 20) {
      return response(400, "Invalid voltage sample");
    }
  }

  const supabase = createClient(supabaseUrl, serviceRoleKey, {
    auth: { autoRefreshToken: false, persistSession: false },
  });
  const tokenHash = await sha256Hex(deviceToken);
  const { data: device, error: deviceError } = await supabase
    .from("battery_devices")
    .select("id, device_token_sha256")
    .eq("id", payload.deviceId)
    .maybeSingle();

  if (deviceError) {
    console.error("Device credential lookup failed", deviceError.message);
    return response(500, "Could not authorize device");
  }
  if (!device || device.device_token_sha256 !== tokenHash) {
    return response(401, "Invalid device credentials");
  }

  let acceptedSamples = 0;
  if (samples.length > 0) {
    const cutoffMs = Date.now() - retentionWindowMs;
    const retainedSamples = samples.filter((sample) => (sample.timestamp as number) * 1000 >= cutoffMs);
    acceptedSamples = retainedSamples.length;
    const rows = retainedSamples.map((sample) => ({
      device_id: device.id,
      battery_index: sample.batteryIndex,
      sampled_at: new Date((sample.timestamp as number) * 1000).toISOString(),
      voltage: sample.voltage,
    }));
    if (rows.length > 0) {
      const { error } = await supabase
        .from("battery_voltage_samples")
        .upsert(rows, { onConflict: "device_id,battery_index,sampled_at", ignoreDuplicates: true });
      if (error) {
        console.error("Voltage sample write failed", error.message);
        return response(500, "Could not store voltage samples");
      }
    }

  }

  const observedAt = new Date((payload.observedAt as number) * 1000).toISOString();
  const { error: statusError } = await supabase
    .from("battery_device_status")
    .upsert({
      device_id: device.id,
      selected_battery_index: payload.selectedBatteryIndex,
      observed_at: observedAt,
    }, { onConflict: "device_id" });
  if (statusError) {
    console.error("Device status write failed", statusError.message);
    return response(500, "Could not store device status");
  }

  return new Response(JSON.stringify({ acceptedSamples }), {
    status: 200,
    headers: jsonHeaders,
  });
});
