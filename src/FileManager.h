#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <Arduino.h>
#include "HardwareConfig.h"

class FileManager
{
public:
    static constexpr const char *kConfigPath = "/config.txt";
    static constexpr const char *kHistoryPath = "/battery_voltage_history.csv";
    static constexpr const char *kOldHistoryPath = "/battery_voltage_history.1.csv";
    static constexpr const char *kBatteryConfigPath = "/battery_config.json";

    // Two files of this size fit in the 1000 KB partition, with room for the settings.
    // Each holds about a month of samples for 7 batteries, every 15 minutes.
    static constexpr size_t kMaxHistoryFileBytes = 384UL * 1024UL;

    struct BatteryLog
    {
        uint32_t timestamp;
        float voltage[kBatteryCount];
    };

    struct VoltageHistorySample
    {
        uint32_t timestamp;
        uint8_t batteryIndex; // 1-based, matching the public device API.
        float voltage;
    };

    FileManager();

    bool begin();
    bool isReady() const;
    bool appendVoltageHistory(const BatteryLog &log);
    size_t readVoltageHistoryAfter(uint32_t timestamp, uint8_t batteryIndex,
                                   VoltageHistorySample *samples, size_t capacity) const;
    void writeVoltageHistoryJson(Print &output, uint8_t batteryIndex) const;
    bool saveConfig(const String &key, const String &value);
    String readConfig(const String &key) const;
    bool saveBatteryConfigJson(const String &json);
    String readBatteryConfigJson() const;
    bool saveBatteryNickname(uint8_t batteryIndex, const String &nickname);
    String getBatteryNickname(uint8_t batteryIndex) const;
    void listRoot() const;

private:
    bool initialized_;

    bool writeFile(const String &path, const String &content, bool append = false) const;
    String readFile(const String &path) const;
    bool ensureConfigFile() const;
    bool ensureHistoryFile() const;
    bool rotateHistoryIfFull(size_t bytesToAdd) const;
    void appendVoltageHistoryJson(Print &output, const String &path, uint8_t batteryIndex, bool &firstSample) const;
    bool ensureBatteryConfigFile() const;
    String trim(const String &value) const;
    uint32_t currentTimestampSeconds() const;
    String escapeJsonString(const String &value) const;
};

#endif
