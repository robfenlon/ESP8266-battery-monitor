#include "FileManager.h"
#include "SerialLog.h"
#include <LittleFS.h>
#if defined(ESP8266)
#include <flash_hal.h>
#endif

namespace
{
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
    recoverHistoryTempFile();
    ensureHistoryFile();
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

    String sampleRows;
    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        if (isnan(log.voltage[i]) || log.voltage[i] < 2.0f)
        {
            continue;
        }
        const bool activelyCharging = log.activelyChargingBatteryIndex == i + 1;
        sampleRows += String(log.timestamp) + "," + String(i + 1) + "," + String(log.voltage[i], 3) + "," +
                  String(activelyCharging ? 1 : 0) + "\n";
    }

    if (sampleRows.isEmpty())
    {
        return true;
    }
    return appendHistoryRows(sampleRows);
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

    uint8_t slots[kHistorySegmentCount];
    const size_t segmentCount = getOrderedHistorySegments(slots, kHistorySegmentCount);
    for (size_t segment = 0; segment < segmentCount; ++segment)
    {
        char path[40];
        getHistorySegmentPath(slots[segment], path, sizeof(path));
        File file = LittleFS.open(path, "r");
        if (!file)
        {
            continue;
        }

        while (file.available())
        {
            String row = file.readStringUntil('\n');
            row.trim();
            const int firstComma = row.indexOf(',');
            const int secondComma = firstComma < 0 ? -1 : row.indexOf(',', firstComma + 1);
            if (firstComma < 0 || secondComma < 0)
            {
                continue;
            }

            const uint32_t rowTimestamp = static_cast<uint32_t>(row.substring(0, firstComma).toInt());
            const int batteryIndex = row.substring(firstComma + 1, secondComma).toInt();
            const int thirdComma = row.indexOf(',', secondComma + 1);
            const float voltage = row.substring(secondComma + 1, thirdComma < 0 ? row.length() : thirdComma).toFloat();
            const bool activelyCharging = thirdComma >= 0 && row.substring(thirdComma + 1).toInt() != 0;
            if (rowTimestamp <= timestamp || batteryIndex < 1 || batteryIndex > kBatteryCount ||
                isnan(voltage) || voltage < 2.0f)
            {
                continue;
            }

            if (logTimestamp == 0 || rowTimestamp < logTimestamp)
            {
                logTimestamp = rowTimestamp;
                for (uint8_t i = 0; i < kBatteryCount; ++i)
                {
                    voltages[i] = NAN;
                }
                activelyChargingBatteryIndex = 0;
            }
            if (rowTimestamp == logTimestamp)
            {
                voltages[batteryIndex - 1] = voltage;
                if (activelyCharging)
                {
                    activelyChargingBatteryIndex = static_cast<uint8_t>(batteryIndex);
                }
            }
        }
        file.close();
    }

    return logTimestamp > timestamp;
}

bool FileManager::recoverHistoryTempFile() const
{
    if (!LittleFS.exists(kHistoryTempPath))
    {
        return true;
    }

    File temp = LittleFS.open(kHistoryTempPath, "r");
    if (!temp)
    {
        return false;
    }

    const String header = temp.readStringUntil('\n');
    const size_t size = temp.size();
    const bool complete = header == "timestamp_s,battery_index,voltage_v" && size > 0 &&
                          temp.seek(size - 1, SeekSet) && temp.read() == '\n';
    temp.close();

    if (!complete)
    {
        LittleFS.remove(kHistoryTempPath);
        return true;
    }

    if (LittleFS.exists(kHistoryPath))
    {
        LittleFS.remove(kHistoryPath);
    }
    if (!LittleFS.rename(kHistoryTempPath, kHistoryPath))
    {
        DeviceSerial.println("Could not recover the completed voltage-history cache write.");
        return false;
    }
    LittleFS.remove(kOldHistoryPath);
    return true;
}

bool FileManager::appendHistoryRows(const String &rows) const
{
    unsigned int cursor = 0;
    while (cursor < rows.length())
    {
        int end = rows.indexOf('\n', cursor);
        if (end < 0)
        {
            end = rows.length();
        }
        String row = rows.substring(cursor, end);
        cursor = end + 1;
        row.trim();
        const int firstComma = row.indexOf(',');
        const int secondComma = firstComma < 0 ? -1 : row.indexOf(',', firstComma + 1);
        if (firstComma < 0 || secondComma < 0)
        {
            continue;
        }
        const uint32_t timestamp = static_cast<uint32_t>(row.substring(0, firstComma).toInt());
        const int batteryIndex = row.substring(firstComma + 1, secondComma).toInt();
        const float voltage = row.substring(secondComma + 1).toFloat();
        if (timestamp == 0 || batteryIndex < 1 || batteryIndex > kBatteryCount ||
            isnan(voltage) || voltage < 2.0f)
        {
            continue;
        }
        if (!appendHistoryRow(row))
        {
            return false;
        }
    }
    return true;
}

bool FileManager::appendHistoryRow(const String &row) const
{
    uint8_t slots[kHistorySegmentCount];
    const size_t count = getOrderedHistorySegments(slots, kHistorySegmentCount);
    uint32_t sequence = count > 0 ? readHistorySegmentSequence(slots[count - 1]) : 0;
    char path[40];
    if (count > 0)
    {
        getHistorySegmentPath(slots[count - 1], path, sizeof(path));
    }
    else
    {
        sequence = 1;
        getHistorySegmentPath(static_cast<uint8_t>(sequence % kHistorySegmentCount), path, sizeof(path));
    }

    File current = sequence > 0 ? LittleFS.open(path, "r") : File();
    const bool currentValid = current && current.size() >= 1;
    const size_t currentSize = currentValid ? current.size() : 0;
    if (current)
    {
        current.close();
    }

    const bool needsNewSegment = !currentValid || currentSize + row.length() + 1 > kHistorySegmentCapacityBytes;
    if (needsNewSegment)
    {
        if (currentValid)
        {
            ++sequence;
        }
        const uint8_t slot = static_cast<uint8_t>(sequence % kHistorySegmentCount);
        getHistorySegmentPath(slot, path, sizeof(path));
        if (LittleFS.exists(path) && !LittleFS.remove(path))
        {
            return false;
        }
        File fresh = LittleFS.open(path, "w");
        if (!fresh)
        {
            return false;
        }
        const String header = "#segment," + String(sequence) + "\ntimestamp_s,battery_index,voltage_v,actively_charging\n";
        const bool headerWritten = fresh.print(header) == header.length();
        fresh.close();
        if (!headerWritten)
        {
            return false;
        }
    }

    File output = LittleFS.open(path, "a");
    if (!output)
    {
        return false;
    }
    const bool written = output.print(row) == row.length() && output.print('\n') == 1;
    output.close();
    return written;
}

uint32_t FileManager::readHistorySegmentSequence(uint8_t slot) const
{
    char path[40];
    getHistorySegmentPath(slot, path, sizeof(path));
    File file = LittleFS.open(path, "r");
    if (!file)
    {
        return 0;
    }
    String header = file.readStringUntil('\n');
    file.close();
    if (!header.startsWith("#segment,"))
    {
        return 0;
    }
    return static_cast<uint32_t>(header.substring(9).toInt());
}

size_t FileManager::getOrderedHistorySegments(uint8_t *slots, size_t capacity) const
{
    if (slots == nullptr || capacity == 0)
    {
        return 0;
    }
    uint32_t sequences[kHistorySegmentCount] = {};
    size_t count = 0;
    for (uint8_t slot = 0; slot < kHistorySegmentCount; ++slot)
    {
        const uint32_t sequence = readHistorySegmentSequence(slot);
        if (sequence == 0)
        {
            continue;
        }
        size_t insertAt = count;
        while (insertAt > 0 && sequences[insertAt - 1] > sequence)
        {
            sequences[insertAt] = sequences[insertAt - 1];
            slots[insertAt] = slots[insertAt - 1];
            --insertAt;
        }
        sequences[insertAt] = sequence;
        slots[insertAt] = slot;
        ++count;
    }
    return count < capacity ? count : capacity;
}

void FileManager::getHistorySegmentPath(uint8_t slot, char *path, size_t pathSize) const
{
    snprintf(path, pathSize, "/battery_history_%02u.csv", slot);
}

size_t FileManager::readVoltageHistoryAfter(uint32_t timestamp, uint8_t batteryIndex,
                                            VoltageHistorySample *samples, size_t capacity) const
{
    if (!isReady() || samples == nullptr || capacity == 0)
    {
        return 0;
    }

    size_t count = 0;
    uint8_t slots[kHistorySegmentCount];
    const size_t segmentCount = getOrderedHistorySegments(slots, kHistorySegmentCount);
    for (size_t segment = 0; segment < segmentCount; ++segment)
    {
        char path[40];
        getHistorySegmentPath(slots[segment], path, sizeof(path));
        File file = LittleFS.open(path, "r");
        if (!file)
        {
            continue;
        }

        while (file.available() && count < capacity)
        {
            String row = file.readStringUntil('\n');
            row.trim();
            const int firstComma = row.indexOf(',');
            const int secondComma = firstComma < 0 ? -1 : row.indexOf(',', firstComma + 1);
            if (firstComma < 0 || secondComma < 0)
            {
                continue;
            }

            const uint32_t rowTimestamp = static_cast<uint32_t>(row.substring(0, firstComma).toInt());
            const int rowBatteryIndex = row.substring(firstComma + 1, secondComma).toInt();
            const int thirdComma = row.indexOf(',', secondComma + 1);
            const float voltage = row.substring(secondComma + 1, thirdComma < 0 ? row.length() : thirdComma).toFloat();
            const bool activelyCharging = thirdComma >= 0 && row.substring(thirdComma + 1).toInt() != 0;
            if (rowTimestamp == 0 || rowBatteryIndex < 1 || rowBatteryIndex > kBatteryCount ||
                isnan(voltage) || voltage < 2.0f ||
                rowTimestamp < timestamp ||
                (rowTimestamp == timestamp && rowBatteryIndex <= batteryIndex))
            {
                continue;
            }

            samples[count].timestamp = rowTimestamp;
            samples[count].batteryIndex = static_cast<uint8_t>(rowBatteryIndex);
            samples[count].voltage = voltage;
            samples[count].activelyCharging = activelyCharging;
            ++count;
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
        uint8_t slots[kHistorySegmentCount];
        const size_t segmentCount = getOrderedHistorySegments(slots, kHistorySegmentCount);
        for (size_t segment = 0; segment < segmentCount; ++segment)
        {
            char path[40];
            getHistorySegmentPath(slots[segment], path, sizeof(path));
            appendVoltageHistoryJson(output, String(path), batteryIndex, firstSample);
        }
    }

    output.print("]}");
}

void FileManager::appendVoltageHistoryJson(Print &output, const String &path, uint8_t batteryIndex, bool &firstSample) const
{
    File file = LittleFS.open(path, "r");
    if (!file)
    {
        return;
    }

    while (file.available())
    {
        String row = file.readStringUntil('\n');
        row.trim();
        const int firstComma = row.indexOf(',');
        const int secondComma = firstComma < 0 ? -1 : row.indexOf(',', firstComma + 1);
        if (firstComma < 0 || secondComma < 0)
        {
            continue; // Ignore the CSV header and malformed rows.
        }

        const int rowBatteryIndex = row.substring(firstComma + 1, secondComma).toInt();
        if (rowBatteryIndex != batteryIndex)
        {
            continue;
        }

        const uint32_t timestamp = static_cast<uint32_t>(row.substring(0, firstComma).toInt());
        const int thirdComma = row.indexOf(',', secondComma + 1);
        const float voltage = row.substring(secondComma + 1, thirdComma < 0 ? row.length() : thirdComma).toFloat();
        const bool activelyCharging = thirdComma >= 0 && row.substring(thirdComma + 1).toInt() != 0;
        if (!firstSample)
        {
            output.print(',');
        }
        output.print("{\"timestamp\":");
        output.print(timestamp);
        output.print(",\"voltage\":");
        output.print(voltage, 3);
        output.print(",\"activelyCharging\":");
        output.print(activelyCharging ? "true" : "false");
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

bool FileManager::ensureHistoryFile() const
{
    bool hasSegments = false;
    for (uint8_t slot = 0; slot < kHistorySegmentCount; ++slot)
    {
        if (readHistorySegmentSequence(slot) > 0)
        {
            hasSegments = true;
            break;
        }
    }
    if (hasSegments || (!LittleFS.exists(kOldHistoryPath) && !LittleFS.exists(kHistoryPath)))
    {
        return true;
    }

    String legacyRows;
    const String paths[] = {kOldHistoryPath, kHistoryPath};
    for (const String &path : paths)
    {
        File file = LittleFS.open(path, "r");
        if (!file)
        {
            continue;
        }
        while (file.available())
        {
            String row = file.readStringUntil('\n');
            row.trim();
            if (row.indexOf(',') >= 0 && row.lastIndexOf(',') > row.indexOf(','))
            {
                legacyRows += row + "\n";
            }
        }
        file.close();
    }

    if (!appendHistoryRows(legacyRows))
    {
        DeviceSerial.println("Could not migrate the existing voltage-history cache.");
        return false;
    }
    LittleFS.remove(kOldHistoryPath);
    LittleFS.remove(kHistoryPath);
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
