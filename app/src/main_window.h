// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "simulation.h"

#include <QMainWindow>

class QDockWidget;
class QLabel;
class QMenu;

namespace app {

class EditorScene;
class EditorView;
struct Example;
class Curves;
class Palette;
class TimingDiagram;

class MainWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit MainWindow(QWidget *parent = nullptr);
  ~MainWindow() override;

  Editor &editor() { return editor_; }
  Simulation &simulation() { return simulation_; }
  EditorScene &scene() { return *scene_; }
  EditorView &view() { return *view_; }
  TimingDiagram &timing() { return *timing_; }
  Curves &curves() { return *curves_; }

  // Both show a message and return false if it did not work.
  bool openFile(const QString &path);
  bool saveFile(const QString &path);
  void openExample(const Example &example);
  // Asks for the name of the selected component.
  void renameSelected();
  // Edits the bytes of a memory or data sequencer, or the values of an analog part.
  void editSelectedData();
  const QString &filePath() const { return path_; }

protected:
  void closeEvent(QCloseEvent *) override;

private:
  void createFileActions();
  void createActions();
  void createSimulationActions();
  void createStatusBar();
  void createHelpActions();
  void showShortcuts();
  void place(const QString &variant);

  void startNew();
  void open();
  bool save();
  bool saveAs();
  // Offers to save changes. False if the user wants to stay.
  bool mayLeave();
  // The selected component, if it has data or values to edit.
  const io::Component *selectionWithData() const;
  void showProblem(Simulation::Problem problem);
  // `name` is shown while there is no file yet.
  void setPath(const QString &path, const QString &name = {});
  void showDocument(io::Document doc);

  Editor editor_;
  Simulation simulation_;
  EditorScene *scene_;
  EditorView *view_;
  Palette *palette_;
  TimingDiagram *timing_;
  QDockWidget *timingDock_;
  Curves *curves_;
  QDockWidget *curvesDock_;
  QLabel *warning_;  // the circuit does not settle
  QLabel *joined_;   // outputs are wired together
  QLabel *problem_;  // of the analog parts
  QLabel *info_;     // about the open example
  QLabel *welcome_;  // on the empty drawing area
  QMenu *selectionMenu_;
  QString path_; // empty until the project is saved
  QString name_;
};

} // namespace app
