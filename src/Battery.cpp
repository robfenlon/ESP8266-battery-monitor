#include "Battery.h"

#include <math.h>

Battery::Battery(const char *defaultName, VoltageMonitor &voltageMonitor,
                                 uint8_t adsIndex, uint8_t adsChannel, uint8_t relayChannel)
    : voltageMonitor_(voltageMonitor),
      name_(defaultName),
      adsIndex_(adsIndex),
      adsChannel_(adsChannel),
      relayChannel_(relayChannel),
      voltage_(NAN),
      readingValid_(false),
      lastReadingTimestamp_(0),
      historyNext_(0),
      historyCount_(0)
{
}

bool Battery::updateReading()
{
    const float reading = voltageMonitor_.readBatteryVoltage(adsIndex_, adsChannel_);
    if (isnan(reading) || isinf(reading) || reading < 0.0f)
    {
        readingValid_ = false;
        voltage_ = NAN;
        return false;
    }

    voltage_ = reading;
    readingValid_ = true;
    lastReadingTimestamp_ = millis();
    history_[historyNext_] = reading;
    historyNext_ = (historyNext_ + 1) % kBatteryHistorySamples;
    if (historyCount_ < kBatteryHistorySamples)
    {
        ++historyCount_;
    }
    return true;
}

const String &Battery::name() const
{
    return name_;
}

void Battery::setName(const String &name)
{
    if (!name.isEmpty())
    {
        name_ = name;
    }
}

uint8_t Battery::adsIndex() const
{
    return adsIndex_;
}

uint8_t Battery::adsChannel() const
{
    return adsChannel_;
}

uint8_t Battery::relayChannel() const
{
    return relayChannel_;
}

bool Battery::hasValidReading() const
{
    return readingValid_;
}

float Battery::voltage() const
{
    return voltage_;
}

uint32_t Battery::lastReadingTimestamp() const
{
    return lastReadingTimestamp_;
}

uint8_t Battery::historyCount() const
{
    return historyCount_;
}

float Battery::historyAt(uint8_t oldestFirstIndex) const
{
    if (oldestFirstIndex >= historyCount_)
    {
        return NAN;
    }

    const uint8_t oldestIndex = (historyNext_ + kBatteryHistorySamples - historyCount_) % kBatteryHistorySamples;
    return history_[(oldestIndex + oldestFirstIndex) % kBatteryHistorySamples];
}
