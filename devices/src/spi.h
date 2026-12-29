// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kinds.h"

namespace devices {

// A chip on SPI. It takes a bit when its clock rises, and shows the next one when
// the clock falls. The bits come as whole bytes from the SPI hardware of a program,
// or as levels of wires from a program that moves each pin by itself.
class SpiDevice : public Device {
public:
  explicit SpiDevice(DeviceType::Spi pins) : pins_(pins) {}

  bool isSelected() const override { return selected_; }
  std::uint8_t exchange(const World &w, std::uint8_t byte) override {
    std::uint8_t answer = 0;
    for (int bit = 7; bit >= 0; --bit) {
      answer = static_cast<std::uint8_t>(answer << 1 | (out_.value_or(true) ? 1 : 0));
      rise(w, (byte >> bit & 1) != 0);
      fall(w);
    }
    return answer;
  }

  Line line(std::uint32_t pin) const override { return pin != pins_.out || !shown_ ? Line::Released : *shown_ ? Line::High : Line::Low; }
  Nanoseconds next() const override { return due_; }
  void proceed(const World &) override { shown_ = out_, due_ = kNever; }
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    if (pin == pins_.select && high == selected_) {
      selected_ = !high;
      if (selected_) select(w);
      else out_.reset(), release(w);
    } else if (pin == pins_.in) {
      data_ = high;
    } else if (pin == pins_.clock && high != clock_) {
      clock_ = high;
      if (!selected_) return;
      high ? rise(w, data_) : fall(w);
    }
    if (out_ != shown_) due_ = w.now + 100;
  }

protected:
  virtual void select(const World &) = 0;
  virtual void release(const World &) {}
  virtual void rise(const World &, bool in) = 0;
  virtual void fall(const World &) = 0;
  std::optional<bool> out_; // the bit that it shows, if it does

private:
  DeviceType::Spi pins_;
  bool selected_ = false, clock_ = false, data_ = false;
  std::optional<bool> shown_; // on the wire, a moment later
  Nanoseconds due_ = kNever;
};

// One that understands whole bytes: what it answers to a byte comes with the next one.
class SpiBytes : public SpiDevice {
public:
  using SpiDevice::SpiDevice;
  std::uint8_t exchange(const World &w, std::uint8_t byte) override {
    if (bits_ != 0) return SpiDevice::exchange(w, byte);
    const std::uint8_t answer = answer_;
    answer_ = take(w, byte);
    out_ = (answer_ & 0x80) != 0;
    return answer;
  }

protected:
  virtual void begin(const World &) = 0; // it is selected
  virtual std::uint8_t take(const World &, std::uint8_t byte) = 0;

private:
  void select(const World &w) override {
    bits_ = 0, answer_ = 0xFF, out_ = true;
    begin(w);
  }
  void rise(const World &w, bool in) override {
    byte_ = static_cast<std::uint8_t>(byte_ << 1 | (in ? 1 : 0));
    if (++bits_ == 8) bits_ = 0, answer_ = take(w, byte_);
  }
  void fall(const World &) override { out_ = (answer_ >> (7 - bits_) & 1) != 0; }
  int bits_ = 0;
  std::uint8_t byte_ = 0, answer_ = 0xFF;
};

} // namespace devices
