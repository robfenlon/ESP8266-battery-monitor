#ifndef MCP23017_RELAY_CONTROLLER_H
#define MCP23017_RELAY_CONTROLLER_H

#include <Arduino.h>
#include <Wire.h>
#include "HardwareConfig.h"

class Battery;

class RelayController
{
public:
    RelayController();

    bool begin(TwoWire &wire = Wire);
    // Performs all delayed relay changes. Call regularly from loop().
    void update(const Battery *batteries);
    // Opens the current battery path now; update() closes the new one after a short break.
    bool selectChargingBatteryIndex(uint8_t batteryIndex);
    bool isReady() const;
    uint8_t chargingBatteryIndex() const;
    uint32_t lastSwitchTimestamp() const;
    bool chargerEnabled() const;
    bool isChargerCoolingDown() const;
    uint32_t chargerCooldownRemainingMs() const;
    bool autoMode() const;
    // update() then selects a battery, if none is selected.
    void setAutoMode(bool enabled);
    uint32_t rotationElapsedMs() const;
    // Continues a 12-hour period that a reboot interrupted.
    void restoreRotationElapsed(uint32_t elapsedMs);
    uint32_t nextRotationRemainingMs() const;
    bool setChargerSuspended(bool suspended);
    bool chargerOverrideOff() const;
    bool setChargerOverrideOff(bool overrideOff);
    static bool isBatteryEligibleForAuto(const Battery &battery);

private:
    static constexpr uint8_t kIODIRA = 0x00;
    static constexpr uint8_t kIODIRB = 0x01;
    static constexpr uint8_t kOLATA = 0x14;
    static constexpr uint8_t kOLATB = 0x15;

    TwoWire *wire_;
    bool initialized_;
    uint16_t outputState_;
    uint8_t chargingBatteryIndex_;
    uint32_t lastSwitchTimestamp_;
    bool chargerEnabled_;
    bool chargerCooldownActive_;
    uint32_t chargerCooldownStartMs_;
    bool autoMode_;
    uint32_t lastRotationMs_;
    uint32_t lastConnectedMs_;
    bool chargerSuspended_;
    bool chargerOverrideOff_;
    bool batteryRelayPending_;
    uint32_t batteryRelaysOpenedMs_;

    bool writeRegister(uint8_t reg, uint8_t value);
    bool writeOutputs(uint16_t state);
    bool setRelays(uint16_t channelMask, bool enabled);
    bool shouldCharge() const;
    void startCooldown();
    void updateAutoMode(const Battery *batteries);
    uint8_t nextConnectedBatteryIndex(const Battery *batteries) const;
};

#endif
