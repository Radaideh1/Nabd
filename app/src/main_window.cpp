// SPDX-License-Identifier: GPL-3.0-or-later
#include "main_window.h"

#include "app_info.h"
#include "editor_view.h"
#include "palette.h"
#include "value_legend.h"

#include <QComboBox>
#include <QDockWidget>
#include <QLabel>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

namespace app {

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), scene_(new EditorScene(editor_, simulation_, this)), view_(new EditorView(*scene_)), palette_(new Palette),
      warning_(new QLabel) {
  setWindowTitle(QString::fromUtf8(kDisplayName));
  resize(1100, 700);
  warning_->setText(tr("⚠ This circuit does not settle: the marked wires keep changing."));
  warning_->setStyleSheet("background: #FFE860; color: black; padding: 6px;");
  warning_->setWordWrap(true);
  warning_->hide();
  connect(&simulation_, &Simulation::stabilityChanged, warning_, &QLabel::setVisible);
  auto *center = new QWidget;
  auto *layout = new QVBoxLayout(center);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(warning_);
  layout->addWidget(view_);
  setCentralWidget(center);

  auto *dock = new QDockWidget(tr("Components"), this);
  dock->setObjectName("components");
  dock->setFeatures(QDockWidget::DockWidgetMovable);
  dock->setWidget(palette_);
  addDockWidget(Qt::LeftDockWidgetArea, dock);

  connect(palette_, &Palette::componentChosen, this, [this](const QString &type) {
    // Step aside when the place is taken, so that nothing hides another part.
    QPointF at = view_->visibleCenter();
    while (!scene_->items(QRectF(at - QPointF(20, 20), QSizeF(40, 40))).isEmpty()) at += QPointF(0, 60);
    scene_->placeComponent(type, at);
    view_->ensureVisible(QRectF(at - QPointF(40, 40), QSizeF(80, 80)));
    view_->setFocus();
  });

  createActions();
  createSimulationActions();
  createStatusBar();
  simulation_.setRunning(true);
  view_->centerOn(0, 0);
  view_->setFocus();
}

// The scene reports a last selection change while it is deleted, when the
// actions may already be gone.
MainWindow::~MainWindow() {
  scene_->disconnect(this);
  simulation_.setRunning(false);
}

void MainWindow::createStatusBar() {
  auto *hint = new QLabel(tr("Drag a component from the list into the drawing area."));
  statusBar()->addWidget(hint, 1);
  connect(scene_, &EditorScene::hintChanged, hint, &QLabel::setText);

  auto *state = new QLabel;
  statusBar()->addPermanentWidget(state);
  const auto update = [this, state] {
    state->setText((simulation_.running() ? tr("Running, time %1") : tr("Paused, time %1")).arg(simulation_.time()));
  };
  connect(&simulation_, &Simulation::valuesChanged, state, update);
  connect(&simulation_, &Simulation::runningChanged, state, update);
  update();
  statusBar()->addPermanentWidget(new ValueLegend);
}

void MainWindow::createSimulationActions() {
  QMenu *menu = menuBar()->addMenu(tr("&Simulation"));
  addToolBarBreak(); // one row for both would not fit a small screen
  QToolBar *bar = addToolBar(tr("Simulation"));
  bar->setObjectName("simulation");
  bar->setMovable(false);
  const auto add = [&](const QString &text, const QKeySequence &key, auto run) {
    auto *action = new QAction(text, this);
    action->setShortcut(key);
    connect(action, &QAction::triggered, this, run);
    menu->addAction(action);
    bar->addAction(action);
    return action;
  };

  QAction *run = add({}, QKeySequence("F5"), [this] { simulation_.setRunning(!simulation_.running()); });
  const auto name = [run](bool running) {
    run->setText(running ? tr("&Pause") : tr("&Run"));
    run->setToolTip(running ? tr("Pause (F5)") : tr("Run (F5)"));
  };
  connect(&simulation_, &Simulation::runningChanged, run, name);
  name(simulation_.running());
  add(tr("&Step"), QKeySequence("F6"), [this] { simulation_.step(); })
      ->setToolTip(tr("Pause and go to the next change (F6)"));
  add(tr("R&eset"), QKeySequence("F7"), [this] { simulation_.reset(); })
      ->setToolTip(tr("Start again from time 0; switches keep their position (F7)"));

  auto *speed = new QComboBox;
  speed->setAccessibleName(tr("Clock speed"));
  speed->setToolTip(tr("Speed of clocks"));
  for (const double hertz : {0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 1000.0})
    speed->addItem(tr("%1 Hz").arg(hertz), hertz);
  speed->setCurrentIndex(speed->findData(simulation_.clockFrequency()));
  connect(speed, &QComboBox::activated, this, [this, speed] {
    simulation_.setClockFrequency(speed->currentData().toDouble());
    view_->setFocus(); // keys belong to the drawing again
  });
  bar->addSeparator();
  bar->addWidget(new QLabel(tr(" Clock speed: ")));
  bar->addWidget(speed);
}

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
