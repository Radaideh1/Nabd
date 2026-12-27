// SPDX-License-Identifier: GPL-3.0-or-later
#include "main_window.h"

#include "app_info.h"
#include "editor_view.h"
#include "palette.h"

#include <QDockWidget>
#include <QLabel>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>

namespace app {

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), scene_(new EditorScene(editor_, this)), view_(new EditorView(*scene_)), palette_(new Palette) {
  setWindowTitle(QString::fromUtf8(kDisplayName));
  resize(1100, 700);
  setCentralWidget(view_);

  auto *dock = new QDockWidget(tr("Components"), this);
  dock->setObjectName("components");
  dock->setFeatures(QDockWidget::DockWidgetMovable);
  dock->setWidget(palette_);
  addDockWidget(Qt::LeftDockWidgetArea, dock);

  auto *hint = new QLabel(tr("Drag a component from the list into the drawing area."));
  statusBar()->addWidget(hint, 1);
  connect(scene_, &EditorScene::hintChanged, hint, &QLabel::setText);

  connect(palette_, &Palette::componentChosen, this, [this](const QString &type) {
    // Step aside when the place is taken, so that nothing hides another part.
    QPointF at = view_->visibleCenter();
    while (!scene_->items(QRectF(at - QPointF(20, 20), QSizeF(40, 40))).isEmpty()) at += QPointF(0, 60);
    scene_->placeComponent(type, at);
    view_->ensureVisible(QRectF(at - QPointF(40, 40), QSizeF(80, 80)));
    view_->setFocus();
  });

  createActions();
  view_->centerOn(0, 0);
  view_->setFocus();
}

// The scene reports a last selection change while it is deleted, when the
// actions may already be gone.
MainWindow::~MainWindow() { scene_->disconnect(this); }

void MainWindow::createActions() {
  QMenu *edit = menuBar()->addMenu(tr("&Edit"));
  QMenu *view = menuBar()->addMenu(tr("&View"));
  QToolBar *bar = addToolBar(tr("Tools"));
  bar->setObjectName("tools");
  bar->setMovable(false);

  // The shortcut is part of the tooltip, so that students can learn it.
  const auto add = [](QMenu *menu, QAction *action, const QList<QKeySequence> &keys) {
    action->setShortcuts(keys);
    if (!keys.isEmpty())
      action->setToolTip(QString("%1 (%2)").arg(action->text().remove('&'), keys.first().toString(QKeySequence::NativeText)));
    menu->addAction(action);
    return action;
  };
  const auto command = [&](QMenu *menu, const QString &text, const QList<QKeySequence> &keys, auto run) {
    auto *action = new QAction(text, this);
    connect(action, &QAction::triggered, this, run);
    return add(menu, action, keys);
  };
  const auto standard = [](QKeySequence::StandardKey key) { return QKeySequence::keyBindings(key); };

  QUndoStack &undo = editor_.undoStack();
  bar->addAction(add(edit, undo.createUndoAction(this, tr("&Undo")), standard(QKeySequence::Undo)));
  bar->addAction(add(edit, undo.createRedoAction(this, tr("&Redo")), {QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")}));
  // Without this the buttons would name the last edit and change their width.
  bar->actions().at(0)->setIconText(tr("Undo"));
  bar->actions().at(1)->setIconText(tr("Redo"));
  bar->addSeparator();
  edit->addSeparator();
  QAction *cut = command(edit, tr("Cu&t"), standard(QKeySequence::Cut), [this] { scene_->cut(); });
  QAction *copy = command(edit, tr("&Copy"), standard(QKeySequence::Copy), [this] { scene_->copy(); });
  QAction *paste = command(edit, tr("&Paste"), standard(QKeySequence::Paste), [this] { scene_->paste(); });
  QAction *remove = command(edit, tr("&Delete"), {QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_Backspace)}, [this] { scene_->deleteSelection(); });
  command(edit, tr("Select &all"), standard(QKeySequence::SelectAll), [this] { scene_->selectEverything(); });
  edit->addSeparator();

  auto *wire = new QAction(tr("&Wire tool"), this);
  wire->setCheckable(true);
  connect(wire, &QAction::toggled, scene_, &EditorScene::setWireTool);
  connect(scene_, &EditorScene::wireToolChanged, wire, &QAction::setChecked);
  bar->addAction(add(edit, wire, {QKeySequence("W")}));
  QAction *rotate = command(edit, tr("&Rotate"), {QKeySequence("R")}, [this] { scene_->rotateSelection(1); });
  QAction *rotateBack = command(edit, tr("Rotate &back"), {QKeySequence("Shift+R")}, [this] { scene_->rotateSelection(-1); });
  QAction *more = command(edit, tr("&More inputs"), {QKeySequence("]")}, [this] { scene_->changeInputs(1); });
  QAction *fewer = command(edit, tr("&Fewer inputs"), {QKeySequence("[")}, [this] { scene_->changeInputs(-1); });
  edit->addSeparator();
  command(edit, tr("&Search components"), standard(QKeySequence::Find), [this] { palette_->focusSearch(); });
  bar->addActions({rotate, remove, more, fewer});
  bar->addSeparator();

  QAction *in = command(view, tr("Zoom &in"), {QKeySequence("Ctrl+="), QKeySequence("Ctrl++")}, [this] { view_->zoomIn(); });
  QAction *out = command(view, tr("Zoom &out"), {QKeySequence("Ctrl+-")}, [this] { view_->zoomOut(); });
  command(view, tr("&Normal size"), {QKeySequence("Ctrl+0")}, [this] { view_->resetZoom(); });
  QAction *fit = command(view, tr("&Fit circuit"), {QKeySequence("F")}, [this] { view_->fitCircuit(); });
  bar->addActions({in, out, fit});

  const QList<QAction *> needSelection{cut, copy, remove, rotate, rotateBack, more, fewer};
  const auto update = [needSelection, this] {
    const bool any = !scene_->selectedItems().isEmpty();
    for (QAction *action : needSelection) action->setEnabled(any);
  };
  connect(scene_, &QGraphicsScene::selectionChanged, this, update);
  update();
  paste->setEnabled(false);
  connect(scene_, &EditorScene::clipboardChanged, paste, &QAction::setEnabled);
}

} // namespace app
