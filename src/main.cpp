#if defined(ESP8266)
#include <ESP8266WiFi.h>
#else
#include <WiFi.h>
#endif
#include <Wire.h>
#include <math.h>
#include <time.h>

#include "Battery.h"
#include "CloudSync.h"
#include "FileManager.h"
#include "RelayController.h"
#include "SerialLog.h"
#include "VoltageMonitor.h"
#include "WebServer.h"

VoltageMonitor voltageMonitor;
RelayController relayController;
Battery batteries[kBatteryCount] = {
    Battery("Battery 1", voltageMonitor, kBatteryAdsIndex[0], kBatteryAdsChannel[0], kBatteryRelayChannel[0]),
    Battery("Battery 2", voltageMonitor, kBatteryAdsIndex[1], kBatteryAdsChannel[1], kBatteryRelayChannel[1]),
    Battery("Battery 3", voltageMonitor, kBatteryAdsIndex[2], kBatteryAdsChannel[2], kBatteryRelayChannel[2]),
    Battery("Battery 4", voltageMonitor, kBatteryAdsIndex[3], kBatteryAdsChannel[3], kBatteryRelayChannel[3]),
    Battery("Battery 5", voltageMonitor, kBatteryAdsIndex[4], kBatteryAdsChannel[4], kBatteryRelayChannel[4]),
    Battery("Battery 6", voltageMonitor, kBatteryAdsIndex[5], kBatteryAdsChannel[5], kBatteryRelayChannel[5]),
    Battery("Battery 7", voltageMonitor, kBatteryAdsIndex[6], kBatteryAdsChannel[6], kBatteryRelayChannel[6]),
};
FileManager fileManager;
WebServer webServer(relayController, batteries, fileManager);
CloudSync cloudSync(fileManager, relayController);

constexpr uint32_t kSampleIntervalMs = 15UL * 60UL * 1000UL;
constexpr uint32_t kAdcCaptureIntervalMs = 1000UL;
constexpr time_t kEarliestValidTime = 1704067200; // 2024-01-01

unsigned long lastSampleTimestamp = 0;
unsigned long lastAdcCaptureTimestamp = 0;
uint8_t lastSavedBatteryIndex = 0;

void captureBatteryReadings()
{
    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        Battery &battery = batteries[i];
        battery.updateReading();
    }
}

// Lets the 12-hour automatic period continue after a reboot.
void saveRotationElapsed()
{
    fileManager.saveConfig("rotation_elapsed_s", String(relayController.rotationElapsedMs() / 1000UL));
}

void setup()
{
    DeviceSerial.begin(115200);
#if defined(ESP8266)
    DeviceSerial.println(String("Previous reset reason: ") + ESP.getResetReason());
    DeviceSerial.println(ESP.getResetInfo());
    const rst_info *resetInfo = ESP.getResetInfoPtr();
    if (resetInfo != nullptr)
    {
        DeviceSerial.printf("Reset registers: reason=%lu exception=%lu epc1=0x%08lx epc2=0x%08lx epc3=0x%08lx excvaddr=0x%08lx depc=0x%08lx\n",
                            static_cast<unsigned long>(resetInfo->reason),
                            static_cast<unsigned long>(resetInfo->exccause),
                            static_cast<unsigned long>(resetInfo->epc1),
                            static_cast<unsigned long>(resetInfo->epc2),
                            static_cast<unsigned long>(resetInfo->epc3),
                            static_cast<unsigned long>(resetInfo->excvaddr),
                            static_cast<unsigned long>(resetInfo->depc));
    }
#endif

    // Both ADS1115s and the MCP23017 share the board's configured I²C bus.
    Wire.begin(kI2cSdaPin, kI2cSclPin);

    if (!fileManager.begin())
    {
        DeviceSerial.println("LittleFS unavailable; voltage history cannot be saved.");
    }
    voltageMonitor.begin(Wire);
    if (!relayController.begin(Wire))
    {
        DeviceSerial.println("Relay outputs remain unavailable; charger control is disabled.");
    }

    captureBatteryReadings();

    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        const String savedName = fileManager.getBatteryNickname(i);
        if (!savedName.isEmpty())
        {
            batteries[i].setName(savedName);
        }
    }

    // Restore persisted charging state (override first so the charger stays off if overridden).
    const bool savedOverrideOff = fileManager.readConfig("charger_override_off") == "1";
    relayController.setChargerOverrideOff(savedOverrideOff);

    const int savedBatteryIndex = fileManager.readConfig("charge_battery_index").toInt();
    if (savedBatteryIndex >= 1 && savedBatteryIndex <= kBatteryCount)
    {
        relayController.selectChargingBatteryIndex(static_cast<uint8_t>(savedBatteryIndex));
    }

    const bool savedAutoMode = fileManager.readConfig("charge_mode") == "auto";
    relayController.setAutoMode(savedAutoMode);
    const long savedRotationSeconds = fileManager.readConfig("rotation_elapsed_s").toInt();
    relayController.restoreRotationElapsed(static_cast<uint32_t>(constrain(savedRotationSeconds, 0L, 24L * 60L * 60L)) * 1000UL);
    lastSavedBatteryIndex = relayController.chargingBatteryIndex();

    webServer.begin();
    cloudSync.begin();

    lastSampleTimestamp = millis();
    lastAdcCaptureTimestamp = millis();
}

void loop()
{
    relayController.update(batteries);
    webServer.update();
    cloudSync.update();

    const uint8_t currentBatteryIndex = relayController.chargingBatteryIndex();
    if (currentBatteryIndex != lastSavedBatteryIndex)
    {
        lastSavedBatteryIndex = currentBatteryIndex;
        fileManager.saveConfig("charge_battery_index", String(currentBatteryIndex));
        saveRotationElapsed();
    }

    const unsigned long now = millis();

    if (now - lastAdcCaptureTimestamp >= kAdcCaptureIntervalMs)
    {
        lastAdcCaptureTimestamp = now;
        captureBatteryReadings();
    }

    if (now - lastSampleTimestamp >= kSampleIntervalMs)
    {
        lastSampleTimestamp = now;
        if (relayController.autoMode())
        {
            saveRotationElapsed();
        }

        // Without WiFi at startup, the clock is not set, so readings would get a wrong time.
        if (time(nullptr) < kEarliestValidTime)
        {
            DeviceSerial.println("Clock not set; voltage history not saved");
            return;
        }

        FileManager::BatteryLog log;
        log.timestamp = static_cast<uint32_t>(time(nullptr));
        log.activelyChargingBatteryIndex = relayController.chargerEnabled()
                               ? relayController.chargingBatteryIndex()
                               : 0;
        uint8_t validSampleCount = 0;
        for (uint8_t i = 0; i < kBatteryCount; ++i)
        {
            log.voltage[i] = batteries[i].hasValidReading() ? batteries[i].voltage() : NAN;
            if (!isnan(log.voltage[i]) && log.voltage[i] >= 2.0f)
            {
                ++validSampleCount;
            }
        }
        if (validSampleCount == 0)
        {
            DeviceSerial.println("Voltage history skipped: no valid battery readings at or above 2.0 V.");
        }
        else if (fileManager.appendVoltageHistory(log))
        {
            DeviceSerial.printf("Voltage history saved: %u battery samples at epoch %lu.\n",
                                validSampleCount, static_cast<unsigned long>(log.timestamp));
        }
        else
        {
            DeviceSerial.println("Voltage history save failed.");
        }
    }
}
