#include "SerialLog.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>

SerialLog DeviceSerial;

SerialLog::SerialLog()
    : pendingLength_(0),
      pendingUptimeMs_(0),
      pendingTimestamp_(0),
      oldestEntry_(0),
      entryCount_(0)
{
}

void SerialLog::begin(unsigned long baudRate)
{
    Serial.begin(baudRate);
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
    noInterrupts();
    if (pendingLength_ == 0)
    {
        interrupts();
        return;
    }

    pendingMessage_[pendingLength_] = '\0';
    removeExpiredEntries(millis());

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

    entries_[writeIndex].uptimeMs = pendingUptimeMs_;
    entries_[writeIndex].timestamp = pendingTimestamp_;
    memcpy(entries_[writeIndex].message, pendingMessage_, pendingLength_ + 1);
    pendingLength_ = 0;
    interrupts();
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
