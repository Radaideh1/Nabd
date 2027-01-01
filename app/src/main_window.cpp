// SPDX-License-Identifier: GPL-3.0-or-later
#include "main_window.h"
#include "power_dialog.h"
#include "bode_dialog.h"

#include "app_info.h"
#include "analog/value_text.h"
#include "board_panel.h"
#include "curves.h"
#include "data_dialog.h"
#include "edit.h"
#include "editor_view.h"
#include "examples.h"
#include "io/project_file.h"
#include "network_dialog.h"
#include "network_panel.h"
#include "palette.h"
#include "symbols.h"
#include "theme.h"
#include "timing_diagram.h"
#include "value_dialog.h"
#include "value_legend.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

#include <algorithm>

namespace app {
namespace {

const QString kFileSuffix = QStringLiteral("circuit");
constexpr qint64 kMaxFileSize = 50 * 1024 * 1024;
constexpr int kMaxLabelLength = 40; // characters

QString fileFilter() { return MainWindow::tr("Circuit projects (*.%1);;All files (*)").arg(kFileSuffix); }

QLabel *banner(const QString &text, const char *background) {
  auto *label = new QLabel(text);
  label->setStyleSheet(QString("background: %1; color: black; padding: 6px;").arg(background));
  label->setWordWrap(true);
  label->hide();
  return label;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), scene_(new EditorScene(editor_, simulation_, this)), view_(new EditorView(*scene_)), palette_(new Palette),
      timing_(new TimingDiagram(editor_, simulation_)), timingDock_(new QDockWidget(tr("Timing diagram"), this)),
      curves_(new Curves(editor_, simulation_)), curvesDock_(new QDockWidget(tr("Curves"), this)),
      files_(new ProgramFiles(editor_, simulation_, this)), board_(new BoardPanel(editor_, simulation_, *files_)), boardDock_(new QDockWidget(tr("Board"), this)),
      network_(new NetworkPanel(simulation_)), networkDock_(new QDockWidget(tr("Network"), this)),
      warning_(banner(tr("⚠ This circuit does not settle: the marked wires keep changing."), "#FFE860")),
      joined_(banner(tr("⚠ Outputs are wired together. The wire shows X when they differ. Use one gate, tri-state buffers, or open collectors with a pull-up."), "#FFC8B8")),
      problem_(banner({}, "#FFE860")), info_(banner({}, "#CFE6FA")), welcome_(new QLabel), selectionMenu_(new QMenu(this)) {
  setPath({});
  resize(1100, 700);
  connect(&simulation_, &Simulation::stabilityChanged, warning_, &QLabel::setVisible);
  connect(&simulation_, &Simulation::outputsJoinedChanged, joined_, &QLabel::setVisible);
  connect(&simulation_, &Simulation::problemChanged, this, &MainWindow::showProblem);
  connect(info_, &QLabel::linkActivated, info_, &QLabel::hide);
  welcome_->setText(tr("<div align='center'><h2>Build your first circuit</h2>"
                       "<p>1. Drag a <b>Switch</b>, a gate and an <b>LED</b> from the list into this area.</p>"
                       "<p>2. Drag from pin to pin to draw wires.</p>"
                       "<p>3. Click the switch and watch the LED.</p>"
                       "<p>Or open a finished circuit: <b>File &gt; Examples</b></p></div>"));
  welcome_->setAttribute(Qt::WA_TransparentForMouseEvents); // the area below stays usable
  connect(&editor_, &Editor::documentChanged, welcome_, [this] { welcome_->setVisible(editor_.document().components.empty()); });
  auto *center = new QWidget;
  auto *layout = new QGridLayout(center);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(info_, 0, 0);
  layout->addWidget(warning_, 1, 0);
  layout->addWidget(joined_, 2, 0);
  layout->addWidget(problem_, 3, 0);
  layout->addWidget(view_, 4, 0);
  layout->addWidget(welcome_, 4, 0, Qt::AlignCenter);
  layout->setRowStretch(4, 1);
  setCentralWidget(center);

  auto *dock = new QDockWidget(tr("Components"), this);
  dock->setObjectName("components");
  dock->setFeatures(QDockWidget::DockWidgetMovable);
  dock->setWidget(palette_);
  addDockWidget(Qt::LeftDockWidgetArea, dock);

  const auto addBottomDock = [this](QDockWidget *bottom, const char *name, QWidget *content, int height) {
    bottom->setObjectName(name);
    bottom->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);
    bottom->setWidget(content);
    addDockWidget(Qt::BottomDockWidgetArea, bottom);
    resizeDocks({bottom}, {height}, Qt::Vertical);
    bottom->hide();
  };
  addBottomDock(timingDock_, "timing", timing_, 220);
  addBottomDock(curvesDock_, "curves", curves_, 260);
  addBottomDock(boardDock_, "board", board_, 240);
  tabifyDockWidget(timingDock_, curvesDock_);
  addBottomDock(networkDock_, "network", network_, 240);
  tabifyDockWidget(curvesDock_, boardDock_);
  tabifyDockWidget(boardDock_, networkDock_);
  connect(board_, &BoardPanel::chooseRequested, this, &MainWindow::chooseProgram);
  connect(board_, &BoardPanel::openRequested, this, &MainWindow::openProgram);
  connect(board_, &BoardPanel::usbRequested, this, [this](io::ItemId board, bool plugged) { scene_->setValues(board, {plugged ? 1.0 : 0.0}); });
  // Back from the other program, in case a change was missed.
  connect(qApp, &QGuiApplication::applicationStateChanged, files_, [this](Qt::ApplicationState state) {
    if (state == Qt::ApplicationActive) files_->readAll();
  });
  const auto find = [this](io::ItemId item) {
    scene_->select({item});
    for (QGraphicsItem *selected : scene_->selectedItems()) view_->ensureVisible(selected);
  };
  connect(timing_, &TimingDiagram::signalClicked, this, find);
  connect(curves_, &Curves::curveClicked, this, find);

  connect(palette_, &Palette::componentChosen, this, &MainWindow::place);
  // Later, when the mouse event that asked for them is finished.
  connect(scene_, &EditorScene::detailsRequested, this, [this] { selectionWithData() ? editSelectedData() : renameSelected(); }, Qt::QueuedConnection);
  connect(scene_, &EditorScene::menuRequested, this, [this](const QPoint &at) { selectionMenu_->popup(at); });

  createFileActions();
  createActions();
  createSimulationActions();
  createHelpActions();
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

void MainWindow::place(const QString &text) {
  const Variant variant = findVariant(text.toStdString());
  if (!variant.symbol) return;
  // Step aside when the place is taken, so that nothing hides another part.
  const QRectF body = variant.symbol->body(variant.params).adjusted(-1, -1, 1, 1);
  const QRectF area(body.topLeft() * kGrid, body.size() * kGrid);
  QPointF at = view_->visibleCenter();
  while (!scene_->items(area.translated(at)).isEmpty()) at += QPointF(0, 2 * kGrid);
  scene_->placeComponent(text, at);
  view_->ensureVisible(area.translated(at));
  view_->setFocus();
}

void MainWindow::renameSelected() {
  const auto id = scene_->selectedComponent();
  if (!id) return;
  QInputDialog dialog(this);
  dialog.setWindowTitle(tr("Name"));
  dialog.setLabelText(tr("Name of this component, for example A or Sum:"));
  dialog.setTextValue(QString::fromStdString(editor_.document().components.at(*id).label));
  if (auto *line = dialog.findChild<QLineEdit *>()) line->setMaxLength(kMaxLabelLength);
  if (dialog.exec() == QDialog::Accepted) scene_->setLabel(*id, dialog.textValue().simplified());
}

const io::Component *MainWindow::selectionWithData() const {
  const auto id = scene_->selectedComponent();
  if (!id) return nullptr;
  // While a component is being deleted, the scene may still have it selected.
  const auto it = editor_.document().components.find(*id);
  if (it == editor_.document().components.end()) return nullptr;
  return DataDialog::handles(it->second.type) || NetworkDialog::handles(it->second.type) || ValueDialog::handles(it->second.type) || io::findBoard(it->second.type) ? &it->second : nullptr;
}

void MainWindow::editSelectedData() {
  const io::Component *component = selectionWithData();
  if (!component) return;
  const io::ItemId id = *scene_->selectedComponent();
  if (io::findBoard(component->type)) {
    showBoard(id);
    if (component->code.empty() && component->codeFile.empty()) chooseProgram(id);
    return;
  }
  if (NetworkDialog::handles(component->type)) {
    NetworkDialog dialog(*component, this);
    if (dialog.exec() == QDialog::Accepted) scene_->setTexts(id, dialog.texts(), dialog.values());
    return;
  }
  if (ValueDialog::handles(component->type)) {
    ValueDialog dialog(*component, this);
    if (dialog.exec() == QDialog::Accepted) scene_->setValues(id, dialog.values());
    return;
  }
  DataDialog dialog(*component, this);
  if (dialog.exec() == QDialog::Accepted) scene_->setData(id, dialog.bytes());
}

void MainWindow::showBoard(io::ItemId board) {
  board_->showBoard(board);
  boardDock_->show();
  boardDock_->raise();
}

bool MainWindow::useProgram(io::ItemId board, const QString &path) {
  QString why;
  const auto text = ProgramFiles::read(path, &why);
  if (!text) {
    QMessageBox::critical(this, tr("Cannot use the program"), tr("%1 could not be used.\n\n%2").arg(QDir::toNativeSeparators(path), why));
    return false;
  }
  scene_->setProgram(board, *text, QDir::cleanPath(path).toStdString(), ProgramFiles::readMore(path, *text));
  showBoard(board);
  return true;
}

void MainWindow::chooseProgram(io::ItemId board) {
  const Simulation::Program *program = simulation_.program(board);
  if (!program) return;
  const QString from = !program->file.empty() ? QString::fromStdString(program->file) : !path_.isEmpty() ? QFileInfo(path_).path() : QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  const QString path = QFileDialog::getOpenFileName(this, tr("Choose a program"), from, ProgramFiles::filter());
  if (!path.isEmpty()) useProgram(board, path);
}

void MainWindow::openProgram(io::ItemId board, int line, const QString &file) {
  const Simulation::Program *program = simulation_.program(board);
  if (!program) return;
  QString path = QString::fromStdString(program->file);
  if (path.isEmpty() || files_->missing(board)) {
    QFileDialog dialog(this, tr("Where to keep the program"), !path_.isEmpty() ? QFileInfo(path_).path() : QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), ProgramFiles::filter());
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("ino");
    dialog.selectFile(path.isEmpty() ? QStringLiteral("program.ino") : QFileInfo(path).fileName());
    if (dialog.exec() != QDialog::Accepted) return;
    path = dialog.selectedFiles().value(0);
    program = simulation_.program(board); // time went on
    if (!program || path.isEmpty()) return;
    std::string text = program->text;
    if (text.empty())
      text = "void setup() {\n  pinMode(LED_BUILTIN, OUTPUT);\n}\n\nvoid loop() {\n  digitalWrite(LED_BUILTIN, HIGH);\n  delay(500);\n  digitalWrite(LED_BUILTIN, LOW);\n  delay(500);\n}\n";
    const auto write = [](const QString &to, const std::string &content) {
      QSaveFile saved(to);
      return saved.open(QIODevice::WriteOnly) && saved.write(content.data(), static_cast<qint64>(content.size())) >= 0 && saved.commit();
    };
    // Its other files go beside it, but never over one that says something else.
    const QDir folder = QFileInfo(path).absoluteDir();
    const mcu::Files more = program->more;
    for (const auto &[name, content] : more) {
      const QString to = folder.filePath(QString::fromStdString(name));
      if (!QFileInfo::exists(to) || ProgramFiles::read(to) == content) continue;
      QMessageBox::critical(this, tr("Cannot save the program"), tr("The program has several files, and this folder has another %1 already. Choose an empty folder.").arg(QString::fromStdString(name)));
      return;
    }
    const bool saved = ProgramFiles::usable(path) && write(path, text) && std::all_of(more.begin(), more.end(), [&](const auto &one) {
      const QString to = folder.filePath(QString::fromStdString(one.first));
      return QFileInfo::exists(to) || (QDir().mkpath(QFileInfo(to).absolutePath()) && write(to, one.second));
    });
    if (!saved) {
      QMessageBox::critical(this, tr("Cannot save the program"), tr("%1 could not be saved. Its name must end with .ino.").arg(QDir::toNativeSeparators(path)));
      return;
    }
    if (!useProgram(board, path)) return;
  }
  if (!file.isEmpty())
    if (const QString other = QFileInfo(path).absoluteDir().filePath(file); QFileInfo(other).isFile()) path = other;
  if (!files_->openInEditor(path, line))
    QMessageBox::information(this, tr("Open the program"), tr("Visual Studio Code was not found. Open this file in any editor:\n\n%1\n\nThe board takes over each change when you save.").arg(QDir::toNativeSeparators(path)));
}

void MainWindow::showProblem(Simulation::Problem problem) {
  using Problem = Simulation::Problem;
  QString text;
  switch (problem) {
  case Problem::None: break;
  case Problem::MissingGround: text = tr("⚠ This circuit has no ground. Connect a Ground symbol: voltages are counted from there."); break;
  case Problem::ShortCircuit:
    text = tr("⚠ Short circuit: the marked parts form a loop without resistance. An ammeter belongs in the line, not across a source.");
    break;
  case Problem::NoCurrentPath: text = tr("⚠ The current of the marked source has no way back. Close its circuit."); break;
  case Problem::Overload: text = tr("⚠ Too much for the marked part: a real one would break. Put a larger resistor in line with it."); break;
  case Problem::BoardOverload: text = tr("⚠ Too much for the board: its pins stand 3.3 V and 40 mA. A real one would break. Put a resistor in line, or lower the voltage."); break;
  case Problem::Unsolvable: text = tr("⚠ This circuit cannot be calculated: its values are too far apart."); break;
  }
  problem_->setText(text);
  problem_->setVisible(!text.isEmpty());
}

// --- Files ---

void MainWindow::setPath(const QString &path, const QString &name) {
  path_ = path;
  name_ = !path.isEmpty() ? QFileInfo(path).fileName() : name.isEmpty() ? tr("Untitled") : name;
  setWindowTitle(QString("%1[*] - %2").arg(name_, QString::fromUtf8(kDisplayName)));
}

void MainWindow::showDocument(io::Document doc) {
  scene_->cancel();
  simulation_.clear();
  files_->forget();
  editor_.load(std::move(doc));
  info_->hide();
  view_->fitCircuit();
}

void MainWindow::openExample(const Example &example) {
  const auto text = [](const char *source) { return QCoreApplication::translate("Examples", source); };
  showDocument(example.build());
  // Curves are what such a circuit is about; others need the room.
  const auto &components = editor_.document().components;
  const bool meters = std::any_of(components.begin(), components.end(), [](const auto &item) { return item.second.type == "voltmeter" || item.second.type == "ammeter"; });
  if (const bool wanted = meters && simulation_.changesWithTime(); wanted != curvesDock_->isVisible()) {
    curvesDock_->setVisible(wanted);
    if (wanted) curvesDock_->raise();
    QTimer::singleShot(0, this, [this] { view_->fitCircuit(); }); // when the area has its new size
  }
  networkDock_->setVisible(std::any_of(components.begin(), components.end(), [](const auto &item) { return io::findNetworkPart(item.second.type) != nullptr; }));
  const auto board = std::find_if(components.begin(), components.end(), [](const auto &item) { return io::findBoard(item.second.type) != nullptr; });
  if (const bool wanted = board != components.end(); wanted || boardDock_->isVisible()) {
    if (wanted) showBoard(board->first);
    else boardDock_->hide();
    QTimer::singleShot(0, this, [this] { view_->fitCircuit(); });
  }
  setPath({}, text(example.name));
  info_->setText(QString("<b>%1.</b> %2 <a href='hide' style='color: #0B4F9E'>%3</a>").arg(text(example.name), text(example.description), tr("Hide")));
  info_->show();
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
  ProgramFiles::makeAbsolute(doc, path);
  showDocument(std::move(doc));
  setPath(path);
  return true;
}

bool MainWindow::saveFile(const QString &path) {
  io::Document doc = simulation_.withSwitchPositions(editor_.document());
  ProgramFiles::makeRelative(doc, path);
  const std::string text = io::toJson(doc);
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
  showDocument({});
  setPath({});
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
  dialog.selectFile(path_.isEmpty() ? name_ + '.' + kFileSuffix : name_);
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
  QMenu *list = menu->addMenu(tr("&Examples"));
  QMenu *group = nullptr;
  const char *groupName = nullptr;
  for (const Example &example : examples()) {
    if (example.group != groupName) group = list->addMenu(QCoreApplication::translate("Examples", groupName = example.group));
    QAction *action = group->addAction(QCoreApplication::translate("Examples", example.name));
    connect(action, &QAction::triggered, this, [this, &example] {
      if (mayLeave()) openExample(example);
    });
  }
  bar->addAction(add(tr("&Save"), QKeySequence("Ctrl+S"), [this] { save(); }));
  add(tr("Save &as..."), QKeySequence("Ctrl+Shift+S"), [this] { saveAs(); });
  menu->addSeparator();
  add(tr("&Quit"), QKeySequence("Ctrl+Q"), [this] { close(); });
  connect(&editor_.undoStack(), &QUndoStack::cleanChanged, this, [this](bool clean) { setWindowModified(!clean); });
}

void MainWindow::createHelpActions() {
  QMenu *menu = menuBar()->addMenu(tr("&Help"));
  QAction *keys = menu->addAction(tr("&Keyboard and mouse"), this, [this] { showShortcuts(); });
  keys->setShortcut(QKeySequence("F1"));
  menu->addAction(tr("&About %1").arg(QString::fromUtf8(kDisplayName)), this, [this] {
    QMessageBox::about(this, tr("About"),
                       tr("<h3>%1 %2</h3><p>A free circuit simulator for students.</p>"
                          "<p>Free software under the GNU General Public License, version 3 or later. It comes with no warranty.</p>")
                           .arg(QString::fromUtf8(kDisplayName), QString::fromUtf8(kVersion)));
  });
}

void MainWindow::showShortcuts() {
  const auto row = [](const QString &key, const QString &what) {
    return QString("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2</td></tr>").arg(key.toHtmlEscaped(), what.toHtmlEscaped());
  };
  QString html = "<h3>" + tr("Mouse") + "</h3><table cellpadding='3'>";
  html += row(tr("Drag from a pin"), tr("Draw a wire to another pin or wire"));
  html += row(tr("Click a switch or button"), tr("Use it"));
  html += row(tr("Double-click"), tr("Name a gate, clock or LED; change the value of a resistor, the data of a ROM or the program of a board"));
  html += row(tr("Right-click"), tr("Menu for the component"));
  html += row(tr("Wheel"), tr("Zoom"));
  html += row(tr("Middle button, or Space and drag"), tr("Move the view")) + "</table>";
  // From the menus themselves, so that this list is never out of date.
  for (const QAction *title : menuBar()->actions()) {
    QString rows;
    for (const QAction *action : title->menu()->actions())
      if (!action->shortcut().isEmpty())
        rows += row(action->shortcut().toString(QKeySequence::NativeText), action->text().remove('&').remove("..."));
    if (!rows.isEmpty()) html += "<h3>" + title->text().remove('&').toHtmlEscaped() + "</h3><table cellpadding='3'>" + rows + "</table>";
  }
  html += "<h3>" + tr("Drawing area") + "</h3><table cellpadding='3'>" + row(tr("Arrow keys"), tr("Move the selection by one step")) +
          row(tr("Enter"), tr("Use the selected switches and buttons")) + row(tr("Esc"), tr("Cancel, or clear the selection")) + "</table>";

  QDialog dialog(this);
  dialog.setWindowTitle(tr("Keyboard and mouse"));
  dialog.resize(460, 560);
  auto *layout = new QVBoxLayout(&dialog);
  auto *text = new QTextBrowser;
  text->setHtml(html);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addWidget(text);
  layout->addWidget(buttons);
  dialog.exec();
}

void MainWindow::createStatusBar() {
  auto *hint = new QLabel(tr("Drag a component from the list into the drawing area."));
  statusBar()->addWidget(hint, 1);
  connect(scene_, &EditorScene::hintChanged, hint, &QLabel::setText);

  auto *state = new QLabel;
  statusBar()->addPermanentWidget(state);
  // Wide enough from the start: a label that grows with the time is cut off until the
  // window is arranged again, and everything beside it jumps.
  const auto makeRoom = [state](const QString &text) {
    if (const int width = state->fontMetrics().horizontalAdvance(text) + 2 * state->fontMetrics().averageCharWidth(); width > state->minimumWidth()) state->setMinimumWidth(width);
  };
  makeRoom(tr("Running, time %1").arg("000.00 ms"));
  const auto update = [this, state, makeRoom] {
    const QString time = simulation_.hasAnalogParts() ? QString::fromStdString(analog::formatReading(simulation_.analogTime(), "s")) : QString::number(simulation_.time());
    const QString text = (simulation_.running() ? tr("Running, time %1") : tr("Paused, time %1")).arg(time);
    makeRoom(text);
    state->setText(text);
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

  menu->addSeparator();
  QAction *timing = timingDock_->toggleViewAction();
  timing->setText(tr("&Timing diagram"));
  timing->setShortcut(QKeySequence("T"));
  timing->setToolTip(tr("Show the signals over time (T)"));
  menu->addAction(timing);
  bar->addAction(timing);
  QAction *curves = curvesDock_->toggleViewAction();
  curves->setText(tr("&Curves"));
  curves->setShortcut(QKeySequence("G"));
  curves->setToolTip(tr("Show voltages and currents over time (G)"));
  connect(curves, &QAction::triggered, curvesDock_, [this](bool on) {
    if (on) curvesDock_->raise(); // in front of the timing diagram
  });
  menu->addAction(curves);
  bar->addAction(curves);
  QAction *board = boardDock_->toggleViewAction();
  board->setText(tr("&Board"));
  board->setShortcut(QKeySequence("B"));
  board->setToolTip(tr("Show the program of a board and what it sends (B)"));
  connect(board, &QAction::triggered, boardDock_, [this](bool on) {
    if (on) boardDock_->raise();
  });
  menu->addAction(board);
  bar->addAction(board);
  QAction *network = networkDock_->toggleViewAction();
  network->setText(tr("&Network"));
  network->setShortcut(QKeySequence("N"));
  network->setToolTip(tr("Show what goes through Wi-Fi, and a browser for the pages of a board (N)"));
  connect(network, &QAction::triggered, networkDock_, [this](bool on) {
    if (on) networkDock_->raise();
  });
  menu->addAction(network);
  QAction *power = menu->addAction(tr("P&ower report..."));
  connect(power, &QAction::triggered, this, [this] {
    auto *dialog = findChild<PowerDialog *>();
    if (!dialog) dialog = new PowerDialog(editor_, simulation_, this);
    dialog->refresh();
    dialog->show();
    dialog->raise();
  });
  QAction *bode = menu->addAction(tr("&Frequency response..."));
  bode->setToolTip(tr("Gain and phase of an analog circuit over the frequency (Bode plot)"));
  connect(bode, &QAction::triggered, this, [this] {
    auto *dialog = findChild<BodeDialog *>();
    if (!dialog) dialog = new BodeDialog(editor_, simulation_, this);
    dialog->refresh();
    dialog->show();
    dialog->raise();
  });
  bar->addAction(network);
  QAction *addWires = new QAction(tr("&Wire in the timing diagram"), this);
  addWires->setShortcut(QKeySequence("Shift+T"));
  const auto forCurves = [this] {
    std::vector<io::ItemId> items;
    for (const io::ItemId id : scene_->selectedIds())
      if (curves_->canShow(id)) items.push_back(id);
    return items;
  };
  connect(addWires, &QAction::triggered, this, [this, forCurves] {
    if (const auto items = forCurves(); !items.empty()) {
      curves_->toggle(items);
      curvesDock_->show();
      curvesDock_->raise();
      return;
    }
    std::vector<io::ItemId> wires;
    for (const io::ItemId id : scene_->selectedIds())
      if (simulation_.wireValue(id)) wires.push_back(id); // not analog ones
    if (wires.empty()) return;
    timing_->toggleWires(wires);
    timingDock_->show();
  });
  menu->addAction(addWires);
  selectionMenu_->addSeparator();
  selectionMenu_->addAction(addWires);
  const auto updateWires = [this, addWires, forCurves] {
    const auto ids = scene_->selectedIds();
    const bool analog = !forCurves().empty();
    addWires->setText(analog ? tr("Show in the &curves") : tr("&Wire in the timing diagram"));
    addWires->setEnabled(analog || std::any_of(ids.begin(), ids.end(), [this](io::ItemId id) { return simulation_.wireValue(id).has_value(); }));
  };
  // For `this`, so that the destructor of the window ends it before the document is gone.
  connect(scene_, &QGraphicsScene::selectionChanged, this, updateWires);
  updateWires();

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

  // How much analog time passes in one second: slow motion for fast circuits.
  auto *pace = new QComboBox;
  pace->setAccessibleName(tr("Analog time in one second"));
  pace->setToolTip(tr("How much time of an analog circuit passes in one second.\nAutomatic: the slowest wave takes one to two and a half seconds."));
  pace->addItem({});
  for (const double seconds : {1.0, 0.1, 0.01, 1e-3, 1e-4, 1e-5, 1e-6}) pace->addItem(QString::fromStdString(analog::formatValue(seconds, "s")), seconds);
  const auto nameAutomatic = [this, pace] {
    const bool automatic = simulation_.analogSpeedAutomatic();
    pace->setItemText(0, automatic ? tr("Automatic: %1").arg(QString::fromStdString(analog::formatValue(simulation_.analogSpeed(), "s"))) : tr("Automatic"));
  };
  connect(pace, &QComboBox::activated, this, [this, pace, nameAutomatic](int index) {
    simulation_.setAnalogSpeed(index == 0 ? std::nullopt : std::optional(pace->currentData().toDouble()));
    nameAutomatic();
    view_->setFocus();
  });
  connect(&editor_, &Editor::documentChanged, this, nameAutomatic);
  nameAutomatic();
  pace->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  bar->addSeparator();
  bar->addWidget(new QLabel(tr(" Analog time per second: ")));
  bar->addWidget(pace);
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
  QAction *name = command(edit, tr("&Name..."), {QKeySequence("F2")}, [this] { renameSelected(); });
  QAction *editData = command(edit, tr("&Edit data..."), {QKeySequence("F3")}, [this] { editSelectedData(); });
  QAction *rotate = command(edit, tr("&Rotate"), {QKeySequence("R")}, [this] { scene_->rotateSelection(1); });
  QAction *rotateBack = command(edit, tr("Rotate &back"), {QKeySequence("Shift+R")}, [this] { scene_->rotateSelection(-1); });
  QAction *more = command(edit, tr("&More inputs"), {QKeySequence("]")}, [this] { scene_->changeInputs(1); });
  QAction *fewer = command(edit, tr("&Fewer inputs"), {QKeySequence("[")}, [this] { scene_->changeInputs(-1); });
  edit->addSeparator();
  command(edit, tr("&Search components"), standard(QKeySequence::Find), [this] { palette_->focusSearch(); });
  bar->addActions({name, rotate, remove, more, fewer});
  name->setIconText(tr("Name"));
  selectionMenu_->addActions({name, editData, rotate, more, fewer});
  selectionMenu_->addSeparator();
  selectionMenu_->addActions({cut, copy, paste, remove});
  bar->addSeparator();

  QAction *in = command(view, tr("Zoom &in"), {QKeySequence("Ctrl+="), QKeySequence("Ctrl++")}, [this] { view_->zoomIn(); });
  QAction *out = command(view, tr("Zoom &out"), {QKeySequence("Ctrl+-")}, [this] { view_->zoomOut(); });
  command(view, tr("&Normal size"), {QKeySequence("Ctrl+0")}, [this] { view_->resetZoom(); });
  QAction *fit = command(view, tr("&Fit circuit"), {QKeySequence("F")}, [this] { view_->fitCircuit(); });
  bar->addActions({in, out, fit});

  view->addSeparator();
  QMenu *themes = view->addMenu(tr("&Theme"));
  auto *group = new QActionGroup(this);
  const auto addTheme = [&](const QString &text, Theme theme) {
    QAction *action = themes->addAction(text);
    action->setCheckable(true);
    action->setChecked(theme == savedTheme());
    group->addAction(action);
    connect(action, &QAction::triggered, this, [theme] {
      applyTheme(theme);
      saveTheme(theme);
    });
  };
  addTheme(tr("Same as the &system"), Theme::System);
  addTheme(tr("&Light"), Theme::Light);
  addTheme(tr("&Dark"), Theme::Dark);

  const QList<QAction *> needSelection{cut, copy, remove, rotate, rotateBack, more, fewer};
  const auto update = [needSelection, name, editData, this] {
    const io::Component *component = selectionWithData();
    editData->setEnabled(component != nullptr);
    editData->setText(component && io::findBoard(component->type) ? tr("&Program...") : component && NetworkDialog::handles(component->type) ? tr("&Edit...") : component && ValueDialog::handles(component->type) ? tr("&Edit value...") : tr("&Edit data..."));
    name->setEnabled(scene_->selectedComponent().has_value());
    const bool any = !scene_->selectedItems().isEmpty();
    for (QAction *action : needSelection) action->setEnabled(any);
  };
  connect(scene_, &QGraphicsScene::selectionChanged, this, update);
  update();
  paste->setEnabled(false);
  connect(scene_, &EditorScene::clipboardChanged, paste, &QAction::setEnabled);
}

} // namespace app
