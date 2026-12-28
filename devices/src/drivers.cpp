// SPDX-License-Identifier: GPL-3.0-or-later
// Chips between a program and a motor. Here is only their logic: which output is
// connected to what. How well it conducts is a matter of the analog part.
#include "kinds.h"

#include <array>
#include <numbers>

namespace devices {
namespace {

using Line = Device::Line;
constexpr Nanoseconds kDelay = kMicrosecond; // from an input to the outputs

// A chip whose outputs follow its inputs.
class Logic : public Device {
public:
  explicit Logic(std::uint32_t open) : inputs_(open) {}
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    const std::uint32_t bit = 1u << pin, before = inputs_;
    inputs_ = high ? inputs_ | bit : inputs_ & ~bit;
    if (inputs_ != before) wake(w);
  }
  Line line(std::uint32_t pin) const override { return lines_[pin]; }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &) override {
    next_ = kNever;
    lines_.fill(Line::Released);
    decide();
  }

protected:
  void wake(const World &w) { next_ = std::min(next_, w.now + kDelay); }
  bool in(std::uint32_t pin) const { return (inputs_ >> pin & 1) != 0; }
  void set(std::uint32_t pin, bool high) { lines_[pin] = high ? Line::High : Line::Low; }
  virtual void decide() = 0;

private:
  std::uint32_t inputs_;
  Nanoseconds next_ = 0; // at once, when the power comes
  std::array<Line, 16> lines_{};
};

// Pins: 12V, GND, 5V, ENA, IN1, IN2, IN3, IN4, ENB, OUT1 to OUT4. ENA and ENB have
// jumpers that hold them HIGH, until a wire takes their place.
class L298n final : public Logic {
public:
  L298n() : Logic(1u << 3 | 1u << 8) {}
  std::string_view trouble(const World &) const override {
    return !in(3) && !in(8) ? "ENA and ENB are LOW, so all outputs are off" : "";
  }

private:
  void decide() override {
    for (std::uint32_t i = 0; i < 4; ++i)
      if (in(i < 2 ? 3 : 8)) set(9 + i, in(4 + i));
  }
};

// Pins as on the chip: 1 and 9 enable, 2, 7, 10 and 15 are inputs, 3, 6, 11 and 14 outputs.
class L293d final : public Logic {
public:
  L293d() : Logic(0) {}
  std::string_view trouble(const World &w) const override {
    if (w.volts[7].value_or(0) < 4) return "VCC2 has no voltage: it supplies the motors";
    return !in(0) && !in(8) ? "Both enable pins are LOW, so all outputs are off" : "";
  }

private:
  void decide() override {
    constexpr std::uint32_t kInputs[] = {1, 6, 9, 14}, kOutputs[] = {2, 5, 10, 13};
    for (std::uint32_t i = 0; i < 4; ++i)
      if (in(i < 2 ? 0 : 8)) set(kOutputs[i], in(kInputs[i]));
  }
};

// Two inputs for each motor. Both HIGH brakes, both LOW lets it run out.
// Pins: VM, VCC, GND, STBY, PWMA, AIN1, AIN2, PWMB, BIN1, BIN2, AO1, AO2, BO1, BO2.
class Tb6612 final : public Logic {
public:
  Tb6612() : Logic(0) {}
  void sense(const World &w) override {
    const bool works = w.volts[1].value_or(0) >= 2.6;
    if (works != works_) works_ = works, wake(w);
  }
  std::string_view trouble(const World &) const override {
    if (!works_) return "VCC needs 3.3 V: it supplies the logic";
    return !in(3) ? "STBY is LOW, so all outputs are off. Connect it to 3V3" : "";
  }

private:
  void decide() override {
    if (!works_ || !in(3)) return;
    for (std::uint32_t i = 0; i < 2; ++i) {
      const bool pwm = in(4 + 3 * i), one = in(5 + 3 * i), two = in(6 + 3 * i);
      if (!one && !two) continue;
      set(10 + 2 * i, pwm && one && !two);
      set(11 + 2 * i, pwm && two && !one);
    }
  }
  bool works_ = false; // its logic has a supply of its own
};

// Pins: VM, GND, EEP, IN1 to IN4, OUT1 to OUT4. EEP is held HIGH on the module.
class Drv8833 final : public Logic {
public:
  Drv8833() : Logic(1u << 2) {}
  std::string_view trouble(const World &) const override { return !in(2) ? "EEP is LOW, so all outputs are off" : ""; }

private:
  void decide() override {
    if (!in(2)) return;
    for (std::uint32_t i = 0; i < 4; i += 2) {
      const bool one = in(3 + i), two = in(4 + i);
      if (!one && !two) continue;
      set(7 + i, one && !two);
      set(8 + i, two && !one);
    }
  }
};

// A4988 and DRV8825: each HIGH at STEP goes on by one step. They hold the current
// of both coils by switching very fast; here the current is just there. Pins:
// EN, three for the size of the steps, RESET, SLEEP, STEP, DIR; VMOT, GND, 2B, 2A,
// 1A, 1B, VDD or FAULT, GND.
constexpr std::uint32_t kEnable = 0, kSize = 1, kReset = 4, kSleep = 5, kStep = 6, kDirection = 7, kMotor = 8, kB = 10, kA = 12, kLogic = 14;
template <bool Is4988> class Steps final : public Device {
public:
  void setLevel(const World &w, std::uint32_t pin, bool high) override {
    const std::uint32_t bit = 1u << pin;
    const bool changes = in(pin) != high;
    inputs_ = high ? inputs_ | bit : inputs_ & ~bit;
    if (!changes) return;
    if (pin == kStep && high && in(kReset) && in(kSleep)) go(in(kDirection));
    if (pin == kReset && !high) place_ = kHome;
    if (pin != kDirection && !(pin == kStep && !high)) wake(w);
  }
  void sense(const World &w) override {
    const bool logic = !Is4988 || w.volts[kLogic].value_or(0) >= 2.9;
    if (logic != logic_) logic_ = logic, wake(w);
    // What it takes from the supply depends on the coils, so it measures them.
    for (std::size_t i = 0; i < 2; ++i) {
      const std::uint32_t one = i == 0 ? kA : kB + 1, two = i == 0 ? kA + 1 : kB;
      if (std::abs(coils_[i]) < 1e-3 || !w.volts[one] || !w.volts[two]) continue;
      // Not more than the supply has: the rest of the current does not flow.
      const double ohms = std::min(std::abs(*w.volts[one] - *w.volts[two]), w.volts[kMotor].value_or(0)) / std::abs(coils_[i]);
      if (std::abs(ohms - ohms_[i]) > 0.01 * ohms) ohms_[i] = ohms, wake(w);
    }
  }
  Nanoseconds next() const override { return next_; }
  void proceed(const World &w) override {
    next_ = kNever;
    const double angle = place_ * std::numbers::pi / (2 * kWhole), limit = on() ? w.values[0] : 0;
    coils_ = {limit * std::cos(angle), limit * std::sin(angle)};
    const double volts = w.volts[kMotor].value_or(0);
    supply_ = 0;
    for (std::size_t i = 0; i < 2 && volts > 0; ++i) supply_ += coils_[i] * coils_[i] * ohms_[i] / volts;
  }
  Line line(std::uint32_t pin) const override {
    const int coil = pin == kA || pin == kA + 1 ? 0 : pin == kB || pin == kB + 1 ? 1 : -1;
    if (coil < 0 || !on()) return Line::Released;
    // The current flows from 1A to 1B and from 2A to 2B, or back.
    const bool isFirst = pin == kA || pin == kB + 1;
    return isFirst == (coils_[static_cast<std::size_t>(coil)] < 0) ? Line::Low : Line::Released;
  }
  double amperes(std::uint32_t pin) const override {
    if (!on()) return 0;
    if (pin == kMotor) return supply_;
    if (line(pin) == Line::Low) return 0;
    return pin == kA || pin == kA + 1 ? -std::abs(coils_[0]) : pin == kB || pin == kB + 1 ? -std::abs(coils_[1]) : 0;
  }
  std::string_view trouble(const World &) const override {
    if (!logic_) return "VDD needs 3.3 V: it supplies the logic";
    if (!in(kReset) && !in(kSleep)) return "RESET and SLEEP are LOW. Connect both to 3V3";
    if (!in(kReset)) return "RESET is LOW. Connect it to SLEEP beside it";
    if (!in(kSleep)) return "SLEEP is LOW, so all outputs are off";
    return in(kEnable) ? "EN is HIGH, so all outputs are off" : "";
  }

private:
  static constexpr int kWhole = 32, kHome = 16, kRound = 4 * kWhole; // parts of a whole step
  bool in(std::uint32_t pin) const { return (inputs_ >> pin & 1) != 0; }
  bool on() const { return logic_ && in(kReset) && in(kSleep) && !in(kEnable); }
  void wake(const World &w) { next_ = std::min(next_, w.now + kDelay); }
  void go(bool forward) {
    const int size = static_cast<int>(inputs_ >> kSize & 7);
    // How many parts of a whole step for the three pins, the first one is worth 1.
    constexpr int k4988[] = {1, 2, 4, 8, 16, 16, 16, 16}, k8825[] = {1, 2, 4, 8, 16, 32, 32, 32};
    const int length = kWhole / (Is4988 ? k4988 : k8825)[size], start = length == kWhole ? kHome : 0;
    // To the next place that this size of steps knows.
    const int off = ((place_ - start) % length + length) % length;
    place_ += forward ? length - off : off == 0 ? -length : -off;
    place_ = (place_ % kRound + kRound) % kRound;
  }
  std::uint32_t inputs_ = Is4988 ? 1u << kSleep : 0;
  int place_ = kHome;
  bool logic_ = false;
  std::array<double, 2> coils_{}, ohms_{};
  double supply_ = 0;
  Nanoseconds next_ = 0;
};

} // namespace

std::unique_ptr<Device> makeL298n(std::uint64_t) { return std::make_unique<L298n>(); }
std::unique_ptr<Device> makeL293d(std::uint64_t) { return std::make_unique<L293d>(); }
std::unique_ptr<Device> makeTb6612(std::uint64_t) { return std::make_unique<Tb6612>(); }
std::unique_ptr<Device> makeDrv8833(std::uint64_t) { return std::make_unique<Drv8833>(); }
std::unique_ptr<Device> makeA4988(std::uint64_t) { return std::make_unique<Steps<true>>(); }
std::unique_ptr<Device> makeDrv8825(std::uint64_t) { return std::make_unique<Steps<false>>(); }

} // namespace devices
