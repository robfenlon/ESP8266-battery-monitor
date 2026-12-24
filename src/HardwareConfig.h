#pragma once

#include <Arduino.h>

#if defined(ESP8266)
// WEMOS D1 R1 silk: D14/SDA/D4 is GPIO4; D15/SCL/D3 is GPIO5.
constexpr uint8_t kI2cSdaPin = 4;
constexpr uint8_t kI2cSclPin = 5;
#else
constexpr uint8_t kI2cSdaPin = 21;
constexpr uint8_t kI2cSclPin = 22;
#endif

// Battery order 1-7 maps to the user's verified ADS1115 address/channel wiring.
constexpr uint8_t kBatteryCount = 7;
constexpr uint8_t kAdsCount = 2;
constexpr uint8_t kAdsAddresses[kAdsCount] = {0x48, 0x49};
constexpr uint8_t kBatteryAdsIndex[kBatteryCount] = {1, 1, 1, 0, 0, 0, 0};
constexpr uint8_t kBatteryAdsChannel[kBatteryCount] = {0, 1, 2, 3, 2, 0, 1};

// Wire relays sequentially: GPA0-3 = batteries 1-4, GPA4-6 = batteries 5-7,
// and GPA7 = charger supply.
constexpr uint8_t kBatteryRelayChannel[kBatteryCount] = {0, 1, 2, 3, 4, 5, 6};
constexpr uint8_t kChargerRelayChannel = 7;
constexpr uint8_t kMcpAddress = 0x20;
constexpr bool kRelayActiveLow = true;
constexpr uint32_t kRelayBreakBeforeMakeMs = 250;
constexpr uint32_t kChargerCooldownMs = 30000UL;
constexpr uint32_t kChargeRotationIntervalMs = 12UL * 60UL * 60UL * 1000UL;
constexpr float kAutoRotateMinVoltage = 6.0f;
// Automatic mode leaves a battery that has been disconnected for this long.
constexpr uint32_t kAutoDisconnectDelayMs = 30000UL;

// Calibration measured in the BMS Arduino Test project.
constexpr float kAdcLowVoltage = 1.515f;
constexpr float kAdcHighVoltage = 2.273f;
constexpr float kAdcZeroOffset = 0.006f;
constexpr float kBatteryLowVoltage = 10.0f;
constexpr float kBatteryHighVoltage = 15.0f;

// Per-channel scale corrections from the 5.00 V reference test (5.00 / measured).
constexpr float kBatteryCalibration[kAdsCount][4] = {
	{0.972763f, 0.978474f, 0.978474f, 0.986193f}, // ADS 0x48, CH0-CH3
	{0.980392f, 0.963391f, 0.970874f, 0.980392f}  // ADS 0x49, CH0-CH3
};
