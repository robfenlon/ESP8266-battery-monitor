#include "RelayController.h"

RelayController::RelayController()
    : wire_(&Wire),
      initialized_(false),
      outputState_(kRelayActiveLow ? 0xFFFF : 0x0000),
      chargingBatteryIndex_(0),
      lastSwitchTimestamp_(0),
      chargerEnabled_(false),
      chargerCooldownActive_(false),
      chargerCooldownStartMs_(0)
{
}

void RelayController::update()
{
    if (chargerCooldownActive_ && millis() - chargerCooldownStartMs_ >= kChargerCooldownMs)
    {
        chargerCooldownActive_ = false;
    }
}

bool RelayController::begin(TwoWire &wire)
{
    wire_ = &wire;

    // Load the inactive levels before enabling the MCP pins as outputs.
    outputState_ = kRelayActiveLow ? 0xFFFF : 0x0000;
    if (!writeRegister(kOLATA, static_cast<uint8_t>(outputState_ & 0xFF)) ||
        !writeRegister(kOLATB, static_cast<uint8_t>(outputState_ >> 8)) ||
        !writeRegister(kIODIRA, 0x00) ||
        !writeRegister(kIODIRB, 0x00))
    {
        Serial.println("MCP23017 initialization failed");
        return false;
    }

    initialized_ = true;
    Serial.println("MCP23017 ready");
    return true;
}

bool RelayController::writeRegister(uint8_t reg, uint8_t value)
{
    wire_->beginTransmission(kMcpAddress);
    wire_->write(reg);
    wire_->write(value);
    return wire_->endTransmission() == 0;
}

bool RelayController::writeOutputs()
{
    return writeRegister(kOLATA, static_cast<uint8_t>(outputState_ & 0xFF)) &&
           writeRegister(kOLATB, static_cast<uint8_t>(outputState_ >> 8));
}

bool RelayController::setAllOff()
{
    if (!initialized_)
    {
        return false;
    }

    outputState_ = kRelayActiveLow ? 0xFFFF : 0x0000;
    chargerEnabled_ = false;
    chargingBatteryIndex_ = 0;
    lastSwitchTimestamp_ = millis();
    return writeOutputs();
}

bool RelayController::setRelay(uint8_t channel, bool enabled)
{
    if (!initialized_ || channel >= kMcpRelayCount)
    {
        return false;
    }

    const uint16_t mask = static_cast<uint16_t>(1u << channel);
    const bool outputHigh = enabled ? !kRelayActiveLow : kRelayActiveLow;
    outputState_ = outputHigh ? (outputState_ | mask) : (outputState_ & ~mask);
    if (channel == kChargerRelayChannel)
    {
        chargerEnabled_ = enabled;
    }
    return writeOutputs();
}

bool RelayController::selectChargingBatteryIndex(uint8_t batteryIndex)
{
    if (!initialized_ || batteryIndex > kBatteryCount)
    {
        return false;
    }

    update();
    const bool startCooldown = !chargerCooldownActive_ && (chargerEnabled_ || chargingBatteryIndex_ != 0);

    if (!setChargerEnabled(false))
    {
        return false;
    }

    if (startCooldown)
    {
        chargerCooldownActive_ = true;
        chargerCooldownStartMs_ = millis();
    }

    for (uint8_t i = 0; i < kBatteryCount; ++i)
    {
        if (!setRelay(kBatteryRelayChannel[i], false))
        {
            setAllOff();
            return false;
        }
    }

    delay(kRelayBreakBeforeMakeMs);
    if (batteryIndex > 0 && !setRelay(kBatteryRelayChannel[batteryIndex - 1], true))
    {
        setAllOff();
        return false;
    }

    chargingBatteryIndex_ = batteryIndex;
    lastSwitchTimestamp_ = millis();
    return true;
}

bool RelayController::setChargerEnabled(bool enabled)
{
    update();
    if (enabled && (chargingBatteryIndex_ == 0 || chargerCooldownActive_))
    {
        return false;
    }
    return setRelay(kChargerRelayChannel, enabled);
}

bool RelayController::isReady() const
{
    return initialized_;
}

uint8_t RelayController::chargingBatteryIndex() const
{
    return chargingBatteryIndex_;
}

uint32_t RelayController::lastSwitchTimestamp() const
{
    return lastSwitchTimestamp_;
}

bool RelayController::chargerEnabled() const
{
    return chargerEnabled_;
}

bool RelayController::isChargerCoolingDown() const
{
    return chargerCooldownRemainingMs() > 0;
}

uint32_t RelayController::chargerCooldownRemainingMs() const
{
    if (!chargerCooldownActive_)
    {
        return 0;
    }

    const uint32_t elapsed = millis() - chargerCooldownStartMs_;
    return elapsed >= kChargerCooldownMs ? 0 : kChargerCooldownMs - elapsed;
}
