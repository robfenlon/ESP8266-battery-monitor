#pragma once

#include <Arduino.h>
#include "HardwareConfig.h"
#include "VoltageMonitor.h"

class Battery
{
public:
    Battery(const char *defaultName, VoltageMonitor &voltageMonitor,
            uint8_t adsIndex, uint8_t adsChannel, uint8_t relayChannel);

    bool updateReading();

    const String &name() const;
    void setName(const String &name);
    uint8_t adsIndex() const;
    uint8_t adsChannel() const;
    uint8_t relayChannel() const;
    bool hasValidReading() const;
    float voltage() const;
    uint32_t lastReadingTimestamp() const;
    uint8_t historyCount() const;
    float historyAt(uint8_t oldestFirstIndex) const;

private:
    VoltageMonitor &voltageMonitor_;
    String name_;
    uint8_t adsIndex_;
    uint8_t adsChannel_;
    uint8_t relayChannel_;
    float voltage_;
    bool readingValid_;
    uint32_t lastReadingTimestamp_;
    float history_[kBatteryHistorySamples];
    uint8_t historyNext_;
    uint8_t historyCount_;
};
