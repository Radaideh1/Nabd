// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "board_panel.h"
#include "examples.h"
#include "ui_window.h"

#include <QPlainTextEdit>

#include <cmath>
#include <stdexcept>

// The real window with an example, for tests that move time themselves.
namespace test_ui {

struct Lab : Window {
  Simulation &sim = window.simulation();

  Lab() { sim.setRunning(false); } // the tests move time themselves
  void open(const char *name) {
    for (const Example &example : examples())
      if (std::string(example.name) == name) {
        window.openExample(example);
        QApplication::processEvents();
        sim.setRunning(false);
        return;
      }
    FAIL("no example " << name);
  }
  ItemId find(const std::string &type, const std::string &label = "") {
    for (const auto &[id, c] : doc().components)
      if (c.type == type && c.label == label) return id;
    throw std::runtime_error("no " + type);
  }
  // Of the circuit. The window makes it slower if a computer is not fast enough
  // for it, so there can be more frames than in this time on the wall.
  void run(double seconds) {
    const double end = sim.analogTime() + seconds - 1e-3;
    for (int frames = 0; sim.analogTime() < end; ++frames) {
      REQUIRE(frames < seconds * 50 * 100 + 10);
      sim.advance(0.02);
    }
  }
  QString monitor() { return window.board().findChild<QPlainTextEdit *>("serial")->toPlainText(); }
  QString talks() { return window.board().findChild<QPlainTextEdit *>("talks")->toPlainText(); }
  std::string chosen(ItemId id) {
    std::string text;
    bool moved = false;
    double turn = 0;
    std::vector<double> currents;
    sim.describe(id, text, moved, turn, currents);
    return text;
  }
};

} // namespace test_ui
