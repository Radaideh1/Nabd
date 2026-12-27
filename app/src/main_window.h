// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "simulation.h"

#include <QMainWindow>

class QLabel;

namespace app {

class EditorScene;
class EditorView;
class Palette;

class MainWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit MainWindow(QWidget *parent = nullptr);
  ~MainWindow() override;

  Editor &editor() { return editor_; }
  Simulation &simulation() { return simulation_; }
  EditorScene &scene() { return *scene_; }
  EditorView &view() { return *view_; }

private:
  void createActions();
  void createSimulationActions();
  void createStatusBar();

  Editor editor_;
  Simulation simulation_;
  EditorScene *scene_;
  EditorView *view_;
  Palette *palette_;
  QLabel *warning_;
};

} // namespace app
