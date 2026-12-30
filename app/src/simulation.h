// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "analog/solver.h"
#include "core/simulator.h"
#include "curve_log.h"
#include "io/boards.h"
#include "io/bridge.h"
#include "io/circuit.h"
#include "io/power.h"
#include "signal_log.h"
#include "symbols.h"

#include <QElapsedTimer>
#include <QColor>
#include <QObject>
#include <QTimer>

#include <array>
#include <deque>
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
  // The document with the switches and programs as they are now, for saving.
  io::Document withSwitchPositions(io::Document doc) const;
  const core::Registry &registry() const { return registry_; }

  bool running() const { return timer_.isActive(); }
  core::Tick time() const { return simulator_ ? simulator_->now() : 0; }
  double clockFrequency() const { return clockFrequency_; }

  // Analog circuits have a time of their own, in seconds. It can run slower
  // than the clock on the wall, so that fast circuits can be watched.
  bool hasAnalogParts() const { return !circuit_.analogParts.empty(); }
  bool changesWithTime() const { return analog_.changesWithTime(); }
  double analogTime() const { return analog_.time(); }
  const io::PowerMeter &power() const { return meter_; }
  // The analog parts with their switches and sliders, and what the frequency
  // response can be asked for: voltage sources, and parts with two pins.
  const std::vector<analog::Part> &analogCircuit() const { return analog_.parts(); }
  std::vector<io::ItemId> responseSources() const;
  std::vector<io::ItemId> responseOutputs() const;
  std::vector<std::complex<double>> response(io::ItemId source, io::ItemId output, std::span<const double> hertz) const; // see analog::Simulator
  double analogSpeed() const; // analog seconds for each second
  bool analogSpeedAutomatic() const { return !chosenSpeed_; }

  // Current values; empty for items that are not part of the simulation.
  std::optional<core::Logic> wireValue(io::ItemId wire) const;
  std::optional<core::Logic> junctionValue(io::ItemId junction) const;
  std::optional<core::Logic> pinValue(io::ItemId component, std::uint32_t pin) const;
  // Number of the net a wire belongs to.
  std::optional<std::uint32_t> wireNet(io::ItemId wire) const;
  bool isAnalogNet(std::uint32_t net) const { return net >= circuit_.digitalNets; }
  // Number of the net at a pin; empty for a pin without a wire.
  std::optional<std::uint32_t> pinNet(io::ItemId component, std::uint32_t pin) const;
  // Analog results. The voltage of a wire is empty if it is digital or not
  // determined; the texts are empty then.
  std::optional<double> wireVoltage(io::ItemId wire) const;
  std::string reading(io::ItemId component) const; // of a meter
  QString details(io::ItemId component) const;     // voltage, current and power

  // How much an LED or another part that can break has to stand; 1 is the most.
  // The average since the last frame, so that fast changes do not flicker.
  double load(io::ItemId component) const;
  // Whether a sensor for programs has its supply; empty for all other parts.
  std::optional<bool> hasPower(io::ItemId component) const { return boards_.hasPower(component); }
  std::optional<devices::Picture> picture(io::ItemId component) const { return boards_.picture(component, analog_.time()); } // of a display with power
  const net::Widget *widget(io::ItemId component) const { return boards_.wireless().widget(component); } // of the dashboard
  // The network of the boards, and the browser of the user in it.
  const net::Network &network() const { return boards_.wireless().network(); }
  void browse(const std::string &address, std::optional<std::string> form = {});
  // The phone of the user, over Bluetooth.
  void phoneConnect(std::uint32_t board);
  void phoneDisconnect();
  void phoneWrite(int value, const std::string &bytes);
  const net::Browser::Page &page() const { return boards_.wireless().page(); }
  // More about how it looks, see SymbolState.
  void describe(io::ItemId component, std::string &chosen, bool &moved, double &turn, std::vector<double> &currents) const;

  // Why analog parts have no solution or would break, or none if all is well.
  enum class Problem { None, MissingGround, ShortCircuit, NoCurrentPath, Unsolvable, Overload, BoardOverload };
  Problem problem() const { return problem_; }
  bool faulty(io::ItemId component) const { return causes_.contains(component); }

  // --- Boards with a program ---
  struct Program {
    std::string text = {}, file = {};             // the file only has its name here, see ProgramFiles
    mcu::Files more = {};                         // its other files
    std::shared_ptr<const mcu::Program> translated = {}; // null if it is empty or has mistakes
    std::vector<mcu::Message> errors = {};   // of the translation
    std::string output = {};                 // sent with Serial, the last part of it
    std::uint64_t sent = 0;             // bytes of all output
    std::deque<mcu::Talk> talks = {};        // the last ones over I2C, SPI and serial ports
    std::uint64_t talked = 0;           // all of them
    double light = 0, lightSum = 0;     // of the LED on the board: 1 is always on
    std::optional<QRgb> color = {};          // of an RGB LED that is on, as bright as can be
    std::array<double, 3> colorSum{};
  };
  const Program *program(io::ItemId board) const; // null for other components
  // The mistake that keeps it from running, or ended it.
  std::optional<mcu::Message> programError(io::ItemId board) const;
  std::vector<mcu::Message> programNotes(io::ItemId board) const;
  // Another version of the program. It starts at once, the circuit goes on.
  void setProgramText(io::ItemId board, const std::string &text, const mcu::Files &more = {});
  void sendToProgram(io::ItemId board, const std::string &text); // for Serial.read()

  // What a part keeps without power, see io::Component::memory.
  std::vector<std::uint8_t> memory(io::ItemId component) const { return boards_.memory(component); }
  void erase(io::ItemId component);

  // Where a switch, button or pulser stands; empty for other components.
  std::optional<core::Logic> inputPosition(io::ItemId component) const;
  // The number chosen on a key pad, or the percent of each slider; empty for other components.
  std::vector<unsigned> numbers(io::ItemId component) const;
  std::optional<unsigned> number(io::ItemId component) const; // the first of them

  // Wires that keep changing, if the circuit does not settle.
  bool unstable() const { return !unstableNets_.empty(); }
  bool wireUnstable(io::ItemId wire) const;

  // True when outputs that always drive are wired together: a beginner's
  // mistake that gives X as soon as they differ.
  bool outputsJoined() const { return outputsJoined_; }

  // Records these nets from now on. A changed circuit starts a new record.
  void record(const std::set<std::uint32_t> &nets);
  const SignalLog &log() const { return log_; }

  // Records these from now on. Wires and parts that have no such value give gaps.
  void setProbes(const std::vector<Probe> &probes);
  const CurveLog &curves() const { return curves_; }
  bool hasVoltageCurve(io::ItemId component) const;

  // Runs for this much time on the user's clock. Called by the timer.
  void advance(double seconds);

public slots:
  void setRunning(bool on);
  void step(); // pauses, then goes to the next change of any wire
  void reset();
  // Hertz of a clock component with the default period.
  void setClockFrequency(double hertz);
  void setAnalogSpeed(std::optional<double> speed); // empty: fits the slowest wave of the circuit

  void toggle(io::ItemId component);        // switches only, also analog ones
  void pressButton(io::ItemId component);   // buttons and pulsers only
  void releaseButton(io::ItemId component);
  // Of a key pad with a contact for each key, counted from 1. It stays down until releaseButton().
  bool hasKeys(io::ItemId component) const { return hasSetting(component, analog::Setting::Keys); }
  void pressKey(io::ItemId component, unsigned key);
  void chooseNumber(io::ItemId component, unsigned number, std::size_t slider = 0); // key pads and sliders only
  void choose(io::ItemId component, const Choice &choice); // what a click on its symbol means
  void nextNumber(io::ItemId component);

signals:
  void valuesChanged();
  void runningChanged(bool running);
  void stabilityChanged(bool unstable);
  void outputsJoinedChanged(bool joined);
  void problemChanged(app::Simulation::Problem problem);

private:
  void setInput(io::ItemId component, core::Logic value);
  void takePrograms(const io::Document &doc);
  void takeMemories(const io::Document &doc);
  void translate(Program &program, const std::string &type, const std::string &text, const mcu::Files &more);
  void takeOutput();
  void clearOutput();
  // Both engines depend on each other, or on a program.
  bool together() const { return !bridge_.nets().empty() || !boards_.empty(); }
  // Tells the analog engine if something about its parts changed.
  void updateAnalog();
  void applySpeed();
  void checkProblem();
  void restartLoads();
  void takeLoads(double seconds);
  void showLoads();
  void turnMotors(double seconds); // on the wall
  void raiseButtons(bool analog);  // those that were let go
  void takeProbeValues();
  void advanceDigital(double seconds);
  void advanceAnalog(double seconds);
  double ticksPerSecond() const; // of the wall, for the digital engine
  void advanceTogether(double seconds); // both, when they are wired together
  const analog::Part *analogPart(io::ItemId component) const;
  bool hasSetting(io::ItemId component, analog::Setting setting) const;
  void afterRun();
  void checkOutputs();
  void checkStability();
  void setUnstable(std::set<std::uint32_t> nets);
  bool hasType(io::ItemId component, const char *type) const;
  bool isButton(io::ItemId component) const { return hasType(component, "button") || hasType(component, "pulser") || hasSetting(component, analog::Setting::Button); }

  core::Registry registry_;
  io::Circuit circuit_;
  io::Bridge bridge_;
  io::Boards boards_;
  io::PowerMeter meter_;
  std::map<io::ItemId, Program> programs_;
  std::map<io::ItemId, io::Component> memoryOrigins_; // also of parts that are gone, for an undo
  std::map<io::ItemId, io::Component> programOrigins_; // from the document, to see when it changes
  std::vector<io::ItemId> analogItems_; // of the parts in analog_, which end with those of the bridge
  std::optional<core::Simulator> simulator_;
  SignalLog log_;
  analog::Simulator analog_; // its parts have the switches and sliders as they stand
  double analogTarget_ = 0;  // time that should be reached by now
  std::optional<double> chosenSpeed_;
  CurveLog curves_;
  std::vector<double> probeValues_;
  Problem problem_ = Problem::None;
  std::set<io::ItemId> causes_;
  std::vector<double> loads_, loadSums_; // of each analog part
  double loadTime_ = 0;                  // in the sums
  std::vector<std::vector<double>> currents_, currentSums_; // the same for the pins, of parts with several lights
  std::map<io::ItemId, double> turns_;   // degrees, of motors
  std::set<io::ItemId> overloaded_;      // since the last change
  std::map<io::ItemId, core::Logic> positions_; // of switches and buttons, also analog switches
  std::map<io::ItemId, unsigned> keys_;         // that are held, see analog::Setting::Keys
  std::map<std::pair<io::ItemId, std::size_t>, unsigned> numbers_; // of key pads and of each slider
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
