// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"

#include <QMainWindow>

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
  EditorScene &scene() { return *scene_; }
  EditorView &view() { return *view_; }

private:
  void createActions();

  Editor editor_;
  EditorScene *scene_;
  EditorView *view_;
  Palette *palette_;
};

} // namespace app
