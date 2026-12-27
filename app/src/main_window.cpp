// SPDX-License-Identifier: GPL-3.0-or-later
#include "main_window.h"

#include "app_info.h"
#include "edit.h"
#include "editor_view.h"
#include "io/project_file.h"
#include "palette.h"
#include "value_legend.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

namespace app {
namespace {

const QString kFileSuffix = QStringLiteral("circuit");
constexpr qint64 kMaxFileSize = 50 * 1024 * 1024;

QString fileFilter() { return MainWindow::tr("Circuit projects (*.%1);;All files (*)").arg(kFileSuffix); }

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), scene_(new EditorScene(editor_, simulation_, this)), view_(new EditorView(*scene_)), palette_(new Palette),
      warning_(new QLabel) {
  setPath({});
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

  createFileActions();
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
  editor_.undoStack().disconnect(this);
  simulation_.setRunning(false);
}

// --- Files ---

void MainWindow::setPath(const QString &path) {
  path_ = path;
  const QString name = path.isEmpty() ? tr("Untitled") : QFileInfo(path).fileName();
  setWindowTitle(QString("%1[*] - %2").arg(name, QString::fromUtf8(kDisplayName)));
}

bool MainWindow::openFile(const QString &path) {
  const auto fail = [&](const QString &why) {
    QMessageBox::critical(this, tr("Cannot open the project"), tr("%1 could not be opened.\n\n%2").arg(QDir::toNativeSeparators(path), why));
    return false;
  };
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return fail(file.errorString());
  if (file.size() > kMaxFileSize) return fail(tr("The file is too large to be a circuit project."));
  const QByteArray text = file.readAll();
  if (file.error() != QFile::NoError) return fail(file.errorString());

  io::Document doc;
  try {
    doc = io::fromJson({text.constData(), static_cast<std::size_t>(text.size())}, simulation_.registry());
  } catch (const io::LoadError &error) {
    return fail(QString::fromUtf8(error.what()));
  }
  edit::repair(doc);
  scene_->cancel();
  simulation_.clear();
  editor_.load(std::move(doc));
  setPath(path);
  view_->fitCircuit();
  return true;
}

bool MainWindow::saveFile(const QString &path) {
  const std::string text = io::toJson(simulation_.withSwitchPositions(editor_.document()));
  // Writes to a new file first: the old one survives a full disk or a crash.
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(text.data(), static_cast<qint64>(text.size())) < 0 || !file.commit()) {
    QMessageBox::critical(this, tr("Cannot save the project"), tr("%1 could not be saved.\n\n%2").arg(QDir::toNativeSeparators(path), file.errorString()));
    return false;
  }
  editor_.markSaved();
  setPath(path);
  return true;
}

void MainWindow::startNew() {
  if (!mayLeave()) return;
  scene_->cancel();
  simulation_.clear();
  editor_.load({});
  setPath({});
  view_->fitCircuit();
}

void MainWindow::open() {
  if (!mayLeave()) return;
  const QString path = QFileDialog::getOpenFileName(this, tr("Open project"), QFileInfo(path_).path(), fileFilter());
  if (!path.isEmpty()) openFile(path);
}

bool MainWindow::save() { return path_.isEmpty() ? saveAs() : saveFile(path_); }

bool MainWindow::saveAs() {
  QFileDialog dialog(this, tr("Save project"), QFileInfo(path_).path(), fileFilter());
  dialog.setAcceptMode(QFileDialog::AcceptSave);
  dialog.setDefaultSuffix(kFileSuffix);
  if (!path_.isEmpty()) dialog.selectFile(QFileInfo(path_).fileName());
  return dialog.exec() == QDialog::Accepted && saveFile(dialog.selectedFiles().value(0));
}

bool MainWindow::mayLeave() {
  if (!editor_.modified()) return true;
  const auto answer = QMessageBox::warning(this, tr("Unsaved changes"), tr("Do you want to save the changes to this project?"),
                                           QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
  return answer == QMessageBox::Save ? save() : answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent *event) { event->setAccepted(mayLeave()); }

void MainWindow::createFileActions() {
  QMenu *menu = menuBar()->addMenu(tr("&File"));
  QToolBar *bar = addToolBar(tr("File"));
  bar->setObjectName("file");
  bar->setMovable(false);
  const auto add = [&](const QString &text, const QKeySequence &key, auto run) {
    auto *action = new QAction(text, this);
    action->setShortcut(key);
    action->setToolTip(QString("%1 (%2)").arg(QString(text).remove('&').remove("..."), key.toString(QKeySequence::NativeText)));
    connect(action, &QAction::triggered, this, run);
    menu->addAction(action);
    return action;
  };
  bar->addAction(add(tr("&New"), QKeySequence("Ctrl+N"), [this] { startNew(); }));
  bar->addAction(add(tr("&Open..."), QKeySequence("Ctrl+O"), [this] { open(); }));
  bar->addAction(add(tr("&Save"), QKeySequence("Ctrl+S"), [this] { save(); }));
  add(tr("Save &as..."), QKeySequence("Ctrl+Shift+S"), [this] { saveAs(); });
  menu->addSeparator();
  add(tr("&Quit"), QKeySequence("Ctrl+Q"), [this] { close(); });
  connect(&editor_.undoStack(), &QUndoStack::cleanChanged, this, [this](bool clean) { setWindowModified(!clean); });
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
