#include "SerialLog.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <LittleFS.h>

namespace
{
void getPersistentSlotPath(uint8_t slot, char *path, size_t pathSize)
{
    snprintf(path, pathSize, "/device_log_%02u.csv", slot);
}
}

SerialLog DeviceSerial;

SerialLog::SerialLog()
    : pendingLength_(0),
      pendingUptimeMs_(0),
      pendingTimestamp_(0),
      oldestEntry_(0),
    entryCount_(0),
    persistentSequence_(0),
    persistentStorageReady_(false)
{
}

void SerialLog::begin(unsigned long baudRate)
{
    Serial.begin(baudRate);
}

void SerialLog::attachPersistentStorage()
{
    if (persistentStorageReady_)
    {
        return;
    }

    persistentSequence_ = findLatestPersistentSequence();

    // Persist any messages emitted while LittleFS was mounting (for example a format notice).
    size_t firstIndex;
    size_t count;
    noInterrupts();
    firstIndex = oldestEntry_;
    count = entryCount_;
    interrupts();
    for (size_t i = 0; i < count; ++i)
    {
        Entry entry;
        noInterrupts();
        entry = entries_[(firstIndex + i) % kMaxEntries];
        interrupts();
        persistEntry(entry);
    }

    restorePersistentEntries(persistentSequence_);
    persistentStorageReady_ = true;
}

size_t SerialLog::write(uint8_t value)
{
    const size_t written = Serial.write(value);
    if (written == 0)
    {
        return 0;
    }

    if (value == '\r')
    {
        return written;
    }
    if (value == '\n')
    {
        commitPendingMessage();
        return written;
    }

    noInterrupts();
    if (pendingLength_ == 0)
    {
        pendingUptimeMs_ = millis();
        const time_t now = time(nullptr);
        pendingTimestamp_ = now >= 1704067200 ? static_cast<uint32_t>(now) : 0;
    }
    if (pendingLength_ < kMaxMessageLength - 1)
    {
        pendingMessage_[pendingLength_++] = static_cast<char>(value);
    }
    interrupts();
    return written;
}

size_t SerialLog::write(const uint8_t *buffer, size_t size)
{
    size_t written = 0;
    while (written < size && write(buffer[written]) != 0)
    {
        ++written;
    }
    return written;
}

void SerialLog::printf(const char *format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (length <= 0)
    {
        return;
    }
    const size_t bytesToWrite = static_cast<size_t>(length) < sizeof(buffer) ? static_cast<size_t>(length) : sizeof(buffer) - 1;
    write(reinterpret_cast<const uint8_t *>(buffer), bytesToWrite);
}

void SerialLog::commitPendingMessage()
{
    Entry entry;
    noInterrupts();
    if (pendingLength_ == 0)
    {
        interrupts();
        return;
    }

    pendingMessage_[pendingLength_] = '\0';
    entry.uptimeMs = pendingUptimeMs_;
    entry.timestamp = pendingTimestamp_;
    memcpy(entry.message, pendingMessage_, pendingLength_ + 1);
    pendingLength_ = 0;
    removeExpiredEntries(millis());
    appendEntryToMemory(entry);
    const bool persist = persistentStorageReady_;
    interrupts();

    if (persist)
    {
        persistEntry(entry);
    }
}

void SerialLog::appendEntryToMemory(const Entry &entry)
{
    size_t writeIndex;
    if (entryCount_ < kMaxEntries)
    {
        writeIndex = (oldestEntry_ + entryCount_) % kMaxEntries;
        ++entryCount_;
    }
    else
    {
        writeIndex = oldestEntry_;
        oldestEntry_ = (oldestEntry_ + 1) % kMaxEntries;
    }
    entries_[writeIndex] = entry;
}

void SerialLog::persistEntry(const Entry &entry)
{
    const uint32_t sequence = ++persistentSequence_;
    char path[24];
    getPersistentSlotPath(static_cast<uint8_t>(sequence % kMaxEntries), path, sizeof(path));

    File file = LittleFS.open(path, "w");
    if (!file)
    {
        Serial.println("Could not open persistent serial log slot.");
        return;
    }

    char line[176];
    const int length = snprintf(line, sizeof(line), "%lu,%lu,%lu,%s\n",
                                static_cast<unsigned long>(sequence),
                                static_cast<unsigned long>(entry.timestamp),
                                static_cast<unsigned long>(entry.uptimeMs), entry.message);
    const bool written = length > 0 && static_cast<size_t>(length) < sizeof(line) &&
                         file.write(reinterpret_cast<const uint8_t *>(line), static_cast<size_t>(length)) == static_cast<size_t>(length);
    file.close();
    if (!written)
    {
        Serial.println("Could not commit persistent serial log entry.");
    }
}

bool SerialLog::readPersistentSlot(uint8_t slot, uint32_t &sequence, Entry &entry) const
{
    char path[24];
    getPersistentSlotPath(slot, path, sizeof(path));
    File file = LittleFS.open(path, "r");
    if (!file)
    {
        return false;
    }

    String row = file.readStringUntil('\n');
    file.close();
    const int firstComma = row.indexOf(',');
    const int secondComma = firstComma < 0 ? -1 : row.indexOf(',', firstComma + 1);
    const int thirdComma = secondComma < 0 ? -1 : row.indexOf(',', secondComma + 1);
    if (firstComma < 0 || secondComma < 0 || thirdComma < 0)
    {
        return false;
    }

    sequence = static_cast<uint32_t>(row.substring(0, firstComma).toInt());
    entry.timestamp = static_cast<uint32_t>(row.substring(firstComma + 1, secondComma).toInt());
    const String message = row.substring(thirdComma + 1);
    const size_t messageLength = min(message.length(), kMaxMessageLength - 1);
    memcpy(entry.message, message.c_str(), messageLength);
    entry.message[messageLength] = '\0';

    const uint32_t nowMs = millis();
    const time_t now = time(nullptr);
    if (entry.timestamp > 0 && now >= static_cast<time_t>(entry.timestamp))
    {
        const uint32_t maxAgeMs = static_cast<uint32_t>(kRetentionMs + 1U);
        const time_t ageSeconds = now - static_cast<time_t>(entry.timestamp);
        const uint32_t ageMs = ageSeconds > static_cast<time_t>(maxAgeMs / 1000U)
                                   ? maxAgeMs
                                   : static_cast<uint32_t>(ageSeconds) * 1000U;
        entry.uptimeMs = nowMs - ageMs;
    }
    else
    {
        entry.uptimeMs = nowMs;
    }
    return sequence > 0;
}

uint32_t SerialLog::findLatestPersistentSequence() const
{
    uint32_t latestSequence = 0;
    for (uint8_t slot = 0; slot < kMaxEntries; ++slot)
    {
        uint32_t sequence = 0;
        Entry entry;
        if (readPersistentSlot(slot, sequence, entry) && sequence > latestSequence)
        {
            latestSequence = sequence;
        }
    }
    return latestSequence;
}

void SerialLog::restorePersistentEntries(uint32_t latestSequence)
{
    oldestEntry_ = 0;
    entryCount_ = 0;
    if (latestSequence == 0)
    {
        return;
    }

    const uint32_t firstSequence = latestSequence >= kMaxEntries ? latestSequence - kMaxEntries + 1 : 1;
    for (uint32_t expected = firstSequence; expected <= latestSequence; ++expected)
    {
        uint32_t sequence = 0;
        Entry entry;
        const uint8_t slot = static_cast<uint8_t>(expected % kMaxEntries);
        if (readPersistentSlot(slot, sequence, entry) && sequence == expected)
        {
            appendEntryToMemory(entry);
        }
    }
    removeExpiredEntries(millis());
}

void SerialLog::removeExpiredEntries(uint32_t nowMs)
{
    while (entryCount_ > 0)
    {
        const Entry &entry = entries_[oldestEntry_];
        if (static_cast<uint32_t>(nowMs - entry.uptimeMs) <= kRetentionMs)
        {
            break;
        }
        oldestEntry_ = (oldestEntry_ + 1) % kMaxEntries;
        --entryCount_;
    }
}

void SerialLog::writeRecentJson(Print &output) const
{
    Entry snapshot;
    size_t firstIndex;
    size_t count;
    noInterrupts();
    firstIndex = oldestEntry_;
    count = entryCount_;
    interrupts();

    const uint32_t nowMs = millis();
    const time_t now = time(nullptr);
    output.print("{\"retentionMinutes\":60,\"maxEntries\":");
    output.print(kMaxEntries);
    output.print(",\"logs\":[");

    bool first = true;
    for (size_t i = 0; i < count; ++i)
    {
        noInterrupts();
        snapshot = entries_[(firstIndex + i) % kMaxEntries];
        interrupts();

        if (static_cast<uint32_t>(nowMs - snapshot.uptimeMs) > kRetentionMs)
        {
            continue;
        }
        if (!first)
        {
            output.print(',');
        }
        output.print("{\"uptimeMs\":");
        output.print(snapshot.uptimeMs);
        output.print(",\"timestamp\":");
        if (snapshot.timestamp > 0)
        {
            output.print(snapshot.timestamp);
        }
        else
        {
            output.print("null");
        }
        output.print(",\"message\":\"");

        for (const char *character = snapshot.message; *character; ++character)
        {
            const uint8_t byte = static_cast<uint8_t>(*character);
            if (*character == '"' || *character == '\\')
            {
                output.print('\\');
                output.print(*character);
            }
            else if (byte < 0x20)
            {
                output.print(' ');
            }
            else
            {
                output.print(*character);
            }
        }
        output.print("\"}");
        first = false;
    }

    output.print("],\"clockSet\":");
    output.print(now >= 1704067200 ? "true" : "false");
    output.print("}");
}
