#include "VoltageMonitor.h"
#include "SerialLog.h"

#include <Arduino.h>
#include <math.h>

VoltageMonitor::VoltageMonitor()
    : initialized_{false, false}
{
}

void VoltageMonitor::begin(TwoWire &wire)
{
    for (uint8_t i = 0; i < kAdsCount; ++i)
    {
        initialized_[i] = ads_[i].begin(kAdsAddresses[i], &wire);
        if (!initialized_[i])
        {
            DeviceSerial.printf("Failed to find ADS1115 at 0x%02X\n", kAdsAddresses[i]);
            continue;
        }

        ads_[i].setGain(GAIN_ONE);
    ads_[i].setDataRate(RATE_ADS1115_128SPS);
        DeviceSerial.printf("ADS1115 ready at 0x%02X\n", kAdsAddresses[i]);
    }
}

bool VoltageMonitor::isReady(uint8_t adsIndex) const
{
    return adsIndex < kAdsCount && initialized_[adsIndex];
}

float VoltageMonitor::readBatteryVoltage(uint8_t adsIndex, uint8_t channel)
{
    const float adcVoltage = readAdcInputVoltage(adsIndex, channel);
    if (isnan(adcVoltage))
    {
        return NAN;
    }

    if (adcVoltage <= kAdcZeroOffset)
    {
        return 0.0f;
    }

    const float adcSpan = kAdcHighVoltage - kAdcLowVoltage;
    const float batterySpan = kBatteryHighVoltage - kBatteryLowVoltage;
    const float uncorrectedBatteryVoltage = kBatteryLowVoltage +
                                            ((adcVoltage - kAdcLowVoltage) * batterySpan / adcSpan);
    return uncorrectedBatteryVoltage * kBatteryCalibration[adsIndex][channel];
}

float VoltageMonitor::readAdcInputVoltage(uint8_t adsIndex, uint8_t channel)
{
    if (!isReady(adsIndex) || channel > 3)
    {
        return NAN;
    }

    const int16_t adcValue = ads_[adsIndex].readADC_SingleEnded(channel);
    return ads_[adsIndex].computeVolts(adcValue);
}
