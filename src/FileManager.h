#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <Arduino.h>
#include <FS.h>
#include "HardwareConfig.h"

class FileManager
{
public:
    static constexpr const char *kConfigPath = "/config.txt";
    static constexpr const char *kBatteryConfigPath = "/battery_config.json";

    static constexpr uint32_t kHistoryCapacityBytes = 750UL * 1024UL;
    static constexpr uint8_t kHistorySegmentCount = 24;
    static constexpr uint32_t kHistorySegmentCapacityBytes = kHistoryCapacityBytes / kHistorySegmentCount;
    static constexpr uint8_t kHistoryRecordBytes = 18;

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

    struct HistorySegment
    {
        uint8_t slot;
        uint32_t sequence;
    };

    // State of one chunked voltage-history JSON response, kept between send callbacks so
    // that only the bytes for the current TCP send buffer are held in RAM.
    struct VoltageHistoryJsonCursor
    {
        enum class Stage : uint8_t
        {
            Prefix,
            Samples,
            Done
        };

        uint8_t batteryIndex; // 1-based, matching the public device API.
        uint32_t since;       // Unix epoch seconds; 0 returns all retained samples.
        HistorySegment segments[kHistorySegmentCount];
        uint8_t segmentCount;
        uint8_t segmentPosition;
        uint32_t offset; // Next record's byte offset in the current segment; 0 until it is opened.
        Stage stage;
        bool firstSample;
        char pending[80]; // JSON text that did not fit in the previous send buffer.
        uint8_t pendingLength;
        uint8_t pendingOffset;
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
    void beginVoltageHistoryJson(VoltageHistoryJsonCursor &cursor, uint8_t batteryIndex, uint32_t since) const;
    // Fills up to capacity bytes; returns 0 only once the whole JSON document has been produced.
    size_t readVoltageHistoryJson(VoltageHistoryJsonCursor &cursor, uint8_t *buffer, size_t capacity) const;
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
    bool appendHistorySnapshot(const BatteryLog &log) const;
    bool readHistorySegmentInfo(uint8_t slot, HistorySegment &segment) const;
    size_t getOrderedHistorySegments(HistorySegment *segments, size_t capacity) const;
    void getHistorySegmentPath(uint8_t slot, char *path, size_t pathSize) const;
    bool ensureConfigFile() const;
    bool readNextVoltageHistorySample(VoltageHistoryJsonCursor &cursor, File &file, uint32_t &fileSize,
                                      uint32_t &timestamp, uint16_t &millivolts, bool &activelyCharging) const;
    bool ensureBatteryConfigFile() const;
    String trim(const String &value) const;
    uint32_t currentTimestampSeconds() const;
    String escapeJsonString(const String &value) const;
};

#endif
