#include "FileManager.h"
#include "SerialLog.h"
#include <LittleFS.h>
#if defined(ESP8266)
#include <flash_hal.h>
#endif

namespace
{
constexpr uint8_t kBinaryHistoryHeaderBytes = 10;
constexpr uint8_t kBinaryHistoryVersion = 1;

bool isLittleFsPartitionBlank()
{
#if defined(ESP8266)
    uint32_t buffer[64]; // 256 bytes (one flash page)
    if (!ESP.flashRead(FS_PHYS_ADDR, buffer, sizeof(buffer)))
    {
        return false;
    }
    for (uint32_t word : buffer)
    {
        if (word != 0xFFFFFFFFUL)
        {
            return false;
        }
    }
    return true;
#else
    return false;
#endif
}

// Returns the position of the line "key=...", or -1.
int findConfigLine(const String &config, const String &key)
{
    const String prefix = key + "=";
    if (config.startsWith(prefix))
    {
        return 0;
    }
    const int lineBreakIndex = config.indexOf("\n" + prefix);
    return lineBreakIndex < 0 ? -1 : lineBreakIndex + 1;
}

bool readBinaryHistoryHeader(File &file, uint32_t &sequence)
{
    uint8_t header[kBinaryHistoryHeaderBytes];
    if (file.size() < sizeof(header) || file.read(header, sizeof(header)) != sizeof(header) ||
        header[0] != 'B' || header[1] != 'V' || header[2] != 'H' || header[3] != '2' ||
        header[4] != kBinaryHistoryVersion || header[5] != FileManager::kHistoryRecordBytes)
    {
        return false;
    }
    sequence = static_cast<uint32_t>(header[6]) |
               (static_cast<uint32_t>(header[7]) << 8) |
               (static_cast<uint32_t>(header[8]) << 16) |
               (static_cast<uint32_t>(header[9]) << 24);
    return sequence > 0;
}

bool writeBinaryHistoryHeader(File &file, uint32_t sequence)
{
    const uint8_t header[kBinaryHistoryHeaderBytes] = {
        'B', 'V', 'H', '2', kBinaryHistoryVersion, FileManager::kHistoryRecordBytes,
        static_cast<uint8_t>(sequence),
        static_cast<uint8_t>(sequence >> 8),
        static_cast<uint8_t>(sequence >> 16),
        static_cast<uint8_t>(sequence >> 24)};
    return file.write(header, sizeof(header)) == sizeof(header);
}

void writePackedBits(uint8_t *bytes, uint16_t bitOffset, uint8_t bitCount, uint32_t value)
{
    for (uint8_t bit = 0; bit < bitCount; ++bit)
    {
        if ((value & (1UL << bit)) != 0)
        {
            const uint16_t targetBit = bitOffset + bit;
            bytes[targetBit / 8] |= static_cast<uint8_t>(1U << (targetBit % 8));
        }
    }
}

uint32_t readPackedBits(const uint8_t *bytes, uint16_t bitOffset, uint8_t bitCount)
{
    uint32_t value = 0;
    for (uint8_t bit = 0; bit < bitCount; ++bit)
    {
        const uint16_t sourceBit = bitOffset + bit;
        if ((bytes[sourceBit / 8] & static_cast<uint8_t>(1U << (sourceBit % 8))) != 0)
        {
            value |= 1UL << bit;
        }
    }
    return value;
}

void encodeHistoryRecord(const FileManager::BatteryLog &log, uint8_t record[FileManager::kHistoryRecordBytes])
{
    record[0] = static_cast<uint8_t>(log.timestamp);
    record[1] = static_cast<uint8_t>(log.timestamp >> 8);
    record[2] = static_cast<uint8_t>(log.timestamp >> 16);
    record[3] = static_cast<uint8_t>(log.timestamp >> 24);
    memset(record + 4, 0, FileManager::kHistoryRecordBytes - 4);

    for (uint8_t battery = 0; battery < kBatteryCount; ++battery)
    {
        const float voltage = log.voltage[battery];
        uint16_t millivolts = 0;
        if (!isnan(voltage) && voltage >= 2.0f && voltage <= 32.767f)
        {
            millivolts = static_cast<uint16_t>(voltage * 1000.0f + 0.5f);
        }
        writePackedBits(record + 4, static_cast<uint16_t>(battery) * 15, 15, millivolts);
    }
    const uint8_t activeBattery = log.activelyChargingBatteryIndex <= kBatteryCount
                                      ? log.activelyChargingBatteryIndex
                                      : 0;
    writePackedBits(record + 4, 105, 3, activeBattery);
}

bool decodeHistoryRecord(const uint8_t record[FileManager::kHistoryRecordBytes],
                         uint32_t &timestamp, float voltages[kBatteryCount],
                         uint8_t &activelyChargingBatteryIndex)
{
    timestamp = static_cast<uint32_t>(record[0]) |
                (static_cast<uint32_t>(record[1]) << 8) |
                (static_cast<uint32_t>(record[2]) << 16) |
                (static_cast<uint32_t>(record[3]) << 24);
    const uint8_t *packed = record + 4;
    for (uint8_t battery = 0; battery < kBatteryCount; ++battery)
    {
        const uint16_t millivolts = static_cast<uint16_t>(readPackedBits(packed, static_cast<uint16_t>(battery) * 15, 15));
        voltages[battery] = millivolts == 0 ? NAN : static_cast<float>(millivolts) / 1000.0f;
    }
    activelyChargingBatteryIndex = static_cast<uint8_t>(readPackedBits(packed, 105, 3));
    return timestamp > 0;
}

}

FileManager::FileManager()
    : initialized_(false)
{
}

bool FileManager::begin()
{
    if (initialized_)
    {
        return true;
    }

#if defined(ESP8266)
    LittleFS.setConfig(LittleFSConfig(false));
#endif

    if (!LittleFS.begin())
    {
        if (isLittleFsPartitionBlank())
        {
            DeviceSerial.println("LittleFS partition is blank; formatting...");
            if (!LittleFS.format() || !LittleFS.begin())
            {
                DeviceSerial.println("LittleFS format or mount failed");
                return false;
            }
        }
        else
        {
            DeviceSerial.println("LittleFS mount failed on non-blank partition; refusing to format to preserve data");
            return false;
        }
    }

    ensureConfigFile();
    ensureBatteryConfigFile();
    initialized_ = true;
    DeviceSerial.attachPersistentStorage();

    FSInfo fsInfo;
    if (LittleFS.info(fsInfo))
    {
        DeviceSerial.printf("LittleFS ready: %u bytes used of %u\n", fsInfo.usedBytes, fsInfo.totalBytes);
    }
    return true;
}

bool FileManager::isReady() const
{
    return initialized_;
}

bool FileManager::appendVoltageHistory(const BatteryLog &log)
{
    if (!isReady())
    {
        return false;
    }

    bool hasValidVoltage = false;
    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        hasValidVoltage = hasValidVoltage ||
                  (!isnan(log.voltage[i]) && log.voltage[i] >= 2.0f && log.voltage[i] <= 32.767f);
    }

    if (!hasValidVoltage)
    {
        return true;
    }
    return appendHistorySnapshot(log);
}

FileManager::HistoryStorageUsage FileManager::historyStorageUsage() const
{
    HistoryStorageUsage usage = {0, kHistoryCapacityBytes};
    if (!isReady())
    {
        return usage;
    }

    for (uint8_t slot = 0; slot < kHistorySegmentCount; ++slot)
    {
        char path[40];
        getHistorySegmentPath(slot, path, sizeof(path));
        File file = LittleFS.open(path, "r");
        if (file)
        {
            usage.usedBytes += file.size();
            file.close();
        }
    }
    return usage;
}

bool FileManager::readNextVoltageLogAfter(uint32_t timestamp, uint32_t &logTimestamp,
                                          float voltages[kBatteryCount],
                                          uint8_t &activelyChargingBatteryIndex) const
{
    if (!isReady() || voltages == nullptr)
    {
        return false;
    }

    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        voltages[i] = NAN;
    }
    logTimestamp = 0;
    activelyChargingBatteryIndex = 0;

    HistorySegment segments[kHistorySegmentCount];
    const size_t segmentCount = getOrderedHistorySegments(segments, kHistorySegmentCount);
    for (size_t segment = 0; segment < segmentCount; ++segment)
    {
        char path[40];
        getHistorySegmentPath(segments[segment].slot, path, sizeof(path));
        File file = LittleFS.open(path, "r");
        if (!file)
        {
            continue;
        }

        uint32_t sequence = 0;
        if (!readBinaryHistoryHeader(file, sequence))
        {
            file.close();
            continue;
        }
        uint8_t record[kHistoryRecordBytes];
        while (file.available() >= kHistoryRecordBytes &&
               file.read(record, sizeof(record)) == sizeof(record))
        {
            uint32_t rowTimestamp = 0;
            uint8_t activeBattery = 0;
            float snapshotVoltages[kBatteryCount];
            if (!decodeHistoryRecord(record, rowTimestamp, snapshotVoltages, activeBattery) ||
                rowTimestamp <= timestamp || (logTimestamp != 0 && rowTimestamp >= logTimestamp))
            {
                continue;
            }
            logTimestamp = rowTimestamp;
            activelyChargingBatteryIndex = activeBattery;
            for (uint8_t i = 0; i < kBatteryCount; ++i)
            {
                voltages[i] = snapshotVoltages[i];
            }
        }
        file.close();
    }

    return logTimestamp > timestamp;
}

bool FileManager::appendHistorySnapshot(const BatteryLog &log) const
{
    HistorySegment segments[kHistorySegmentCount];
    const size_t count = getOrderedHistorySegments(segments, kHistorySegmentCount);
    uint32_t sequence = count > 0 ? segments[count - 1].sequence : 0;

    if (count > 0)
    {
        char path[40];
        getHistorySegmentPath(segments[count - 1].slot, path, sizeof(path));
        File current = LittleFS.open(path, "r");
        uint32_t fileSequence = 0;
        const size_t currentSize = current ? current.size() : 0;
        const bool validHeader = current && readBinaryHistoryHeader(current, fileSequence) &&
                                 fileSequence == sequence;
        if (current)
        {
            current.close();
        }

        if (validHeader && currentSize >= kBinaryHistoryHeaderBytes &&
            (currentSize - kBinaryHistoryHeaderBytes) % kHistoryRecordBytes == 0 &&
            currentSize + kHistoryRecordBytes <= kHistorySegmentCapacityBytes)
        {
            uint8_t record[kHistoryRecordBytes];
            encodeHistoryRecord(log, record);
            File output = LittleFS.open(path, "a");
            if (!output)
            {
                return false;
            }
            const bool written = output.write(record, sizeof(record)) == sizeof(record);
            output.close();
            return written;
        }
    }

    sequence = count > 0 ? sequence + 1 : 1;
    const uint8_t slot = static_cast<uint8_t>(sequence % kHistorySegmentCount);
    char path[40];
    getHistorySegmentPath(slot, path, sizeof(path));
    if (LittleFS.exists(path) && !LittleFS.remove(path))
    {
        return false;
    }

    File output = LittleFS.open(path, "w");
    if (!output)
    {
        return false;
    }
    uint8_t record[kHistoryRecordBytes];
    encodeHistoryRecord(log, record);
    const bool written = writeBinaryHistoryHeader(output, sequence) &&
                         output.write(record, sizeof(record)) == sizeof(record);
    output.close();
    return written;
}

bool FileManager::readHistorySegmentInfo(uint8_t slot, HistorySegment &segment) const
{
    char path[40];
    getHistorySegmentPath(slot, path, sizeof(path));
    File file = LittleFS.open(path, "r");
    if (!file)
    {
        return false;
    }
    uint32_t sequence = 0;
    const bool valid = readBinaryHistoryHeader(file, sequence);
    file.close();
    if (!valid)
    {
        return false;
    }
    segment.slot = slot;
    segment.sequence = sequence;
    return true;
}

size_t FileManager::getOrderedHistorySegments(HistorySegment *segments, size_t capacity) const
{
    if (segments == nullptr || capacity == 0)
    {
        return 0;
    }
    HistorySegment sorted[kHistorySegmentCount];
    size_t count = 0;
    for (uint8_t slot = 0; slot < kHistorySegmentCount; ++slot)
    {
        HistorySegment found;
        if (!readHistorySegmentInfo(slot, found))
        {
            continue;
        }
        size_t insertAt = count;
        while (insertAt > 0 && sorted[insertAt - 1].sequence > found.sequence)
        {
            sorted[insertAt] = sorted[insertAt - 1];
            --insertAt;
        }
        sorted[insertAt] = found;
        ++count;
    }
    const size_t resultCount = count < capacity ? count : capacity;
    for (size_t i = 0; i < resultCount; ++i)
    {
        segments[i] = sorted[i];
    }
    return resultCount;
}

void FileManager::getHistorySegmentPath(uint8_t slot, char *path, size_t pathSize) const
{
    snprintf(path, pathSize, "/battery_history_%02u.bin", slot);
}

size_t FileManager::readVoltageHistoryAfter(uint32_t timestamp, uint8_t batteryIndex,
                                            VoltageHistorySample *samples, size_t capacity) const
{
    if (!isReady() || samples == nullptr || capacity == 0)
    {
        return 0;
    }

    size_t count = 0;
    HistorySegment segments[kHistorySegmentCount];
    const size_t segmentCount = getOrderedHistorySegments(segments, kHistorySegmentCount);
    for (size_t segment = 0; segment < segmentCount; ++segment)
    {
        char path[40];
        getHistorySegmentPath(segments[segment].slot, path, sizeof(path));
        File file = LittleFS.open(path, "r");
        if (!file)
        {
            continue;
        }

        uint32_t sequence = 0;
        if (!readBinaryHistoryHeader(file, sequence))
        {
            file.close();
            continue;
        }
        uint8_t record[kHistoryRecordBytes];
        while (count < capacity && file.available() >= kHistoryRecordBytes &&
               file.read(record, sizeof(record)) == sizeof(record))
        {
            uint32_t rowTimestamp = 0;
            uint8_t activeBattery = 0;
            float snapshotVoltages[kBatteryCount];
            if (!decodeHistoryRecord(record, rowTimestamp, snapshotVoltages, activeBattery))
            {
                continue;
            }
            for (uint8_t sampleBattery = 1; sampleBattery <= kBatteryCount && count < capacity; ++sampleBattery)
            {
                if (rowTimestamp < timestamp ||
                    (rowTimestamp == timestamp && sampleBattery <= batteryIndex) ||
                    isnan(snapshotVoltages[sampleBattery - 1]))
                {
                    continue;
                }
                samples[count].timestamp = rowTimestamp;
                samples[count].batteryIndex = sampleBattery;
                samples[count].voltage = snapshotVoltages[sampleBattery - 1];
                samples[count].activelyCharging = activeBattery == sampleBattery;
                ++count;
            }
        }
        file.close();
        if (count == capacity)
        {
            break;
        }
    }
    return count;
}

void FileManager::writeVoltageHistoryJson(Print &output, uint8_t batteryIndex) const
{
    output.print("{\"batteryIndex\":");
    output.print(batteryIndex);
    output.print(",\"samples\":[");

    bool firstSample = true;
    if (isReady())
    {
        HistorySegment segments[kHistorySegmentCount];
        const size_t segmentCount = getOrderedHistorySegments(segments, kHistorySegmentCount);
        for (size_t segment = 0; segment < segmentCount; ++segment)
        {
            appendVoltageHistoryJson(output, segments[segment], batteryIndex, firstSample);
        }
    }

    output.print("]}");
}

void FileManager::appendVoltageHistoryJson(Print &output, const HistorySegment &segment,
                                           uint8_t batteryIndex, bool &firstSample) const
{
    char path[40];
    getHistorySegmentPath(segment.slot, path, sizeof(path));
    File file = LittleFS.open(path, "r");
    if (!file)
    {
        return;
    }

    uint32_t sequence = 0;
    if (!readBinaryHistoryHeader(file, sequence))
    {
        file.close();
        return;
    }
    uint8_t record[kHistoryRecordBytes];
    while (file.available() >= kHistoryRecordBytes &&
           file.read(record, sizeof(record)) == sizeof(record))
    {
        uint32_t timestamp = 0;
        uint8_t activeBattery = 0;
        float voltages[kBatteryCount];
        if (!decodeHistoryRecord(record, timestamp, voltages, activeBattery) ||
            isnan(voltages[batteryIndex - 1]))
        {
            continue;
        }
        if (!firstSample)
        {
            output.print(',');
        }
        output.print("{\"timestamp\":");
        output.print(timestamp);
        output.print(",\"voltage\":");
        output.print(voltages[batteryIndex - 1], 3);
        output.print(",\"activelyCharging\":");
        output.print(activeBattery == batteryIndex ? "true" : "false");
        output.print('}');
        firstSample = false;
    }
    file.close();
}

bool FileManager::saveConfig(const String &key, const String &value)
{
    if (!isReady() || !ensureConfigFile())
    {
        return false;
    }

    String config = readFile(kConfigPath);
    const String trimmedKey = trim(key);
    const String trimmedValue = trim(value);
    if (trimmedKey.isEmpty())
    {
        return false;
    }

    const String keyLine = trimmedKey + "=" + trimmedValue;
    const int lineIndex = findConfigLine(config, trimmedKey);
    if (lineIndex >= 0)
    {
        const int lineBreakIndex = config.indexOf("\n", lineIndex);
        const int endIndex = lineBreakIndex >= 0 ? lineBreakIndex : config.length();
        if (config.substring(lineIndex, endIndex) == keyLine)
        {
            return true; // Unchanged, so spare the flash.
        }
        config = config.substring(0, lineIndex) + keyLine + config.substring(endIndex);
    }
    else
    {
        if (config.length() > 0 && !config.endsWith("\n"))
        {
            config += "\n";
        }
        config += keyLine + "\n";
    }
    return writeFile(kConfigPath, config, false);
}

String FileManager::readConfig(const String &key) const
{
    if (!isReady())
    {
        return String();
    }

    const String config = readFile(kConfigPath);
    const String trimmedKey = trim(key);
    int index = findConfigLine(config, trimmedKey);
    if (index < 0)
    {
        return String();
    }

    index += trimmedKey.length() + 1;
    int endIndex = config.indexOf("\n", index);
    if (endIndex < 0)
    {
        endIndex = config.length();
    }

    String result = config.substring(index, endIndex);
    result.trim();
    return result;
}

void FileManager::listRoot() const
{
    if (!isReady())
    {
        return;
    }

    Dir root = LittleFS.openDir("/");
    while (root.next())
    {
        DeviceSerial.println(root.fileName());
    }
}

bool FileManager::writeFile(const String &path, const String &content, bool append) const
{
    File file = LittleFS.open(path, append ? "a" : "w");
    if (!file)
    {
        DeviceSerial.println("Failed to open file for writing: " + path);
        return false;
    }

    const size_t bytesWritten = file.print(content);
    file.close();
    return bytesWritten == content.length();
}

String FileManager::readFile(const String &path) const
{
    File file = LittleFS.open(path, "r");
    if (!file)
    {
        return String();
    }

    String content;
    while (file.available())
    {
        content += static_cast<char>(file.read());
    }
    file.close();
    return content;
}

bool FileManager::ensureConfigFile() const
{
    if (!LittleFS.exists(kConfigPath))
    {
        String config = "# Battery monitor configuration\n";
        config += "wifi_ssid=\n";
        config += "wifi_password=\n";
        config += "low_voltage_threshold=11.8\n";
        config += "high_voltage_threshold=15.0\n";
        config += "charge_battery_index=0\n";
        return writeFile(kConfigPath, config, false);
    }
    return true;
}

bool FileManager::ensureBatteryConfigFile() const
{
    if (LittleFS.exists(kBatteryConfigPath))
    {
        return true;
    }

    String defaultConfig = "[";
    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        if (i > 0)
        {
            defaultConfig += ",";
        }
        defaultConfig += "\"Battery " + String(i + 1) + "\"";
    }
    defaultConfig += "]";
    return writeFile(kBatteryConfigPath, defaultConfig, false);
}

String FileManager::trim(const String &value) const
{
    String copy = value;
    copy.trim();
    return copy;
}

uint32_t FileManager::currentTimestampSeconds() const
{
    return static_cast<uint32_t>(millis() / 1000UL);
}

String FileManager::escapeJsonString(const String &value) const
{
    String escaped = value;
    escaped.replace("\\", "\\\\");
    escaped.replace("\"", "\\\"");
    escaped.replace("\n", "\\n");
    escaped.replace("\r", "\\r");
    return escaped;
}

bool FileManager::saveBatteryConfigJson(const String &json)
{
    if (!isReady() || json.length() == 0 || json.indexOf('[') < 0 || json.indexOf(']') < 0)
    {
        return false;
    }
    return writeFile(kBatteryConfigPath, json, false);
}

String FileManager::readBatteryConfigJson() const
{
    if (!isReady())
    {
        return String("[]");
    }

    const String config = readFile(kBatteryConfigPath);
    return config.length() == 0 ? String("[]") : config;
}

bool FileManager::saveBatteryNickname(uint8_t batteryIndex, const String &nickname)
{
    if (!isReady() || batteryIndex >= kBatteryCount || nickname.isEmpty())
    {
        return false;
    }

    String names[kBatteryCount];
    const String json = readBatteryConfigJson();
    int cursor = 0;
    uint8_t index = 0;

    while (index < kBatteryCount && cursor >= 0)
    {
        const int startQuote = json.indexOf('\"', cursor);
        if (startQuote < 0)
        {
            break;
        }
        const int endQuote = json.indexOf('\"', startQuote + 1);
        if (endQuote < 0)
        {
            break;
        }
        names[index] = json.substring(startQuote + 1, endQuote);
        cursor = endQuote + 1;
        ++index;
    }

    for (uint8_t i = index; i < kBatteryCount; ++i)
    {
        names[i] = "Battery " + String(i + 1);
    }
    names[batteryIndex] = nickname;

    String updatedJson = "[";
    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        if (i > 0)
        {
            updatedJson += ",";
        }
        updatedJson += "\"" + escapeJsonString(names[i]) + "\"";
    }
    updatedJson += "]";
    return saveBatteryConfigJson(updatedJson);
}

String FileManager::getBatteryNickname(uint8_t batteryIndex) const
{
    if (!isReady() || batteryIndex >= kBatteryCount)
    {
        return String();
    }

    const String json = readBatteryConfigJson();
    int cursor = 0;
    uint8_t index = 0;
    while (index < kBatteryCount && cursor >= 0)
    {
        const int startQuote = json.indexOf('\"', cursor);
        if (startQuote < 0)
        {
            break;
        }
        const int endQuote = json.indexOf('\"', startQuote + 1);
        if (endQuote < 0)
        {
            break;
        }
        if (index == batteryIndex)
        {
            return json.substring(startQuote + 1, endQuote);
        }
        cursor = endQuote + 1;
        ++index;
    }
    return String();
}
