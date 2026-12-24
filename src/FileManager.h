#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "HardwareConfig.h"

class FileManager
{
public:
#if defined(ESP8266)
    // WEMOS D1 R1 hardware SPI: SCK=D5/GPIO14, MISO=D6/GPIO12,
    // MOSI=D7/GPIO13, CS=D0/GPIO16. Avoid using boot-strap GPIO15 for SD CS.
    static constexpr int kSckPin = 14;
    static constexpr int kMisoPin = 12;
    static constexpr int kMosiPin = 13;
    static constexpr int kCsPin = 16;
#else
    static constexpr int kSckPin = 18;
    static constexpr int kMisoPin = 19;
    static constexpr int kMosiPin = 23;
    static constexpr int kCsPin = 5;
#endif

    static constexpr const char *kConfigPath = "/config.txt";
    static constexpr const char *kHistoryPath = "/battery_voltage_history.csv";
    static constexpr const char *kBatteryConfigPath = "/battery_config.json";

    struct BatteryLog
    {
        uint32_t timestamp;
        float voltage[kBatteryCount];
    };

    FileManager();

    bool begin();
    bool isReady() const;
    bool appendVoltageHistory(const BatteryLog &log);
    bool saveConfig(const String &key, const String &value);
    String readConfig(const String &key) const;
    bool saveBatteryConfigJson(const String &json);
    String readBatteryConfigJson() const;
    bool saveBatteryNickname(uint8_t batteryIndex, const String &nickname);
    String getBatteryNickname(uint8_t batteryIndex) const;
    void listRoot() const;
    bool formatCard();

private:
    SPIClass &spi_;
    bool initialized_;

    bool writeFile(const String &path, const String &content, bool append = false) const;
    String readFile(const String &path) const;
    bool ensureConfigFile() const;
    bool ensureHistoryFile() const;
    bool ensureBatteryConfigFile() const;
    String trim(const String &value) const;
    uint32_t currentTimestampSeconds() const;
    String escapeJsonString(const String &value) const;
};

#endif
