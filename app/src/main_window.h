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

  // Both show a message and return false if it did not work.
  bool openFile(const QString &path);
  bool saveFile(const QString &path);
  const QString &filePath() const { return path_; }

protected:
  void closeEvent(QCloseEvent *) override;

private:
  void createFileActions();
  void createActions();
  void createSimulationActions();
  void createStatusBar();

  void startNew();
  void open();
  bool save();
  bool saveAs();
  // Offers to save changes. False if the user wants to stay.
  bool mayLeave();
  void setPath(const QString &path);

  Editor editor_;
  Simulation simulation_;
  EditorScene *scene_;
  EditorView *view_;
  Palette *palette_;
  QLabel *warning_;
  QString path_; // empty until the project is saved
};

} // namespace app
