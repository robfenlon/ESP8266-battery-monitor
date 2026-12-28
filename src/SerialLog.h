#pragma once

#include <Arduino.h>

class SerialLog : public Print
{
public:
    static constexpr uint32_t kRetentionMs = 60UL * 60UL * 1000UL;
    static constexpr size_t kMaxEntries = 128;
    static constexpr size_t kMaxMessageLength = 128;

    SerialLog();
    void begin(unsigned long baudRate);
    size_t write(uint8_t value) override;
    size_t write(const uint8_t *buffer, size_t size) override;
    void printf(const char *format, ...);
    void writeRecentJson(Print &output) const;

private:
    struct Entry
    {
        uint32_t uptimeMs;
        uint32_t timestamp;
        char message[kMaxMessageLength];
    };

    Entry entries_[kMaxEntries];
    char pendingMessage_[kMaxMessageLength];
    size_t pendingLength_;
    uint32_t pendingUptimeMs_;
    uint32_t pendingTimestamp_;
    size_t oldestEntry_;
    size_t entryCount_;

    void commitPendingMessage();
    void removeExpiredEntries(uint32_t nowMs);
};

extern SerialLog DeviceSerial;
