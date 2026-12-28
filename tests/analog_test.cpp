// SPDX-License-Identifier: GPL-3.0-or-later
// The analog engine against circuits that can be worked out by hand.
#include "analog/solver.h"
#include "analog/value_text.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <set>
#include <stdexcept>
#include <string>

using namespace analog;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using Kind = Fault::Kind;

namespace {

constexpr std::uint32_t kOpen = Part::kOpen;

// Net 0 is ground in most of these circuits.
struct Bench {
  std::vector<Part> parts;
  std::uint32_t nets = 0;
  Solution result;

  std::size_t add(const char *type, std::vector<std::uint32_t> pins, std::vector<double> values = {}, double setting = 0) {
    for (const std::uint32_t net : pins)
      if (net != kOpen) nets = std::max(nets, net + 1);
    parts.push_back({findPartType(type), std::move(values), setting, std::move(pins)});
    return parts.size() - 1;
  }
  Bench &run() {
    result = solve(parts, nets);
    return *this;
  }
  double volts(std::uint32_t net) const { return result.voltages.at(net).value_or(std::numeric_limits<double>::quiet_NaN()); }
  double amps(std::size_t part, std::size_t pin = 0) const {
    const auto &currents = result.parts.at(part).currents;
    return currents.empty() ? std::numeric_limits<double>::quiet_NaN() : currents.at(pin);
  }
  double reading(std::size_t part) const {
    return parts.at(part).type->reading(parts.at(part), result.parts.at(part)).value_or(std::numeric_limits<double>::quiet_NaN());
  }
  bool onlyFault(Kind kind, std::vector<std::size_t> causes) const { return result.faults == std::vector<Fault>{{kind, std::move(causes)}}; }
};

// Kirchhoff's laws and the balance of power, with nothing taken from the solver
// but its results.
void checkLaws(const Bench &b) {
  std::vector<double> sum(b.nets), size(b.nets);
  double power = 0, turnover = 0;
  for (std::size_t p = 0; p < b.parts.size(); ++p) {
    const PartResult &r = b.result.parts[p];
    if (b.parts[p].type->id == "ground") {
      for (std::size_t i = 0; i < b.nets; ++i)
        if (i == b.parts[p].nets[0]) size[i] = std::numeric_limits<double>::infinity(); // takes what is left
      continue;
    }
    REQUIRE_FALSE(r.currents.empty());
    double own = 0;
    for (std::size_t pin = 0; pin < r.currents.size(); ++pin) {
      const std::uint32_t net = b.parts[p].nets[pin];
      own += r.currents[pin];
      if (net == kOpen) continue;
      REQUIRE(r.voltages[pin] == b.result.voltages[net]);
      sum[net] += r.currents[pin];
      size[net] += std::abs(r.currents[pin]);
    }
    REQUIRE_THAT(own, WithinAbs(0, 1e-9 * (std::abs(r.currents[0]) + 1e-6))); // what goes in comes out
    power += *r.power();
    turnover += std::abs(*r.power());
  }
  for (std::size_t net = 0; net < b.nets; ++net)
    if (std::isfinite(size[net])) REQUIRE_THAT(sum[net], WithinAbs(0, 1e-8 * size[net] + 1e-15));
  REQUIRE_THAT(power, WithinAbs(0, 1e-8 * turnover + 1e-15));
}

} // namespace

TEST_CASE("a voltage divider") {
  Bench b;
  const auto battery = b.add("battery", {1, 0}, {9, 0});
  const auto upper = b.add("resistor", {1, 2}, {1000}), lower = b.add("resistor", {2, 0}, {2000});
  const auto meter = b.add("voltmeter", {2, 0});
  b.add("ground", {0});
  b.run();
  CHECK(b.result.faults.empty());
  CHECK_THAT(b.volts(1), WithinRel(9.0));
  CHECK_THAT(b.volts(2), WithinRel(6.0, 1e-12));
  CHECK(b.volts(0) == 0);
  CHECK_THAT(b.reading(meter), WithinRel(6.0, 1e-12)); // the meter takes no current
  CHECK_THAT(b.amps(upper), WithinRel(0.003, 1e-12));
  CHECK_THAT(b.amps(lower), WithinRel(0.003, 1e-12));
  CHECK_THAT(b.amps(battery), WithinRel(-0.003, 1e-12)); // out of plus
  CHECK_THAT(*b.result.parts[battery].power(), WithinRel(-0.027, 1e-12));
  CHECK_THAT(*b.result.parts[lower].power(), WithinRel(0.018, 1e-12));
  checkLaws(b);
}

TEST_CASE("resistors in series and in parallel") {
  Bench b;
  b.add("ground", {0});
  b.add("vsource", {1, 0}, {12});
  const auto meter = b.add("ammeter", {1, 2});
  b.add("resistor", {2, 3}, {100});
  b.add("resistor", {3, 0}, {300});
  b.add("resistor", {0, 3}, {600}); // turned round: 300 || 600 = 200
  b.run();
  CHECK_THAT(b.reading(meter), WithinRel(0.04, 1e-12));
  CHECK_THAT(b.volts(3), WithinRel(8.0, 1e-12));
  checkLaws(b);
}

TEST_CASE("two sources: superposition") {
  // 10 V over 1k and 5 V over 2k feed 3k: V = (10/1k + 5/2k) / (1/1k + 1/2k + 1/3k)
  Bench b;
  b.add("ground", {0});
  b.add("vsource", {1, 0}, {10});
  b.add("vsource", {3, 0}, {5});
  b.add("resistor", {1, 2}, {1000});
  b.add("resistor", {3, 2}, {2000});
  b.add("resistor", {2, 0}, {3000});
  b.run();
  CHECK_THAT(b.volts(2), WithinRel(0.0125 / (11.0 / 6000), 1e-12));
  checkLaws(b);
}

TEST_CASE("a bridge is balanced when both sides divide alike") {
  for (const double last : {4000.0, 1000.0}) {
    Bench b;
    b.add("ground", {0});
    b.add("battery", {1, 0}, {9, 0});
    b.add("resistor", {1, 2}, {1000});
    b.add("resistor", {2, 0}, {2000});
    b.add("resistor", {1, 3}, {2000});
    b.add("resistor", {3, 0}, {last});
    const auto meter = b.add("voltmeter", {2, 3});
    b.run();
    CHECK_THAT(b.reading(meter), WithinAbs(6 - 9 * last / (2000 + last), 1e-12));
    checkLaws(b);
  }
}

TEST_CASE("a current source drives its current out of the first pin") {
  Bench b;
  b.add("ground", {0});
  b.add("isource", {1, 0}, {0.002});
  const auto r = b.add("resistor", {1, 0}, {1500});
  b.run();
  CHECK_THAT(b.volts(1), WithinRel(3.0, 1e-12));
  CHECK_THAT(b.amps(r), WithinRel(0.002, 1e-12));
  checkLaws(b);
}

TEST_CASE("the internal resistance of a battery") {
  Bench b;
  b.add("ground", {0});
  const auto battery = b.add("battery", {1, 0}, {1.5, 0.5});
  b.add("resistor", {1, 0}, {2.5});
  b.run();
  CHECK_THAT(b.volts(1), WithinRel(1.25, 1e-12));
  CHECK_THAT(b.amps(battery), WithinRel(-0.5, 1e-12));
  checkLaws(b);
  // It limits the current of a short circuit, so this one is no fault.
  b.parts.back() = {findPartType("contact"), {}, 1, {1, 0}};
  b.run();
  CHECK(b.result.faults.empty());
  CHECK_THAT(b.amps(battery), WithinRel(-3.0, 1e-12));
}

TEST_CASE("a potentiometer divides at its wiper") {
  for (const double setting : {0.0, 0.05, 0.5, 1.0}) {
    CAPTURE(setting);
    Bench b;
    b.add("ground", {0});
    b.add("vsource", {1, 0}, {10});
    b.add("potentiometer", {0, 1, 2}, {10'000}, setting);
    const auto meter = b.add("voltmeter", {2, 0});
    b.run();
    CHECK(b.result.faults.empty());
    CHECK_THAT(b.reading(meter), WithinAbs(10 * setting, 1e-11));
  }
  // As a variable resistor, with one end open.
  Bench b;
  b.add("ground", {0});
  b.add("vsource", {1, 0}, {10});
  const auto r = b.add("potentiometer", {1, kOpen, 0}, {1000}, 0.25);
  b.run();
  CHECK_THAT(b.amps(r), WithinRel(0.04, 1e-12));
  CHECK(b.result.parts[r].voltages[1] == 0.0); // the open end follows the wiper
}

TEST_CASE("switches connect and separate") {
  Bench b;
  b.add("ground", {0});
  b.add("battery", {1, 0}, {9, 0});
  const auto first = b.add("contact", {1, 2}), second = b.add("contact", {1, 2});
  const auto meter = b.add("ammeter", {2, 3});
  b.add("resistor", {3, 0}, {900});
  for (int n = 0; n < 4; ++n) {
    CAPTURE(n);
    b.parts[first].setting = n & 1;
    b.parts[second].setting = n >> 1;
    b.run();
    CHECK(b.result.faults.empty()); // also with both closed side by side
    CHECK_THAT(b.reading(meter), WithinAbs(n ? 0.01 : 0, 1e-14));
  }
}

TEST_CASE("faults name their cause and never give a number") {
  SECTION("no ground") {
    Bench b;
    b.add("resistor", {1, 0}, {1000});
    const auto battery = b.add("battery", {1, 0}, {9, 0});
    b.run();
    CHECK(b.onlyFault(Kind::MissingGround, {battery}));
    CHECK_FALSE(b.result.voltages[0]);
    CHECK_FALSE(b.result.voltages[1]);
    CHECK(b.result.parts[battery].currents.empty());
  }
  SECTION("an unfinished drawing is no fault") {
    Bench b;
    b.add("battery", {1, kOpen}, {9, 0});
    b.add("resistor", {1, 2}, {1000});
    b.add("isource", {2, kOpen}, {0.01});
    b.add("voltmeter", {2, kOpen});
    b.add("battery", {kOpen, kOpen}, {9, 0});
    b.run();
    CHECK(b.result.faults.empty());
    CHECK_FALSE(b.result.voltages[1]);
  }
  SECTION("battery with both ends together") {
    Bench b;
    b.add("ground", {0});
    const auto battery = b.add("battery", {0, 0}, {9, 0});
    b.run();
    CHECK(b.onlyFault(Kind::ShortCircuit, {battery}));
    CHECK(b.result.parts[battery].currents.empty());
  }
  SECTION("a closed switch or an ammeter across a battery") {
    for (const char *type : {"contact", "ammeter"}) {
      CAPTURE(type);
      Bench b;
      b.add("ground", {0});
      const auto battery = b.add("battery", {1, 0}, {9, 0});
      const auto other = b.add(type, {1, 0}, {}, 1);
      b.add("resistor", {1, 0}, {1000});
      b.run();
      REQUIRE(b.result.faults.size() == 1);
      CHECK(b.result.faults[0].kind == Kind::ShortCircuit);
      CHECK(b.result.faults[0].parts.front() == battery);
      if (type == std::string("ammeter")) CHECK(b.result.faults[0].parts.back() == other);
      CHECK(b.result.parts[battery].currents.empty());
    }
  }
  SECTION("only the loop is named") {
    Bench b;
    b.add("ground", {0});
    const auto one = b.add("vsource", {1, 0}, {5});
    const auto side = b.add("vsource", {4, 1}, {5});
    const auto two = b.add("vsource", {2, 1}, {5});
    const auto three = b.add("vsource", {2, 0}, {9});
    b.add("resistor", {4, 0}, {100});
    b.run();
    CHECK(b.onlyFault(Kind::ShortCircuit, {one, two, three}));
    (void)side;
  }
  SECTION("a current source without a way back") {
    Bench b;
    b.add("ground", {0});
    const auto source = b.add("isource", {1, 0}, {0.01});
    const auto contact = b.add("contact", {1, 2});
    b.add("resistor", {2, 0}, {100});
    b.run();
    CHECK(b.onlyFault(Kind::NoCurrentPath, {source}));
    CHECK_FALSE(b.result.voltages[1]);
    CHECK(b.result.voltages[2] == 0.0);
    b.parts[contact].setting = 1;
    b.run();
    CHECK(b.result.faults.empty());
    CHECK_THAT(b.volts(1), WithinRel(1.0, 1e-12));
  }
  SECTION("a fault leaves other circuits alone") {
    Bench b;
    b.add("ground", {0});
    const auto battery = b.add("battery", {1, 0}, {9, 0});
    b.add("ammeter", {1, 0});
    b.add("battery", {2, 0}, {6, 0});
    b.add("resistor", {2, 0}, {1000});
    b.run();
    CHECK(b.result.faults.size() == 1);
    CHECK_FALSE(b.result.voltages[1]);
    CHECK_THAT(b.volts(2), WithinRel(6.0));
    (void)battery;
  }
}

TEST_CASE("parts that do not fit their type are refused") {
  Bench b;
  b.add("resistor", {0, 1}, {});
  CHECK_THROWS_AS(b.run(), std::invalid_argument);
  b.parts[0].values = {std::numeric_limits<double>::quiet_NaN()};
  CHECK_THROWS_AS(b.run(), std::invalid_argument);
  b.parts[0].values = {1};
  b.parts[0].nets = {0, 7};
  CHECK_THROWS_AS(b.run(), std::invalid_argument);
}

TEST_CASE("random circuits obey the laws of Kirchhoff") {
  int solved = 0;
  for (std::uint32_t seed = 0; seed < 400; ++seed) {
    CAPTURE(seed);
    std::mt19937 rng(seed);
    const auto pick = [&rng](std::uint32_t n) { return static_cast<std::uint32_t>(rng() % n); };
    const auto between = [&](double low, double high) { return low + (high - low) * static_cast<double>(rng()) / 4294967296.0; };
    Bench b;
    const std::uint32_t nets = 3 + pick(12);
    b.add("ground", {0});
    for (std::uint32_t n = 1; n < nets; ++n) b.add("resistor", {n, pick(n)}, {std::pow(10, between(0, 6))}); // all connected
    for (std::uint32_t i = 0; i < 2 * nets; ++i) {
      const std::uint32_t x = pick(nets), y = pick(nets);
      switch (pick(6)) {
      case 0: b.add("battery", {x, y}, {between(1, 12), between(0.1, 5)}); break;
      case 1: b.add("isource", {x, y}, {between(-0.1, 0.1)}); break;
      case 2: if (i < 6) b.add("vsource", {x, y}, {between(-12, 12)}); break;
      case 3: b.add("potentiometer", {x, y, pick(nets)}, {std::pow(10, between(1, 6))}, between(0.1, 0.9)); break;
      default: b.add("resistor", {x, y}, {std::pow(10, between(0, 6))}); break;
      }
    }
    b.run();
    if (!b.result.faults.empty()) { // a loop of sources by chance
      CHECK(std::all_of(b.result.faults.begin(), b.result.faults.end(), [](const Fault &f) { return f.kind == Kind::ShortCircuit; }));
      continue;
    }
    ++solved;
    checkLaws(b);

    // The order of the parts makes no difference.
    Bench other = b;
    std::shuffle(other.parts.begin(), other.parts.end(), rng);
    other.run();
    double largest = 0;
    for (std::uint32_t n = 0; n < nets; ++n) largest = std::max(largest, std::abs(b.volts(n)));
    for (std::uint32_t n = 0; n < nets; ++n) REQUIRE_THAT(other.volts(n), WithinAbs(b.volts(n), 1e-8 * largest + 1e-12));
  }
  CHECK(solved > 250);
}

TEST_CASE("values that are far apart stay exact") {
  Bench b;
  b.add("ground", {0});
  b.add("vsource", {1, 0}, {1});
  b.add("resistor", {1, 2}, {1e9});
  b.add("resistor", {2, 0}, {1e-3});
  b.add("resistor", {1, 3}, {1e-3});
  b.add("resistor", {3, 0}, {1e9});
  b.run();
  CHECK(b.result.faults.empty());
  CHECK_THAT(b.volts(2), WithinRel(1e-12, 1e-6));
  CHECK_THAT(b.volts(3), WithinRel(1.0, 1e-9));
}

TEST_CASE("a long ladder of resistors") {
  // Each step sees 2R || 2R = R, so every node has half the voltage of the last.
  Bench b;
  constexpr std::uint32_t kSteps = 30;
  b.add("ground", {0});
  b.add("vsource", {1, 0}, {1024});
  for (std::uint32_t n = 1; n < kSteps; ++n) {
    b.add("resistor", {n, n + 1}, {1000});
    b.add("resistor", {n + 1, 0}, {n + 1 == kSteps ? 1000.0 : 2000.0});
  }
  b.run();
  for (std::uint32_t n = 1; n <= kSteps; ++n) CHECK_THAT(b.volts(n), WithinRel(1024 * std::pow(0.5, n - 1), 1e-9));
}

TEST_CASE("part types are complete") {
  std::set<std::string_view> ids;
  for (const PartType &type : partTypes()) {
    CAPTURE(type.id);
    CHECK(ids.insert(type.id).second);
    CHECK(findPartType(type.id) == &type);
    CHECK(type.build);
    for (const Parameter &p : type.parameters) {
      CHECK(p.low <= p.standard);
      CHECK(p.standard <= p.high);
    }
    for (std::size_t i = 0; i < type.sliders(); ++i) {
      const Quantity &q = type.quantityOf(i);
      CHECK(q.low < q.high);
      CHECK((!q.powers || q.low > 0));
      CHECK(q.start <= 100);
    }
    CHECK((type.setting == Setting::Slider || (type.quantity.unit[0] == 0 && type.more.empty())));
  }
  CHECK(findPartType("and") == nullptr);
}

TEST_CASE("values are read as people write them") {
  const auto ohms = [](const char *text) { return parseValue(text, "Ω").value_or(-1); };
  CHECK(ohms("10k") == 10e3);
  CHECK(ohms("10 kΩ") == 10e3);
  CHECK(ohms("4.7K") == 4700);
  CHECK(ohms("4,7k") == 4700);
  CHECK(ohms("4k7") == 4700);
  CHECK(ohms("4k7Ω") == 4700);
  CHECK(ohms("4R7") == 4.7);
  CHECK(ohms("2M2") == 2.2e6);
  CHECK(ohms("1meg") == 1e6);
  CHECK(ohms("1M") == 1e6);
  CHECK(ohms("1m") == 1e-3);
  CHECK(ohms("330") == 330);
  CHECK(ohms("330 ohm") == 330);
  CHECK(ohms("1e3") == 1000);
  CHECK(parseValue("12V", "V") == 12.0);
  CHECK(parseValue("-3.3 V", "V") == -3.3);
  CHECK(parseValue("+5", "V") == 5.0);
  CHECK(parseValue("20mA", "A") == 0.02);
  CHECK(parseValue("4.7u", "F") == 4.7e-6);
  CHECK(parseValue("4.7 µF", "F") == 4.7e-6);
  CHECK(parseValue("100nF", "F") == 100e-9);
  for (const char *text : {"", " ", "k", "abc", "10V", "10kk", "1.2.3", "1 2", "4k7k", "4.7k7", "nan", "inf", "1e999", "--1", "1e3k", "10k#"}) {
    CAPTURE(text);
    CHECK_FALSE(parseValue(text, "Ω"));
  }
}

TEST_CASE("values are written so that they can be read again") {
  CHECK(formatValue(10e3, "Ω") == "10 kΩ");
  CHECK(formatValue(4700, "Ω") == "4.7 kΩ");
  CHECK(formatValue(0, "V") == "0 V");
  CHECK(formatValue(-3.3, "V") == "-3.3 V");
  CHECK(formatValue(0.02, "A") == "20 mA");
  CHECK(formatValue(1e6, "Ω") == "1 MΩ");
  CHECK(formatValue(4.7e-6, "F") == "4.7 µF");
  CHECK(formatValue(2.2e-3, "F") == "2200 µF");
  CHECK(formatValue(0.5e-3, "F") == "500 µF");
  CHECK(formatValue(1, "F") == "1 F");
  CHECK(formatValue(999.9999999, "Ω") == "1 kΩ");
  CHECK(formatReading(6, "V") == "6.000 V");
  CHECK(formatReading(0.00225, "A") == "2.250 mA");
  CHECK(formatReading(-12.3456, "V") == "-12.35 V");
  CHECK(formatReading(999.96, "V") == "1.000 kV");
  CHECK(formatReading(3e-15, "V") == "0.000 V");
  std::mt19937 rng(1);
  for (int i = 0; i < 2000; ++i) {
    // Up to six digits, as people type them.
    const double value = parseValue(std::to_string(1 + rng() % 999999) + "e" + std::to_string(static_cast<int>(rng() % 15) - 9), "").value();
    CAPTURE(value);
    CHECK(parseValue(formatValue(value, "Ω"), "Ω") == value);
  }
}
