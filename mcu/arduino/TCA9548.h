// SPDX-License-Identifier: GPL-3.0-or-later
// A TCA9548A switches the bus between eight ways, so that equal sensors can have the
// same address.
#include <Wire.h>

class TCA9548 {
public:
  TCA9548(uint8_t address, TwoWire *wire = &Wire) : address_(address) { wire_ = wire; }
  bool begin(uint8_t mask = 0) {
    wire_->begin();
    if (!isConnected()) return false;
    return setChannelMask(mask);
  }
  bool isConnected() { return isConnected(address_); }
  bool isConnected(uint8_t address) {
    wire_->beginTransmission(address);
    return wire_->endTransmission() == 0;
  }
  bool isConnected(uint8_t address, uint8_t channel) { return selectChannel(channel) && isConnected(address); }
  uint8_t channelCount() { return 8; }
  bool enableChannel(uint8_t channel) { return channel < 8 && setChannelMask(mask_ | 1 << channel); }
  bool disableChannel(uint8_t channel) { return channel < 8 && setChannelMask(mask_ & ~(1 << channel)); }
  bool selectChannel(uint8_t channel) { return channel < 8 && setChannelMask(1 << channel); }
  bool disableAllChannels() { return setChannelMask(0); }
  bool isEnabled(uint8_t channel) { return channel < 8 && (mask_ >> channel & 1); }
  bool setChannelMask(uint8_t mask) {
    mask_ = mask;
    wire_->beginTransmission(address_);
    wire_->write(mask);
    return wire_->endTransmission() == 0;
  }
  uint8_t getChannelMask() { return mask_; }

private:
  TwoWire *wire_;
  uint8_t address_, mask_ = 0;
};
