// SPDX-License-Identifier: GPL-3.0-or-later
// The 555, the transformer, the JFET and the frequency response in the window.
#include "bode_dialog.h"
#include "examples.h"
#include "simulation.h"
#include "ui_window.h"

#include <QComboBox>
#include <QDoubleSpinBox>

#include <algorithm>
#include <cmath>
#include <string>

namespace {

using namespace test_ui;
using Problem = app::Simulation::Problem;

void open(Window &w, const char *name) {
  for (const Example &example : examples())
    if (std::string(example.name) == name) {
      w.window.openExample(example);
      QApplication::processEvents();
      w.window.simulation().setRunning(false);
      return;
    }
  FAIL("no example " << name);
}

io::ItemId part(Window &w, const char *type) {
  const auto &all = w.window.editor().document().components;
  const auto found = std::find_if(all.begin(), all.end(), [type](const auto &entry) { return entry.second.type == type; });
  REQUIRE(found != all.end());
  return found->first;
}

BodeDialog &response(Window &w) {
  w.trigger("Frequency response...");
  auto *dialog = w.window.findChild<BodeDialog *>();
  REQUIRE(dialog);
  return *dialog;
}

void picture(QWidget &widget, const char *name) {
  if (const QString folder = qEnvironmentVariable("SCREENSHOTS"); !folder.isEmpty()) widget.grab().save(folder + "/" + name + ".png");
}

} // namespace

TEST_CASE("the LED of the 555 example blinks", "[round2-ui]") {
  Window w;
  open(w, "A 555 that blinks an LED");
  Simulation &sim = w.window.simulation();
  CHECK(sim.problem() == Problem::None);
  const io::ItemId led = part(w, "lightdiode");
  int changes = 0;
  bool lit = false;
  for (int i = 0; i < 400; ++i) {
    sim.advance(0.02);
    const bool now = sim.load(led) > 0.1;
    changes += now != lit;
    lit = now;
  }
  CHECK(sim.problem() == Problem::None);
  CHECK(changes >= 4);
  w.screenshot("timer");
}

TEST_CASE("the frequency response window shows the corner of the low-pass example", "[round2-ui]") {
  Window w;
  open(w, "Low-pass filter");
  BodeDialog &dialog = response(w);
  const auto &gains = dialog.gains();
  REQUIRE(gains.size() == dialog.frequencies().size());
  REQUIRE(!gains.empty());
  CHECK(std::abs(gains.front()) > 0.99);
  const auto corner = std::find_if(gains.begin(), gains.end(), [](const auto &gain) { return std::abs(gain) < std::sqrt(0.5); });
  REQUIRE(corner != gains.end());
  const double hertz = dialog.frequencies()[static_cast<std::size_t>(corner - gains.begin())];
  CHECK(hertz > 1550); // 1 / (2 pi 1k 100n) = 1592 Hz
  CHECK(hertz < 1700);
  picture(dialog, "bode");
}

TEST_CASE("the transformer and JFET examples work", "[round2-ui]") {
  {
    Window w;
    open(w, "Mains adapter with a transformer");
    Simulation &sim = w.window.simulation();
    for (int i = 0; i < 300; ++i) sim.advance(0.02);
    CHECK(sim.problem() == Problem::None);
    w.screenshot("adapter");
  }
  {
    Window w;
    open(w, "JFET amplifier");
    CHECK(w.window.simulation().problem() == Problem::None);
    BodeDialog &dialog = response(w);
    REQUIRE(!dialog.gains().empty());
    const auto at = std::lower_bound(dialog.frequencies().begin(), dialog.frequencies().end(), 1000.0) - dialog.frequencies().begin();
    CHECK(std::abs(dialog.gains()[static_cast<std::size_t>(at)]) > 7);
    CHECK(std::abs(dialog.gains()[static_cast<std::size_t>(at)]) < 11);
    w.screenshot("jfet");
  }
}

TEST_CASE("the SCR example stays on after Fire, and opening Power stops it", "[round2-ui]") {
  Window w;
  open(w, "An SCR that stays on");
  Simulation &sim = w.window.simulation();
  const auto named = [&w](const char *label) {
    const auto &all = w.window.editor().document().components;
    const auto found = std::find_if(all.begin(), all.end(), [label](const auto &entry) { return entry.second.label == label; });
    REQUIRE(found != all.end());
    return found->first;
  };
  const io::ItemId lamp = named("Lamp");
  sim.toggle(named("Power"));
  const auto run = [&sim] {
    for (int i = 0; i < 20; ++i) sim.advance(0.02);
  };
  run();
  CHECK(sim.load(lamp) < 0.01);
  sim.pressButton(named("Fire"));
  run();
  sim.releaseButton(named("Fire"));
  run();
  CHECK(sim.problem() == Problem::None);
  CHECK(sim.load(lamp) > 0.3);
  w.screenshot("scr");
  sim.toggle(named("Power"));
  run();
  sim.toggle(named("Power"));
  run();
  CHECK(sim.load(lamp) < 0.01);
}

TEST_CASE("the dimmer and the unijunction examples run", "[round2-ui]") {
  for (const char *name : {"Lamp dimmer with a triac", "Unijunction oscillator"}) {
    CAPTURE(name);
    Window w;
    open(w, name);
    Simulation &sim = w.window.simulation();
    for (int i = 0; i < 100; ++i) sim.advance(0.002);
    CHECK(sim.problem() == Problem::None);
    w.screenshot(name[0] == 'L' ? "dimmer" : "ujt");
  }
}

TEST_CASE("the frequency response of the crystal example shows its sharp peak", "[round2-ui]") {
  Window w;
  open(w, "A quartz crystal");
  BodeDialog &dialog = response(w);
  auto *from = dialog.findChildren<QDoubleSpinBox *>().at(0), *to = dialog.findChildren<QDoubleSpinBox *>().at(1);
  from->setValue(999'000);
  to->setValue(1'003'000);
  QApplication::processEvents();
  const auto &gains = dialog.gains();
  REQUIRE(!gains.empty());
  CHECK(dialog.frequencies().back() < 1'003'100); // narrower than a decade
  double most = 0, least = 1;
  for (const auto &gain : gains) most = std::max(most, std::abs(gain)), least = std::min(least, std::abs(gain));
  CHECK(most > 0.25); // 50 of 150 ohm at the series resonance
  CHECK(least < 0.01);
  picture(dialog, "crystal");
}
