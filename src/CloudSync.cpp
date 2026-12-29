#include "CloudSync.h"

#include <time.h>
#include "RelayController.h"
#include "SerialLog.h"
#include "secrets.h"

#if defined(ESP8266)
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecureBearSSL.h>
#else
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#endif

#ifndef SUPABASE_URL
#define SUPABASE_URL ""
#endif
#ifndef DISABLE_SUPABASE
#define DISABLE_SUPABASE 0
#endif
#ifndef SUPABASE_PUBLISHABLE_KEY
#define SUPABASE_PUBLISHABLE_KEY ""
#endif
#ifndef SUPABASE_DEVICE_ID
#define SUPABASE_DEVICE_ID ""
#endif
#ifndef SUPABASE_DEVICE_TOKEN
#define SUPABASE_DEVICE_TOKEN ""
#endif
#ifndef SUPABASE_ROOT_CA
#define SUPABASE_ROOT_CA ""
#endif

namespace
{
constexpr time_t kEarliestValidTime = 1704067200; // 2024-01-01

#if !defined(ESP8266)
String makeFunctionUrl()
{
    String base = SUPABASE_URL;
    while (base.endsWith("/"))
    {
        base.remove(base.length() - 1);
    }
    return base + "/functions/v1/ingest-battery-telemetry";
}
#endif

#if defined(ESP8266)
String getSupabaseHost()
{
    const String url = SUPABASE_URL;
    const int schemeEnd = url.indexOf("://");
    if (schemeEnd < 0)
    {
        return String();
    }
    const unsigned int hostStart = static_cast<unsigned int>(schemeEnd + 3);
    const int pathStart = url.indexOf('/', hostStart);
    return pathStart < 0 ? url.substring(hostStart) : url.substring(hostStart, pathStart);
}
#endif
}

CloudSync::CloudSync(FileManager &fileManager, RelayController &relayController)
    : fileManager_(fileManager),
      relayController_(relayController),
      cursorTimestamp_(0),
      lastAttemptMs_(0),
      successfulBatchesSinceCheckpoint_(0),
            cursorNeedsCheckpoint_(false),
            mflnProbeComplete_(false),
            mflnSupported_(false)
{
}

void CloudSync::begin()
{
    // Let Wi-Fi/NTP settle, then make one early verification sync; later attempts use the normal interval.
    lastAttemptMs_ = millis() - (kUploadIntervalMs - kInitialSyncDelayMs);

    String cursor = fileManager_.readConfig("cloud_snapshot_cursor_s");
    if (cursor.isEmpty())
    {
        cursor = fileManager_.readConfig("cloud_history_cursor");
    }
    const int separator = cursor.indexOf(',');
    cursorTimestamp_ = static_cast<uint32_t>((separator >= 0 ? cursor.substring(0, separator) : cursor).toInt());

    if (!isConfigured())
    {
#if DISABLE_SUPABASE
        DeviceSerial.println("Supabase sync disabled by DISABLE_SUPABASE.");
#else
        DeviceSerial.println("Supabase sync is not configured; local monitoring remains active.");
#endif
    }
    else
    {
        DeviceSerial.println("Supabase telemetry sync configured.");
    }
}

bool CloudSync::isConfigured() const
{
#if DISABLE_SUPABASE
    return false;
#else
    return String(SUPABASE_URL).startsWith("https://") && String(SUPABASE_PUBLISHABLE_KEY).length() > 0 &&
           String(SUPABASE_DEVICE_ID).length() > 0 && String(SUPABASE_DEVICE_TOKEN).length() >= 32 &&
           String(SUPABASE_ROOT_CA).length() > 0;
#endif
}

void CloudSync::update()
{
    if (!isConfigured() || !fileManager_.isReady() || WiFi.status() != WL_CONNECTED)
    {
        return;
    }

    const uint32_t nowMs = millis();
    if (nowMs - lastAttemptMs_ < kUploadIntervalMs)
    {
        return;
    }

    const time_t now = time(nullptr);
    if (now < kEarliestValidTime)
    {
        return;
    }
    lastAttemptMs_ = nowMs;

    if (uploadBatch(static_cast<uint32_t>(now)))
    {
        if (cursorNeedsCheckpoint_ && ++successfulBatchesSinceCheckpoint_ >= kCheckpointEveryBatches)
        {
            saveCursor();
            successfulBatchesSinceCheckpoint_ = 0;
        }
    }
    else
    {
        // A heap guard or transport error is not a completed sync. Retry soon instead of
        // consuming the normal 15-minute interval (especially for the first boot attempt).
        lastAttemptMs_ = nowMs - (kUploadIntervalMs - kRetryIntervalMs);
    }
}

bool CloudSync::uploadBatch(uint32_t observedAt)
{
    DeviceSerial.println("Supabase sync stage: reading local snapshot.");
    float voltages[kBatteryCount];
    uint32_t sampleTimestamp = 0;
    uint8_t activelyChargingBatteryIndex = 0;
    if (!fileManager_.readNextVoltageLogAfter(cursorTimestamp_, sampleTimestamp, voltages,
                                              activelyChargingBatteryIndex))
    {
        DeviceSerial.println("Supabase sync stage: no pending snapshot.");
        return true;
    }

    String body;
    body.reserve(256);
    body = "{\"deviceId\":\"";
    body += SUPABASE_DEVICE_ID;
    body += "\",\"selectedBatteryIndex\":";
    body += String(relayController_.chargingBatteryIndex());
    body += ",\"activelyChargingBatteryIndex\":";
    body += String(activelyChargingBatteryIndex);
    body += ",\"observedAt\":";
    body += String(observedAt);
    body += ",\"snapshot\":{\"timestamp\":";
    body += String(sampleTimestamp);
    body += ",\"voltages\":[";
    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        if (i > 0)
        {
            body += ',';
        }
        body += isnan(voltages[i]) ? String("null") : String(voltages[i], 3);
    }
    body += "]}}";

#if defined(ESP8266)
    DeviceSerial.printf("Supabase TLS starting: free heap %u bytes, largest block %u bytes.\n",
                        ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
    if (!mflnProbeComplete_)
    {
        DeviceSerial.println("Supabase sync stage: probing TLS fragment support.");
        const String host = getSupabaseHost();
        mflnSupported_ = !host.isEmpty() && BearSSL::WiFiClientSecure::probeMaxFragmentLength(host, 443, 4096);
        mflnProbeComplete_ = true;
        DeviceSerial.printf("Supabase TLS 4 KB fragment support: %s.\n", mflnSupported_ ? "yes" : "no");
    }
    const uint32_t freeHeap = ESP.getFreeHeap();
    const uint32_t largestBlock = ESP.getMaxFreeBlockSize();
    const uint32_t minimumFreeHeap = mflnSupported_ ? 18000UL : 32000UL;
    const uint32_t minimumLargestBlock = mflnSupported_ ? 12000UL : 30000UL;
    if (freeHeap < minimumFreeHeap || largestBlock < minimumLargestBlock)
    {
        DeviceSerial.printf("Supabase TLS deferred: heap %u/%u bytes, need at least %u/%u (free/largest block). Will retry next interval.\n",
                            freeHeap, largestBlock, minimumFreeHeap, minimumLargestBlock);
        return false;
    }
    DeviceSerial.println("Supabase sync stage: initializing certificate trust and TLS client.");
    BearSSL::X509List trustAnchors(SUPABASE_ROOT_CA);
    BearSSL::WiFiClientSecure client;
    // Reduce receive memory only when the endpoint confirms TLS Maximum Fragment Length support.
    client.setBufferSizes(mflnSupported_ ? 4096 : 16384, 512);
    client.setTrustAnchors(&trustAnchors);
    client.setTimeout(4000);
    DeviceSerial.println("Supabase sync stage: TLS client initialized.");

    const String host = getSupabaseHost();
    DeviceSerial.printf("Supabase sync stage: beginning verified TLS connect to %s:443.\n", host.c_str());
    const bool connected = client.connect(host.c_str(), 443);
    char tlsError[160] = {};
    const int tlsErrorCode = connected ? 0 : client.getLastSSLError(tlsError, sizeof(tlsError));
    DeviceSerial.printf("Supabase sync stage: TLS connect %s; free heap %u bytes.\n",
                        connected ? "succeeded" : "failed", ESP.getFreeHeap());
    if (!connected)
    {
        DeviceSerial.printf("Supabase TLS connect error %d: %s\n", tlsErrorCode, tlsError);
        client.stop();
        return false;
    }

    const String requestPath = "/functions/v1/ingest-battery-telemetry";
    DeviceSerial.println("Supabase sync stage: sending HTTP request headers and snapshot body.");
    bool requestWritten = client.print(String("POST ") + requestPath + " HTTP/1.1\r\n") > 0;
    requestWritten = requestWritten && client.print(String("Host: ") + host + "\r\n") > 0;
    requestWritten = requestWritten && client.print("Content-Type: application/json\r\n") > 0;
    requestWritten = requestWritten && client.print(String("apikey: ") + SUPABASE_PUBLISHABLE_KEY + "\r\n") > 0;
    requestWritten = requestWritten && client.print(String("x-device-token: ") + SUPABASE_DEVICE_TOKEN + "\r\n") > 0;
    requestWritten = requestWritten && client.print("Connection: close\r\nContent-Length: ") > 0;
    requestWritten = requestWritten && client.print(String(body.length()) + "\r\n\r\n") > 0;
    requestWritten = requestWritten && client.print(body) == body.length();
    client.flush();
    DeviceSerial.printf("Supabase sync stage: request write %s; free heap %u bytes.\n",
                        requestWritten ? "completed" : "failed", ESP.getFreeHeap());
    if (!requestWritten)
    {
        client.stop();
        return false;
    }

    DeviceSerial.println("Supabase sync stage: waiting for HTTP status line.");
    String responseLine = client.readStringUntil('\n');
    responseLine.trim();
    const int firstSpace = responseLine.indexOf(' ');
    const int status = firstSpace >= 0 ? responseLine.substring(firstSpace + 1).toInt() : -1;
    DeviceSerial.printf("Supabase sync stage: HTTP response line '%s'; status %d.\n",
                        responseLine.c_str(), status);
    String responseBody;
    if (status >= 400)
    {
        // Consume headers, then retain only a small response prefix for error diagnostics.
        while (client.connected())
        {
            String header = client.readStringUntil('\n');
            if (header == "\r" || header.isEmpty())
            {
                break;
            }
        }
        while (client.available() && responseBody.length() < 160)
        {
            responseBody += static_cast<char>(client.read());
        }
    }
    client.stop();
#else
    WiFiClientSecure client;
    client.setCACert(SUPABASE_ROOT_CA);
    HTTPClient http;
    http.setTimeout(1500);
    DeviceSerial.println("Supabase sync stage: opening HTTPS request.");
    if (!http.begin(client, makeFunctionUrl()))
    {
        DeviceSerial.println("Supabase HTTPS connection setup failed.");
        return false;
    }

    http.addHeader("Content-Type", "application/json");
    http.addHeader("apikey", SUPABASE_PUBLISHABLE_KEY);
    http.addHeader("x-device-token", SUPABASE_DEVICE_TOKEN);
    DeviceSerial.printf("Supabase sync stage: posting snapshot at %lu.\n", static_cast<unsigned long>(sampleTimestamp));
    const int status = http.POST(body);
    DeviceSerial.printf("Supabase sync stage: POST returned %d.\n", status);
    String responseBody;
    if (status >= 400)
    {
        responseBody = http.getString();
        if (responseBody.length() > 160)
        {
            responseBody.remove(160);
        }
    }
    http.end();
#endif

    if (status < 200 || status >= 300)
    {
#if defined(ESP8266)
        DeviceSerial.printf("Supabase upload failed: status %d%s%s; RSSI %d dBm, free heap %u bytes. Will retry.\n",
                            status, responseBody.isEmpty() ? "" : "; response: ", responseBody.c_str(),
                            WiFi.RSSI(), ESP.getFreeHeap());
#else
        const String errorText = HTTPClient::errorToString(status);
        DeviceSerial.printf("Supabase upload failed: HTTP %d (%s)%s%s; will retry.\n",
                            status, errorText.c_str(), responseBody.isEmpty() ? "" : "; response: ",
                            responseBody.c_str());
#endif
        return false;
    }

    cursorTimestamp_ = sampleTimestamp;
    cursorNeedsCheckpoint_ = true;
    return true;
}

bool CloudSync::saveCursor()
{
    if (fileManager_.saveConfig("cloud_snapshot_cursor_s", String(cursorTimestamp_)))
    {
        cursorNeedsCheckpoint_ = false;
        return true;
    }
    DeviceSerial.println("Could not persist Supabase history cursor; duplicate uploads may occur after reboot.");
    return false;
}
