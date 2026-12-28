// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/simulator.h"
#include "io/circuit.h"
#include "signal_log.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <optional>
#include <set>

namespace app {

// Runs the circuit of a document in short slices on a timer, so that the
// window always stays responsive.
class Simulation : public QObject {
  Q_OBJECT

public:
  explicit Simulation(QObject *parent = nullptr);

  // Takes over a changed document. The simulation goes on undisturbed when
  // only the drawing changed; new connections start it again from time 0.
  void setDocument(const io::Document &doc);

  // Forgets the circuit and all switch positions, before another project.
  void clear();
  // The document with the switches as they stand now, for saving.
  io::Document withSwitchPositions(io::Document doc) const;
  const core::Registry &registry() const { return registry_; }

  bool running() const { return timer_.isActive(); }
  core::Tick time() const { return simulator_ ? simulator_->now() : 0; }
  double clockFrequency() const { return clockFrequency_; }

  // Current values; empty for items that are not part of the simulation.
  std::optional<core::Logic> wireValue(io::ItemId wire) const;
  std::optional<core::Logic> junctionValue(io::ItemId junction) const;
  std::optional<core::Logic> pinValue(io::ItemId component, std::uint32_t pin) const;
  // Number of the net a wire belongs to.
  std::optional<std::uint32_t> wireNet(io::ItemId wire) const;
  // Number of the net at a pin; empty for a pin without a wire.
  std::optional<std::uint32_t> pinNet(io::ItemId component, std::uint32_t pin) const;
  // Where a switch, button or pulser stands; empty for other components.
  std::optional<core::Logic> inputPosition(io::ItemId component) const;
  // The number chosen on a key pad; empty for other components.
  std::optional<unsigned> number(io::ItemId component) const;

  // Wires that keep changing, if the circuit does not settle.
  bool unstable() const { return !unstableNets_.empty(); }
  bool wireUnstable(io::ItemId wire) const;

  // True when outputs that always drive are wired together: a beginner's
  // mistake that gives X as soon as they differ.
  bool outputsJoined() const { return outputsJoined_; }

  // Records these nets from now on. A changed circuit starts a new record.
  void record(const std::set<std::uint32_t> &nets);
  const SignalLog &log() const { return log_; }

  // Runs for this much time on the user's clock. Called by the timer.
  void advance(double seconds);

public slots:
  void setRunning(bool on);
  void step(); // pauses, then goes to the next change of any wire
  void reset();
  // Hertz of a clock component with the default period.
  void setClockFrequency(double hertz);

  void toggle(io::ItemId component);        // switches only
  void pressButton(io::ItemId component);   // buttons and pulsers only
  void releaseButton(io::ItemId component);
  void chooseNumber(io::ItemId component, unsigned number); // key pads only

signals:
  void valuesChanged();
  void runningChanged(bool running);
  void stabilityChanged(bool unstable);
  void outputsJoinedChanged(bool joined);

private:
  void setInput(io::ItemId component, core::Logic value);
  void afterRun();
  void checkOutputs();
  void checkStability();
  void setUnstable(std::set<std::uint32_t> nets);
  bool hasType(io::ItemId component, const char *type) const;
  bool isButton(io::ItemId component) const { return hasType(component, "button") || hasType(component, "pulser"); }

  core::Registry registry_;
  io::Circuit circuit_;
  std::optional<core::Simulator> simulator_;
  SignalLog log_;
  std::map<io::ItemId, core::Logic> positions_; // of switches and buttons
  std::map<io::ItemId, unsigned> numbers_;      // of key pads
  std::set<io::ItemId> released_; // buttons that go up after the next run

  QTimer timer_;
  QElapsedTimer sinceTick_;
  double clockFrequency_ = 1;
  double fraction_ = 0; // of a tick, left over from the last slice

  bool outputsJoined_ = false;
  std::set<std::uint32_t> unstableNets_;
  core::Tick nextCheck_ = 0; // unsettled ticks before the next stability check
};

} // namespace app
