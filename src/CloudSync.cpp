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
#ifndef SUPABASE_ANON_KEY
#define SUPABASE_ANON_KEY ""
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

String makeFunctionUrl()
{
    String base = SUPABASE_URL;
    while (base.endsWith("/"))
    {
        base.remove(base.length() - 1);
    }
    return base + "/functions/v1/ingest-battery-telemetry";
}
}

CloudSync::CloudSync(FileManager &fileManager, RelayController &relayController)
    : fileManager_(fileManager),
      relayController_(relayController),
      cursorTimestamp_(0),
      cursorBatteryIndex_(0),
      lastAttemptMs_(0),
    lastStatusUploadMs_(0),
    lastReportedSelectedBatteryIndex_(0xFF),
      successfulBatchesSinceCheckpoint_(0),
      cursorNeedsCheckpoint_(false)
{
}

void CloudSync::begin()
{
    const String cursor = fileManager_.readConfig("cloud_history_cursor");
    const int separator = cursor.indexOf(',');
    if (separator >= 0)
    {
        cursorTimestamp_ = static_cast<uint32_t>(cursor.substring(0, separator).toInt());
        cursorBatteryIndex_ = static_cast<uint8_t>(constrain(cursor.substring(separator + 1).toInt(), 0, kBatteryCount));
    }

    if (!isConfigured())
    {
        DeviceSerial.println("Supabase sync is not configured; local monitoring remains active.");
    }
    else
    {
        DeviceSerial.println("Supabase telemetry sync configured.");
    }
}

bool CloudSync::isConfigured() const
{
    return String(SUPABASE_URL).startsWith("https://") && String(SUPABASE_ANON_KEY).length() > 0 &&
           String(SUPABASE_DEVICE_ID).length() > 0 && String(SUPABASE_DEVICE_TOKEN).length() >= 32 &&
           String(SUPABASE_ROOT_CA).length() > 0;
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
    lastAttemptMs_ = nowMs;

    const time_t now = time(nullptr);
    if (now < kEarliestValidTime)
    {
        return;
    }

    if (uploadBatch(static_cast<uint32_t>(now)))
    {
        if (cursorNeedsCheckpoint_ && ++successfulBatchesSinceCheckpoint_ >= kCheckpointEveryBatches)
        {
            saveCursor();
            successfulBatchesSinceCheckpoint_ = 0;
        }
    }
}

bool CloudSync::uploadBatch(uint32_t observedAt)
{
    FileManager::VoltageHistorySample samples[kBatchSize];
    const size_t sampleCount = fileManager_.readVoltageHistoryAfter(
        cursorTimestamp_, cursorBatteryIndex_, samples, kBatchSize);
    const uint8_t selectedBatteryIndex = relayController_.chargingBatteryIndex();
    const bool statusDue = lastReportedSelectedBatteryIndex_ != selectedBatteryIndex ||
                           millis() - lastStatusUploadMs_ >= kStatusHeartbeatMs;
    if (sampleCount == 0 && !statusDue)
    {
        return true;
    }

    String body;
    body.reserve(128 + sampleCount * 75);
    body = "{\"deviceId\":\"";
    body += SUPABASE_DEVICE_ID;
    body += "\",\"selectedBatteryIndex\":";
    body += String(selectedBatteryIndex);
    body += ",\"observedAt\":";
    body += String(observedAt);
    body += ",\"samples\":[";

    for (size_t i = 0; i < sampleCount; ++i)
    {
        if (i > 0)
        {
            body += ',';
        }
        body += "{\"batteryIndex\":";
        body += String(samples[i].batteryIndex);
        body += ",\"timestamp\":";
        body += String(samples[i].timestamp);
        body += ",\"voltage\":";
        body += String(samples[i].voltage, 3);
        body += '}';
    }
    body += "]}";

#if defined(ESP8266)
    BearSSL::X509List trustAnchors(SUPABASE_ROOT_CA);
    BearSSL::WiFiClientSecure client;
    client.setTrustAnchors(&trustAnchors);
#else
    WiFiClientSecure client;
    client.setCACert(SUPABASE_ROOT_CA);
#endif

    HTTPClient http;
    http.setTimeout(1500);
    if (!http.begin(client, makeFunctionUrl()))
    {
        DeviceSerial.println("Supabase HTTPS connection setup failed.");
        return false;
    }

    http.addHeader("Content-Type", "application/json");
    http.addHeader("apikey", SUPABASE_ANON_KEY);
    http.addHeader("Authorization", String("Bearer ") + SUPABASE_ANON_KEY);
    http.addHeader("x-device-token", SUPABASE_DEVICE_TOKEN);
    const int status = http.POST(body);
    http.end();

    if (status < 200 || status >= 300)
    {
        DeviceSerial.printf("Supabase upload failed (HTTP %d); will retry.\n", status);
        return false;
    }

    if (sampleCount > 0)
    {
        cursorTimestamp_ = samples[sampleCount - 1].timestamp;
        cursorBatteryIndex_ = samples[sampleCount - 1].batteryIndex;
        cursorNeedsCheckpoint_ = true;
    }
    lastReportedSelectedBatteryIndex_ = selectedBatteryIndex;
    lastStatusUploadMs_ = millis();
    return true;
}

bool CloudSync::saveCursor()
{
    if (fileManager_.saveConfig("cloud_history_cursor", String(cursorTimestamp_) + "," + String(cursorBatteryIndex_)))
    {
        cursorNeedsCheckpoint_ = false;
        return true;
    }
    DeviceSerial.println("Could not persist Supabase history cursor; duplicate uploads may occur after reboot.");
    return false;
}
