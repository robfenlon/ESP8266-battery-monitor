#include "RelayController.h"
#include "SerialLog.h"
#include "Battery.h"

namespace
{
constexpr uint16_t relayMask(uint8_t channel)
{
    return static_cast<uint16_t>(1u << channel);
}

uint16_t allBatteryRelaysMask()
{
    uint16_t mask = 0;
    for (uint8_t channel : kBatteryRelayChannel)
    {
        mask |= relayMask(channel);
    }
    return mask;
}
}

RelayController::RelayController()
    : wire_(&Wire),
      initialized_(false),
      outputState_(kRelayActiveLow ? 0xFFFF : 0x0000),
      chargingBatteryIndex_(0),
      lastSwitchTimestamp_(0),
      chargerEnabled_(false),
      chargerCooldownActive_(false),
      chargerCooldownStartMs_(0),
      autoMode_(false),
      lastRotationMs_(0),
      lastConnectedMs_(0),
      chargerSuspended_(false),
      chargerOverrideOff_(false),
      batteryRelayPending_(false),
      batteryRelaysOpenedMs_(0)
{
}

bool RelayController::isBatteryEligibleForAuto(const Battery &battery)
{
    return battery.hasValidReading() && battery.voltage() >= kAutoRotateMinVoltage;
}

void RelayController::update(const Battery *batteries)
{
    if (chargerCooldownActive_ && millis() - chargerCooldownStartMs_ >= kChargerCooldownMs)
    {
        chargerCooldownActive_ = false;
    }

    if (!initialized_)
    {
        return;
    }

    // A failed relay write leaves the state unchanged, so it is retried on the next call.
    if (batteryRelayPending_ && millis() - batteryRelaysOpenedMs_ >= kRelayBreakBeforeMakeMs)
    {
        batteryRelayPending_ = !setRelays(relayMask(kBatteryRelayChannel[chargingBatteryIndex_ - 1]), true);
    }

    if (shouldCharge() != chargerEnabled_)
    {
        setRelays(relayMask(kChargerRelayChannel), shouldCharge());
    }

    if (autoMode_)
    {
        updateAutoMode(batteries);
    }
}

void RelayController::updateAutoMode(const Battery *batteries)
{
    const bool batterySelected = chargingBatteryIndex_ > 0;
    if (batterySelected && isBatteryEligibleForAuto(batteries[chargingBatteryIndex_ - 1]))
    {
        lastConnectedMs_ = millis();
    }

    const bool rotationDue = rotationElapsedMs() >= kChargeRotationIntervalMs;
    const bool disconnected = millis() - lastConnectedMs_ >= kAutoDisconnectDelayMs;
    if (batterySelected && !rotationDue && !disconnected)
    {
        return;
    }

    const uint8_t nextIndex = nextConnectedBatteryIndex(batteries);
    if (nextIndex > 0)
    {
        if (selectChargingBatteryIndex(nextIndex))
        {
            DeviceSerial.printf("Auto mode switched to battery %u.\n", nextIndex);
        }
    }
    else if (rotationDue)
    {
        lastRotationMs_ = millis();
        DeviceSerial.println("Auto mode: no other connected battery to switch to.");
    }
}

// Returns the next connected battery after the current one, or 0 if there is no other.
uint8_t RelayController::nextConnectedBatteryIndex(const Battery *batteries) const
{
    for (uint8_t offset = 0; offset < kBatteryCount; ++offset)
    {
        const uint8_t index = (chargingBatteryIndex_ + offset) % kBatteryCount + 1;
        if (index != chargingBatteryIndex_ && isBatteryEligibleForAuto(batteries[index - 1]))
        {
            return index;
        }
    }
    return 0;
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
        DeviceSerial.println("MCP23017 initialization failed");
        return false;
    }

    initialized_ = true;
    // The charger may have been on, or cooling down, just before a reboot.
    startCooldown();
    DeviceSerial.println("MCP23017 ready");
    return true;
}

bool RelayController::writeRegister(uint8_t reg, uint8_t value)
{
    wire_->beginTransmission(kMcpAddress);
    wire_->write(reg);
    wire_->write(value);
    return wire_->endTransmission() == 0;
}

bool RelayController::writeOutputs(uint16_t state)
{
    return writeRegister(kOLATA, static_cast<uint8_t>(state & 0xFF)) &&
           writeRegister(kOLATB, static_cast<uint8_t>(state >> 8));
}

bool RelayController::setRelays(uint16_t channelMask, bool enabled)
{
    if (!initialized_)
    {
        return false;
    }

    const bool outputHigh = enabled ? !kRelayActiveLow : kRelayActiveLow;
    const uint16_t newState = outputHigh ? (outputState_ | channelMask) : (outputState_ & ~channelMask);
    if (!writeOutputs(newState))
    {
        return false;
    }

    outputState_ = newState;
    if (channelMask & relayMask(kChargerRelayChannel))
    {
        chargerEnabled_ = enabled;
    }
    return true;
}

bool RelayController::shouldCharge() const
{
    return chargingBatteryIndex_ > 0 && !batteryRelayPending_ && !isChargerCoolingDown() &&
           !chargerSuspended_ && !chargerOverrideOff_;
}

bool RelayController::selectChargingBatteryIndex(uint8_t batteryIndex)
{
    if (!initialized_ || batteryIndex > kBatteryCount)
    {
        return false;
    }

    // The charger must be off before any battery relay moves.
    if (!setRelays(relayMask(kChargerRelayChannel), false) || !setRelays(allBatteryRelaysMask(), false))
    {
        return false;
    }

    if (chargingBatteryIndex_ != 0 && !isChargerCoolingDown())
    {
        startCooldown();
    }

    chargingBatteryIndex_ = batteryIndex;
    batteryRelayPending_ = batteryIndex > 0;
    batteryRelaysOpenedMs_ = millis();
    lastSwitchTimestamp_ = millis();
    lastRotationMs_ = millis();
    lastConnectedMs_ = millis();
    return true;
}

void RelayController::startCooldown()
{
    chargerCooldownActive_ = true;
    chargerCooldownStartMs_ = millis();
}

bool RelayController::setChargerSuspended(bool suspended)
{
    chargerSuspended_ = suspended;
    if (suspended && initialized_)
    {
        return setRelays(relayMask(kChargerRelayChannel), false);
    }
    return true;
}

bool RelayController::chargerOverrideOff() const
{
    return chargerOverrideOff_;
}

bool RelayController::setChargerOverrideOff(bool overrideOff)
{
    chargerOverrideOff_ = overrideOff;
    if (initialized_)
    {
        return setRelays(relayMask(kChargerRelayChannel), shouldCharge());
    }
    return true;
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

bool RelayController::autoMode() const
{
    return autoMode_;
}

void RelayController::setAutoMode(bool enabled)
{
    autoMode_ = enabled;
    lastRotationMs_ = millis();
    lastConnectedMs_ = millis();
}

uint32_t RelayController::rotationElapsedMs() const
{
    return millis() - lastRotationMs_;
}

void RelayController::restoreRotationElapsed(uint32_t elapsedMs)
{
    lastRotationMs_ = millis() - min(elapsedMs, kChargeRotationIntervalMs);
}

uint32_t RelayController::nextRotationRemainingMs() const
{
    const uint32_t elapsed = rotationElapsedMs();
    return !autoMode_ || elapsed >= kChargeRotationIntervalMs ? 0 : kChargeRotationIntervalMs - elapsed;
}
