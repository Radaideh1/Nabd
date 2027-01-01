// SPDX-License-Identifier: GPL-3.0-or-later
// How much of its time the real window needs while circuits run, and how long it
// does not answer the mouse. Every example in turn, then large circuits.
//   window_bench [seconds for each] [part of a name] [seconds the circuit has run before]
#include "edit.h"
#include "editor.h"
#include "editor_scene.h"
#include "editor_view.h"
#include "examples.h"
#include "io/project_file.h"
#include "items.h"
#include "main_window.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMouseEvent>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

using app::MainWindow;
using app::Simulation;

// Times every event from outside, as the person at the mouse feels it.
class Watch : public QApplication {
public:
  using QApplication::QApplication;
  bool notify(QObject *object, QEvent *event) override {
    // Drawing is asked for inside of other events, so it is looked for in all of them.
    const bool draws = event->type() == QEvent::UpdateRequest && !drawing_;
    const bool paints = event->type() == QEvent::Paint;
    if (depth_ > 0 && !draws && !paints) return QApplication::notify(object, event);
    QElapsedTimer time;
    time.start();
    ++depth_;
    drawing_ = drawing_ || draws;
    const std::string name = paints ? object->metaObject()->className() : "";
    const bool result = QApplication::notify(object, event);
    --depth_;
    const double ms = static_cast<double>(time.nsecsElapsed()) / 1e6;
    if (paints) painted[name] += ms;
    if (draws) drawing_ = false, drawing += ms;
    if (depth_ > 0) return result;
    busy += ms;
    longest = std::max(longest, ms);
    return result;
  }
  void restart() { busy = drawing = longest = 0, painted.clear(); }
  double busy = 0, drawing = 0, longest = 0; // ms
  std::map<std::string, double> painted; // by the class of the widget

private:
  int depth_ = 0;
  bool drawing_ = false;
};

struct Result {
  std::string name;
  double open, busy, drawing, telling, longest, frames, speed; // ms, %, ms for each frame, ms, per second, % of the time it should have reached
};

void run(double seconds) {
  QEventLoop loop;
  QTimer::singleShot(static_cast<int>(seconds * 1000), &loop, &QEventLoop::quit);
  loop.exec();
}

Result measure(Watch &watch, MainWindow &window, const std::string &name, double open, double seconds) {
  Simulation &sim = window.simulation();
  run(0.2); // the panels find their places
  int frames = 0;
  const auto counting = QObject::connect(&sim, &Simulation::valuesChanged, [&frames] { ++frames; });
  const double from = sim.analogTime();
  const core::Tick ticks = sim.time();
  QElapsedTimer wall;
  wall.start();
  watch.restart();
  run(seconds);
  const double ms = static_cast<double>(wall.nsecsElapsed()) / 1e6, passed = ms / 1000;
  QObject::disconnect(counting);
  double speed = 100;
  if (sim.changesWithTime() && sim.hasAnalogParts()) speed = 100 * (sim.analogTime() - from) / (passed * sim.analogSpeed());
  else if (sim.time() > ticks) speed = 100 * static_cast<double>(sim.time() - ticks) / (passed * 1000 * sim.clockFrequency());
  const double busy = watch.busy, drawing = watch.drawing, longest = watch.longest;
  if (qEnvironmentVariableIsSet("WIDGETS"))
    for (const auto &[widget, time] : watch.painted)
      if (time > 0.05 * frames) std::printf("    %-28s %5.2f ms\n", widget.c_str(), time / std::max(1, frames));
  // What the window asks the simulation for after each slice.
  sim.setRunning(false);
  wall.restart();
  for (int i = 0; i < 20; ++i) emit sim.valuesChanged();
  const double telling = static_cast<double>(wall.nsecsElapsed()) / 1e6 / 20;
  sim.setRunning(true);
  return {name, open, 100 * busy / ms, drawing / std::max(1, frames), telling, longest, frames / passed, speed};
}

// Many copies of a small circuit, side by side.
io::Document many(const char *example, int count) {
  const auto it = std::find_if(app::examples().begin(), app::examples().end(), [&](const app::Example &e) { return std::string(e.name) == example; });
  if (it == app::examples().end()) return {};
  const io::Document one = it->build();
  io::Document all;
  int left = 1000, right = -1000, top = 1000, bottom = -1000;
  for (const auto &[id, c] : one.components)
    left = std::min(left, c.position.x), right = std::max(right, c.position.x), top = std::min(top, c.position.y), bottom = std::max(bottom, c.position.y);
  const int across = static_cast<int>(std::ceil(std::sqrt(count)));
  for (int i = 0; i < count; ++i) app::edit::insert(all, one, {i % across * (right - left + 14), i / across * (bottom - top + 14)});
  return all;
}

// What a person waits for while changing the circuit that is open.
void edit(MainWindow &window) {
  app::EditorScene &scene = window.scene();
  const auto timed = [](const char *what, int times, const auto &act) {
    QElapsedTimer time;
    time.start();
    for (int i = 0; i < times; ++i) act(), QApplication::processEvents();
    std::printf("    %-20s %6.1f ms\n", what, static_cast<double>(time.nsecsElapsed()) / 1e6 / times);
  };
  const io::ItemId one = window.editor().document().components.begin()->first;
  scene.select({one});
  QApplication::processEvents();
  // As with the mouse: pressed on the part, then moved step by step.
  QWidget *canvas = window.view().viewport();
  const QPointF middle = app::toScene(window.editor().document().components.begin()->second.position);
  int step = 0;
  const auto mouse = [&](QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons held) {
    const QPointF at = window.view().mapFromScene(middle + QPointF(app::kGrid * step, 0));
    QMouseEvent event(type, at, canvas->mapToGlobal(at), button, held, {});
    QApplication::sendEvent(canvas, &event);
  };
  timed("mouse moves", 20, [&] { mouse(QEvent::MouseMove, Qt::NoButton, Qt::NoButton); });
  mouse(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
  timed("drag one part", 10, [&] { ++step, mouse(QEvent::MouseMove, Qt::NoButton, Qt::LeftButton); });
  mouse(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
  timed("undo and redo", 2, [&] { window.editor().undoStack().undo(), window.editor().undoStack().redo(); });
  window.editor().undoStack().undo();
  scene.selectEverything();
  timed("move everything", 4, [&] { scene.nudgeSelection(1, 0); });
  scene.clearSelection();
  timed("draw all again", 5, [&] { canvas->repaint(); });
}

} // namespace

int main(int argc, char *argv[]) {
  Watch watch(argc, argv);
  const QTemporaryDir settings; // not those of the person who runs it
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  const double seconds = argc > 1 ? std::atof(argv[1]) : 1;
  const std::string wanted = argc > 2 ? argv[2] : "";
  const double before = argc > 3 ? std::atof(argv[3]) : 0; // curves and lists are full only after a while

  MainWindow window;
  window.resize(1600, 950);
  window.show();
  QApplication::processEvents();
  std::vector<Result> results;
  const auto add = [&](const std::string &name, const auto &open) {
    if (name.find(wanted) == std::string::npos) return;
    QElapsedTimer time;
    time.start();
    open();
    QApplication::processEvents();
    const double opened = static_cast<double>(time.nsecsElapsed()) / 1e6;
    for (time.restart(); window.simulation().analogTime() < before * window.simulation().analogSpeed() && time.elapsed() < 20000;) window.simulation().advance(0.016);
    results.push_back(measure(watch, window, name, opened, seconds));
    const Result &r = results.back();
    std::printf("%-46s open %6.0f ms  busy %5.1f %%  (drawing %5.2f ms, telling %5.2f ms)  longest %6.1f ms  %4.0f frames/s  speed %4.0f %%\n", r.name.c_str(), r.open, r.busy, r.drawing, r.telling, r.longest, r.frames, r.speed);
    std::fflush(stdout);
  };
  for (const app::Example &example : app::examples()) add(example.name, [&] { window.openExample(example); });
  for (const auto &[example, count] : {std::pair{"Full adder", 50}, {"Counter from 00 to 99", 25}, {"Voltage divider", 50}, {"Voltage divider", 200}}) {
    const std::string name = std::to_string(count) + " x " + example;
    if (name.find(wanted) == std::string::npos) continue;
    const QString path = settings.filePath("many.circuit");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return 1;
    file.write(QByteArray::fromStdString(io::toJson(many(example, count))));
    file.close();
    add(name, [&] { window.openFile(path); });
    edit(window);
  }
  return 0;
}
