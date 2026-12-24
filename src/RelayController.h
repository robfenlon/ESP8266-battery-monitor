#ifndef MCP23017_RELAY_CONTROLLER_H
#define MCP23017_RELAY_CONTROLLER_H

#include <Arduino.h>
#include <Wire.h>
#include "HardwareConfig.h"

class RelayController
{
public:
    RelayController();

    bool begin(TwoWire &wire = Wire);
    void update();
    bool setAllOff();
    bool selectChargingBatteryIndex(uint8_t batteryIndex);
    bool setChargerEnabled(bool enabled);
    bool isReady() const;
    uint8_t chargingBatteryIndex() const;
    uint32_t lastSwitchTimestamp() const;
    bool chargerEnabled() const;
    bool isChargerCoolingDown() const;
    uint32_t chargerCooldownRemainingMs() const;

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

    bool writeRegister(uint8_t reg, uint8_t value);
    bool writeOutputs();
    bool setRelay(uint8_t channel, bool enabled);
};

#endif
