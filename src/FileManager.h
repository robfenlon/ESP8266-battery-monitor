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
    static constexpr const char *kHistoryTempPath = "/battery_voltage_history.tmp";
    static constexpr const char *kBatteryConfigPath = "/battery_config.json";

    static constexpr uint32_t kHistoryCapacityBytes = 750UL * 1024UL;
    static constexpr uint8_t kHistorySegmentCount = 24;
    static constexpr uint32_t kHistorySegmentCapacityBytes = kHistoryCapacityBytes / kHistorySegmentCount;

    struct HistoryStorageUsage
    {
        uint32_t usedBytes;
        uint32_t capacityBytes;
    };

    struct BatteryLog
    {
        uint32_t timestamp;
        uint8_t activelyChargingBatteryIndex; // 1-based when the charger relay is on; 0 otherwise.
        float voltage[kBatteryCount];
    };

    struct VoltageHistorySample
    {
        uint32_t timestamp;
        uint8_t batteryIndex; // 1-based, matching the public device API.
        float voltage;
        bool activelyCharging;
    };

    FileManager();

    bool begin();
    bool isReady() const;
    bool appendVoltageHistory(const BatteryLog &log);
    HistoryStorageUsage historyStorageUsage() const;
    bool readNextVoltageLogAfter(uint32_t timestamp, uint32_t &logTimestamp,
                                 float voltages[kBatteryCount],
                                 uint8_t &activelyChargingBatteryIndex) const;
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
    bool recoverHistoryTempFile() const;
    bool appendHistoryRows(const String &rows) const;
    bool appendHistoryRow(const String &row) const;
    uint32_t readHistorySegmentSequence(uint8_t slot) const;
    size_t getOrderedHistorySegments(uint8_t *slots, size_t capacity) const;
    void getHistorySegmentPath(uint8_t slot, char *path, size_t pathSize) const;
    bool ensureConfigFile() const;
    bool ensureHistoryFile() const;
    void appendVoltageHistoryJson(Print &output, const String &path, uint8_t batteryIndex, bool &firstSample) const;
    bool ensureBatteryConfigFile() const;
    String trim(const String &value) const;
    uint32_t currentTimestampSeconds() const;
    String escapeJsonString(const String &value) const;
};

#endif
