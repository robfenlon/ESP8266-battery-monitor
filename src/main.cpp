#if defined(ESP8266)
#include <ESP8266WiFi.h>
#else
#include <WiFi.h>
#endif
#include <Wire.h>
#include <math.h>
#include <time.h>

#include "Battery.h"
#include "FileManager.h"
#include "RelayController.h"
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

constexpr uint32_t kSampleIntervalMs = 15UL * 60UL * 1000UL;
constexpr uint32_t kChargeRotationIntervalMs = 12UL * 60UL * 60UL * 1000UL;
constexpr uint32_t kAdcPrintIntervalMs = 1000UL;

unsigned long lastSampleTimestamp = 0;
unsigned long lastChargeRotationTimestamp = 0;
unsigned long lastAdcPrintTimestamp = 0;

void printBatteryReadings()
{
    Serial.println("--- Raw ADS1115 channels ---");
    for (uint8_t adsIndex = 0; adsIndex < kAdsCount; ++adsIndex)
    {
        if (!voltageMonitor.isReady(adsIndex))
        {
            Serial.printf("ADS 0x%02X unavailable\n", kAdsAddresses[adsIndex]);
            continue;
        }

        for (uint8_t channel = 0; channel < 4; ++channel)
        {
            const float adcVoltage = voltageMonitor.readAdcInputVoltage(adsIndex, channel);
            Serial.printf("ADS 0x%02X CH%u: %.3f V\n",
                          kAdsAddresses[adsIndex], channel, adcVoltage);
        }
    }

    Serial.println("--- Mapped batteries ---");
    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        Battery &battery = batteries[i];
        battery.updateReading();
        const float adcInputVoltage = voltageMonitor.readAdcInputVoltage(battery.adsIndex(), battery.adsChannel());

        Serial.printf("Battery %u (ADS 0x%02X channel %u, ADC %.3f V): ",
                      i + 1,
                      kAdsAddresses[battery.adsIndex()],
                  battery.adsChannel(),
                  adcInputVoltage);
        if (battery.hasValidReading())
        {
            Serial.printf("%.3f V\n", battery.voltage());
        }
        else
        {
            Serial.println("unavailable");
        }
    }
}

void setup()
{
    Serial.begin(115200);

    // Both ADS1115s and the MCP23017 share the board's configured I²C bus.
    Wire.begin(kI2cSdaPin, kI2cSclPin);

    fileManager.begin();
    voltageMonitor.begin(Wire);
    if (!relayController.begin(Wire))
    {
        Serial.println("Relay outputs remain unavailable; charger control is disabled.");
    }

    // printBatteryReadings();

    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        const String savedName = fileManager.getBatteryNickname(i);
        if (!savedName.isEmpty())
        {
            batteries[i].setName(savedName);
        }
    }

    // All relays stay off at boot. A battery path must be selected explicitly.
    webServer.begin();

    lastSampleTimestamp = millis();
    lastAdcPrintTimestamp = millis();
    lastChargeRotationTimestamp = millis();
}

void loop()
{
    relayController.update();
    webServer.update();

    const unsigned long now = millis();

    if (now - lastAdcPrintTimestamp >= kAdcPrintIntervalMs)
    {
        lastAdcPrintTimestamp = now;
        // printBatteryReadings();
    }

    if (now - lastSampleTimestamp >= kSampleIntervalMs)
    {
        lastSampleTimestamp = now;

        FileManager::BatteryLog log;
        log.timestamp = static_cast<uint32_t>(time(nullptr));
        for (uint8_t i = 0; i < kBatteryCount; ++i)
        {
            log.voltage[i] = batteries[i].hasValidReading() ? batteries[i].voltage() : NAN;
        }
        fileManager.appendVoltageHistory(log);
    }

    if (now - lastChargeRotationTimestamp >= kChargeRotationIntervalMs)
    {
        lastChargeRotationTimestamp = now;
        const uint8_t currentIndex = relayController.chargingBatteryIndex();
        bool selectedNextBattery = false;

        for (uint8_t offset = 1; currentIndex > 0 && offset <= kBatteryCount; ++offset)
        {
            const uint8_t candidateIndex = ((currentIndex + offset - 1) % kBatteryCount) + 1;
            const Battery &candidate = batteries[candidateIndex - 1];
            if (candidateIndex != currentIndex && candidate.hasValidReading() && candidate.voltage() >= 6.0f)
            {
                selectedNextBattery = relayController.selectChargingBatteryIndex(candidateIndex);
                if (selectedNextBattery)
                {
                    Serial.printf("Selected battery %u for charging path; charger supply remains unchanged.\n", candidateIndex);
                }
                break;
            }
        }

        if (!selectedNextBattery)
        {
            Serial.println("No other battery with a valid reading above 6V is available for rotation.");
        }
    }
}
