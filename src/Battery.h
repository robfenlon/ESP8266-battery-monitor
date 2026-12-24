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

private:
    VoltageMonitor &voltageMonitor_;
    String name_;
    uint8_t adsIndex_;
    uint8_t adsChannel_;
    uint8_t relayChannel_;
    float voltage_;
    bool readingValid_;
    uint32_t lastReadingTimestamp_;
};
