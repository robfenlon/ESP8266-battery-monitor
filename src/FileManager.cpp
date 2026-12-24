#include "FileManager.h"

#if defined(ESP8266)
#include <SDFS.h>
#endif

FileManager::FileManager()
    : spi_(SPI),
      initialized_(false)
{
}

bool FileManager::begin()
{
    if (initialized_)
    {
        return true;
    }

#if defined(ESP8266)
    pinMode(kCsPin, OUTPUT);
    digitalWrite(kCsPin, HIGH);

    spi_.begin();

    bool sdReady = SD.begin(kCsPin, SPI_HALF_SPEED);
    if (!sdReady)
    {
        delay(50);
        SD.end(false);
        spi_.begin();
        pinMode(kCsPin, OUTPUT);
        digitalWrite(kCsPin, HIGH);
        sdReady = SD.begin(kCsPin, SPI_QUARTER_SPEED);
    }

    if (!sdReady)
#else
    spi_.begin(kSckPin, kMisoPin, kMosiPin, kCsPin);
    if (!SD.begin(kCsPin, spi_))
#endif
    {
        Serial.printf("SD card initialization failed (CS=GPIO%u, SCK=GPIO%u, MISO=GPIO%u, MOSI=GPIO%u)\n",
                      kCsPin, kSckPin, kMisoPin, kMosiPin);
        Serial.println("Check 3.3V power, shared ground, SPI wiring, card seating, and FAT32/exFAT formatting.");
        return false;
    }

#if defined(ESP8266)
    Serial.printf("SD card ready: type=%u FAT type=%u size=%llu bytes\n",
                  SD.type(), SD.fatType(), SD.size64());
#else
    Serial.println("SD card ready");
#endif

    ensureConfigFile();
    ensureHistoryFile();
    ensureBatteryConfigFile();
    initialized_ = true;
    return true;
}

bool FileManager::formatCard()
{
#if defined(ESP8266)
    pinMode(kCsPin, OUTPUT);
    digitalWrite(kCsPin, HIGH);
    spi_.begin();

    SD.end(false);
    SDFS.setConfig(sdfs::SDFSConfig(kCsPin, SPI_QUARTER_SPEED));

    Serial.println("Formatting SD card as FAT/FAT32; this erases all card data...");
    if (!SDFS.format())
    {
        Serial.println("SD card format failed.");
        initialized_ = false;
        return false;
    }

    initialized_ = false;
    Serial.println("SD card format complete.");
    return begin();
#else
    Serial.println("SD card formatting is only implemented for the ESP8266 build.");
    return false;
#endif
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
        sampleRows += String(log.timestamp) + "," + String(i + 1) + "," + String(log.voltage[i], 3) + "\n";
    }
    return writeFile(kHistoryPath, sampleRows, true);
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
    const int keyIndex = config.indexOf(trimmedKey + "=");
    if (keyIndex >= 0)
    {
        const int lineBreakIndex = config.indexOf("\n", keyIndex);
        const int endIndex = lineBreakIndex >= 0 ? lineBreakIndex : config.length();
        config.remove(keyIndex, endIndex - keyIndex);
    }

    if (config.length() > 0 && !config.endsWith("\n"))
    {
        config += "\n";
    }
    config += keyLine + "\n";
    return writeFile(kConfigPath, config, false);
}

String FileManager::readConfig(const String &key) const
{
    if (!isReady())
    {
        return String();
    }

    const String config = readFile(kConfigPath);
    const String searchKey = trim(key) + "=";
    int index = config.indexOf(searchKey);
    if (index < 0)
    {
        return String();
    }

    index += searchKey.length();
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

    File root = SD.open("/");
    if (!root)
    {
        Serial.println("Failed to open SD root directory");
        return;
    }

    while (File entry = root.openNextFile())
    {
        Serial.println(entry.name());
        entry.close();
    }
    root.close();
}

bool FileManager::writeFile(const String &path, const String &content, bool append) const
{
#if defined(ESP8266)
    File file = SD.open(path.c_str(), append ? "a" : "w");
#else
    File file = SD.open(path.c_str(), append ? FILE_APPEND : FILE_WRITE);
#endif
    if (!file)
    {
        Serial.println("Failed to open file for writing: " + path);
        return false;
    }

    const size_t bytesWritten = file.print(content);
    file.close();
    return bytesWritten == content.length();
}

String FileManager::readFile(const String &path) const
{
    File file = SD.open(path.c_str());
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
    if (!SD.exists(kConfigPath))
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
    if (!SD.exists(kHistoryPath))
    {
        return writeFile(kHistoryPath, "timestamp_s,battery_index,voltage_v\n", false);
    }
    return true;
}

bool FileManager::ensureBatteryConfigFile() const
{
    if (SD.exists(kBatteryConfigPath))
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
