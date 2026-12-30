// SPDX-License-Identifier: GPL-3.0-or-later
// The examples with batteries, and the power report, in the real window.
#include "examples.h"
#include "power_dialog.h"
#include "simulation.h"
#include "ui_window.h"

#include <QPlainTextEdit>

#include <string>

namespace {

using namespace test_ui;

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

} // namespace

TEST_CASE("the power report tells how long the battery of the example lasts", "[power]") {
  Window w;
  open(w, "A node that sleeps on its battery");
  Simulation &sim = w.window.simulation();
  for (int i = 0; i < 300; ++i) sim.advance(0.02);
  const auto batteries = sim.power().batteries();
  REQUIRE(batteries.size() == 1);
  CHECK(batteries[0].amperes > 0.001);
  CHECK(batteries[0].amperes < 0.06);
  CHECK(batteries[0].hoursLeft > 10);
  w.trigger("Power report...");
  auto *dialog = w.window.findChild<PowerDialog *>();
  REQUIRE(dialog);
  CHECK(dialog->findChild<QPlainTextEdit *>()->toPlainText().contains("from full"));
  w.screenshot("power-node");
  if (const QString folder = qEnvironmentVariable("SCREENSHOTS"); !folder.isEmpty()) dialog->grab().save(folder + "/power-report.png");
}

TEST_CASE("the solar cell of the example charges its battery", "[power]") {
  Window w;
  open(w, "Charging a battery with a solar cell");
  Simulation &sim = w.window.simulation();
  for (int i = 0; i < 100; ++i) sim.advance(0.02);
  const auto batteries = sim.power().batteries();
  REQUIRE(batteries.size() == 1);
  CHECK(batteries[0].amperes < -0.05);
  CHECK(batteries[0].charge > 20);
  w.screenshot("power-solar");
}
