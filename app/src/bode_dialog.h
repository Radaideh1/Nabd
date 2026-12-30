// SPDX-License-Identifier: GPL-3.0-or-later
// The frequency response (Bode plot): gain and phase over the frequency.
#pragma once

#include "analog/part_type.h"
#include "io/document.h"

#include <QDialog>

#include <complex>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QLabel;

namespace app {

class BodePlot;
class Editor;
class Simulation;

class BodeDialog : public QDialog {
  Q_OBJECT

public:
  BodeDialog(const Editor &editor, const Simulation &simulation, QWidget *parent = nullptr);
  // Takes over the parts of the circuit, and calculates again if one changed.
  void refresh();

  const std::vector<double> &frequencies() const { return hertz_; }
  const std::vector<std::complex<double>> &gains() const { return gains_; } // empty if there is no answer

private:
  void calculate();

  const Editor &editor_;
  const Simulation &simulation_;
  QComboBox *source_, *output_;
  QDoubleSpinBox *from_, *to_;
  BodePlot *plot_;
  QLabel *summary_;
  std::vector<analog::Part> seen_; // of the circuit that was calculated
  std::vector<double> hertz_;
  std::vector<std::complex<double>> gains_;
};

} // namespace app
