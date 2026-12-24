#ifndef ADS1115_BATTERY_MONITOR_H
#define ADS1115_BATTERY_MONITOR_H

#include <Adafruit_ADS1X15.h>
#include <Wire.h>
#include "HardwareConfig.h"

class VoltageMonitor
{
public:
    VoltageMonitor();

    void begin(TwoWire &wire = Wire);
    bool isReady(uint8_t adsIndex) const;
    float readAdcInputVoltage(uint8_t adsIndex, uint8_t channel);
    float readBatteryVoltage(uint8_t adsIndex, uint8_t channel);

private:
    Adafruit_ADS1115 ads_[kAdsCount];
    bool initialized_[kAdsCount];
};

#endif
