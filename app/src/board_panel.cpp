// SPDX-License-Identifier: GPL-3.0-or-later
#include "board_panel.h"

#include "io/boards.h"
#include "stored_data.h"
#include "symbols.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace app {
namespace {

constexpr int kMaxLines = 2000;

// One line: the time, the wires, the bytes to a chip and those from it.
QString described(const mcu::Talk &t) {
  static constexpr std::size_t kMost = 32;
  const auto bytes = [](const char *arrow, const std::vector<std::uint8_t> &all) {
    if (all.empty()) return QString();
    QString text = QString::fromUtf8(arrow);
    for (std::size_t i = 0; i < std::min(all.size(), kMost); ++i) text += QString(" %1").arg(all[i], 2, 16, QLatin1Char('0')).toUpper();
    return all.size() > kMost ? text + BoardPanel::tr(" ... %1 bytes  ").arg(all.size()) : text + "  ";
  };
  QString text = QString("%1 s  ").arg(static_cast<double>(t.start) * 1e-9, 11, 'f', 6);
  switch (t.bus) {
  case mcu::Talk::Bus::I2c: text += QString("I²C%1 0x%2  ").arg(t.port > 0 ? QString::number(t.port) : " ").arg(QString("%1").arg(t.address, 2, 16, QLatin1Char('0')).toUpper()); break;
  case mcu::Talk::Bus::Spi: text += "SPI        "; break;
  case mcu::Talk::Bus::Lights: text += QString("LEDs %1    ").arg(t.port, 2); break;
  case mcu::Talk::Bus::Uart: text += QString("Serial%1    ").arg(t.port); break;
  }
  text += bytes("→", t.out);
  if (t.more > 0) text += BoardPanel::tr("and %1 more  ").arg(t.more);
  text += bytes("←", t.in);
  if (t.good && t.out.empty() && t.in.empty()) text += "✓"; // it only asked who is there
  if (t.bus == mcu::Talk::Bus::Uart) {
    const std::vector<std::uint8_t> &all = t.out.empty() ? t.in : t.out;
    QString letters;
    for (const std::uint8_t b : all) {
      if (b == '\n') letters += "\\n";
      else if (b == '\r') letters += "\\r";
      else if (b >= ' ' && b < 0x7F) letters += QLatin1Char(static_cast<char>(b));
      else return t.good ? text : text + BoardPanel::tr("✗ not understood");
    }
    text += '"' + letters + '"';
  }
  if (!t.good) text += t.bus == mcu::Talk::Bus::I2c ? BoardPanel::tr("✗ no answer") : t.bus == mcu::Talk::Bus::Lights ? BoardPanel::tr("✗ no LEDs") : BoardPanel::tr("✗ not understood");
  return text;
}

// Adds to the end, and follows it unless the user looks at something further up.
void append(QPlainTextEdit &to, const QString &text, bool replacesLastLine = false) {
  QScrollBar *bar = to.verticalScrollBar();
  const bool follow = bar->value() >= bar->maximum() - 1;
  const int at = bar->value();
  QTextCursor cursor(to.document());
  cursor.movePosition(QTextCursor::End);
  if (replacesLastLine) cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
  cursor.insertText(text);
  bar->setValue(follow ? bar->maximum() : at);
}

} // namespace

BoardPanel::BoardPanel(Editor &editor, Simulation &simulation, ProgramFiles &files, QWidget *parent)
    : QWidget(parent), editor_(editor), simulation_(simulation), files_(files), boards_(new QComboBox), file_(new QLabel), message_(new QLabel), choose_(new QPushButton(tr("Choose program..."))),
      open_(new QPushButton), usb_(new QCheckBox(tr("USB cable"))), tabs_(new QTabWidget), output_(new QPlainTextEdit), talks_(new QPlainTextEdit), input_(new QLineEdit), send_(new QPushButton(tr("Send"))) {
  boards_->setAccessibleName(tr("Board"));
  boards_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  choose_->setToolTip(tr("Use a program from a file. It is loaded again whenever you save it."));
  file_->setTextInteractionFlags(Qt::NoTextInteraction);
  file_->setTextFormat(Qt::PlainText);
  file_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // a long name must not widen the window
  message_->setWordWrap(true);
  message_->setTextFormat(Qt::RichText);
  for (QPlainTextEdit *text : {output_, talks_}) {
    text->setReadOnly(true);
    text->setMaximumBlockCount(kMaxLines);
    text->setLineWrapMode(QPlainTextEdit::NoWrap);
    text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  }
  output_->setObjectName("serial");
  talks_->setObjectName("talks");
  talks_->setAccessibleName(tr("Messages on the wires"));
  talks_->setPlaceholderText(tr("What the program and other chips tell each other over I²C, SPI and Serial1 appears here."));
  output_->setAccessibleName(tr("Serial monitor"));
  output_->setPlaceholderText(tr("Serial monitor: what the program sends with Serial.print() appears here."));
  input_->setPlaceholderText(tr("Text for Serial.read()"));
  input_->setAccessibleName(tr("Text for the board"));
  auto *clear = new QPushButton(tr("Clear")), *clearTalks = new QPushButton(tr("Clear"));

  usb_->setToolTip(tr("Without it the board needs a supply at 5V/VIN or 3V3, for example a battery."));
  auto *top = new QHBoxLayout;
  top->addWidget(boards_);
  top->addWidget(file_, 1);
  top->addWidget(usb_);
  top->addWidget(choose_);
  top->addWidget(open_);
  auto *bottom = new QHBoxLayout;
  bottom->addWidget(input_, 1);
  bottom->addWidget(send_);
  bottom->addWidget(clear);
  auto *serial = new QWidget;
  auto *serialLayout = new QVBoxLayout(serial);
  serialLayout->addWidget(output_, 1);
  serialLayout->addLayout(bottom);
  auto *legend = new QHBoxLayout;
  legend->addWidget(new QLabel(tr("→ sent by the program   ← received   bytes as hexadecimal numbers")), 1);
  legend->addWidget(clearTalks);
  auto *wires = new QWidget;
  auto *wiresLayout = new QVBoxLayout(wires);
  wiresLayout->addWidget(talks_, 1);
  wiresLayout->addLayout(legend);
  for (QLayout *page : std::initializer_list<QLayout *>{serialLayout, wiresLayout}) page->setContentsMargins(4, 4, 4, 4);
  tabs_->addTab(serial, tr("Serial monitor"));
  tabs_->addTab(wires, tr("Messages on the wires"));
  tabs_->addTab(new StoredData(editor_, simulation_), tr("Stored data"));
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(6, 6, 6, 6);
  layout->addLayout(top);
  layout->addWidget(message_);
  layout->addWidget(tabs_, 1);

  connect(boards_, &QComboBox::activated, this, [this] { showBoard(boards_->currentData().toUInt()); });
  connect(usb_, &QCheckBox::clicked, this, [this](bool plugged) { emit usbRequested(board_, plugged); });
  connect(choose_, &QPushButton::clicked, this, [this] { emit chooseRequested(board_); });
  connect(open_, &QPushButton::clicked, this, [this] { emit openRequested(board_, 0, {}); });
  connect(message_, &QLabel::linkActivated, this, [this](const QString &link) { emit openRequested(board_, link.section(' ', 0, 0).toInt(), link.section(' ', 1)); }); // line and file
  connect(input_, &QLineEdit::returnPressed, this, &BoardPanel::send);
  connect(send_, &QPushButton::clicked, this, &BoardPanel::send);
  connect(clear, &QPushButton::clicked, this, [this] {
    if (const Simulation::Program *program = simulation_.program(board_)) shown_ = program->sent;
    output_->clear();
  });
  connect(clearTalks, &QPushButton::clicked, this, [this] {
    if (const Simulation::Program *program = simulation_.program(board_)) shownTalks_ = program->talked;
    shownEnd_ = std::numeric_limits<std::int64_t>::max(); // what the last one still gets is not shown
    talks_->clear();
  });
  connect(tabs_, &QTabWidget::currentChanged, this, &BoardPanel::updateTalks);
  connect(&editor_, &Editor::documentChanged, this, &BoardPanel::updateBoards);
  connect(&simulation_, &Simulation::valuesChanged, this, [this] {
    updateState();
    updateOutput();
    updateTalks();
  });
  updateBoards();
}

void BoardPanel::showBoard(io::ItemId board) {
  if (board != board_) {
    board_ = board;
    shown_ = 0;
    output_->clear();
    decoder_.resetState();
    shownTalks_ = 0;
    talks_->clear();
  }
  boards_->setCurrentIndex(boards_->findData(board_));
  updateState();
  updateOutput();
  updateTalks();
}

void BoardPanel::updateBoards() {
  std::vector<std::pair<io::ItemId, QString>> found;
  for (const auto &[id, component] : editor_.document().components) {
    if (!io::findBoard(component.type)) continue;
    const QString type = QCoreApplication::translate("Symbols", findSymbol(component.type)->name);
    found.emplace_back(id, component.label.empty() ? type : QString::fromStdString(component.label));
  }
  boards_->clear();
  for (const auto &[id, name] : found) boards_->addItem(name, id);
  boards_->setVisible(!found.empty());
  boards_->setEnabled(found.size() > 1);
  const bool there = std::any_of(found.begin(), found.end(), [this](const auto &b) { return b.first == board_; });
  showBoard(there ? board_ : found.empty() ? 0 : found.front().first);
}

void BoardPanel::updateState() {
  const Simulation::Program *program = simulation_.program(board_);
  for (QWidget *w : std::initializer_list<QWidget *>{choose_, open_, input_, send_}) w->setEnabled(program != nullptr);
  const auto component = editor_.document().components.find(board_);
  const bool isBoard = component != editor_.document().components.end() && io::findBoard(component->second.type);
  usb_->setVisible(isBoard);
  if (isBoard) usb_->setChecked(component->second.values.empty() || component->second.values[0] > 0.5);
  const auto setText = [](auto *widget, const QString &text) {
    if (widget->text() != text) widget->setText(text); // this runs for every frame
  };
  const auto say = [&](const QString &text, const char *background) {
    setText(message_, text);
    const QString style = QString("background: %1; color: black; padding: 5px;").arg(background);
    if (message_->styleSheet() != style) message_->setStyleSheet(style);
    message_->setVisible(!text.isEmpty());
  };
  if (!program) {
    setText(file_, tr("Place a board from the list: Boards with a program."));
    file_->setToolTip({});
    setText(open_, tr("Open in VS Code"));
    say({}, "transparent");
    return;
  }
  const bool empty = program->text.empty() && program->file.empty();
  const QString path = QString::fromStdString(program->file);
  setText(file_, empty ? tr("No program yet") : path.isEmpty() ? tr("Program: saved in this project") : tr("Program: %1").arg(QFileInfo(path).fileName()));
  file_->setToolTip(QDir::toNativeSeparators(path));
  setText(open_, empty ? tr("Write one in VS Code...") : path.isEmpty() ? tr("Edit in VS Code...") : tr("Open in VS Code"));

  const auto lineOf = [&](const mcu::Message &m) {
    const QString text = QString::fromStdString(m.text).toHtmlEscaped();
    if (m.line <= 0) return text;
    const QString file = QString::fromStdString(m.file).toHtmlEscaped();
    const QString place = file.isEmpty() ? tr("Line %1").arg(m.line) : tr("%1, line %2").arg(file).arg(m.line);
    return "<a href='" + QString::number(m.line) + (file.isEmpty() ? QString() : ' ' + file) + "' style='color: #0B4F9E'>" + place + "</a>: " + text;
  };
  if (const auto error = simulation_.programError(board_)) {
    const bool stopped = program->errors.empty();
    say((stopped ? tr("⚠ The program stopped. %1") : tr("⚠ The program does not start. %1")).arg(lineOf(*error)), "#FFC8B8");
    return;
  }
  QStringList notes;
  if (files_.missing(board_)) notes << tr("⚠ The file cannot be read. The last version of the program is used.");
  for (const mcu::Message &note : simulation_.programNotes(board_)) notes << "⚠ " + lineOf(note);
  if (empty) notes << tr("Choose an .ino file, or write one in VS Code. Each time you save it there, the board starts with the new program.");
  say(notes.join("<br>"), empty ? "#CFE6FA" : "#FFE860");
}

void BoardPanel::updateOutput() {
  const Simulation::Program *program = simulation_.program(board_);
  if (!program || program->sent == shown_) return;
  const std::string &all = program->output;
  if (program->sent < shown_) { // it started again
    output_->clear();
    decoder_.resetState();
    shown_ = 0;
  }
  const std::uint64_t missing = std::min<std::uint64_t>(program->sent - shown_, all.size());
  shown_ = program->sent;
  const QByteArrayView bytes(all.data() + (all.size() - missing), static_cast<qsizetype>(missing));
  append(*output_, QString(decoder_.decode(bytes)).remove('\r'));
}

void BoardPanel::updateTalks() {
  const Simulation::Program *program = simulation_.program(board_);
  if (!program || tabs_->currentWidget() != talks_->parentWidget()) return; // nobody sees it
  if (program->talked < shownTalks_) { // it started again
    talks_->clear();
    shownTalks_ = 0;
  }
  if (program->talks.empty()) return;
  const mcu::Talk &last = program->talks.back();
  if (program->talked == shownTalks_ && last.end <= shownEnd_) return;
  // The last line that is there can have grown.
  const bool cleared = talks_->document()->isEmpty(), grown = !cleared && shownTalks_ > 0;
  std::uint64_t missing = program->talked - shownTalks_ + (grown ? 1 : 0);
  const bool gap = missing > program->talks.size();
  missing = std::min<std::uint64_t>(missing, program->talks.size());
  QStringList lines;
  for (auto talk = program->talks.end() - static_cast<std::ptrdiff_t>(missing); talk != program->talks.end(); ++talk) lines << described(*talk);
  if (gap && !cleared) lines.prepend("...");
  append(*talks_, (gap && grown ? "\n" : "") + lines.join('\n'), grown && !gap);
  shownTalks_ = program->talked;
  shownEnd_ = last.end;
}

void BoardPanel::send() {
  if (input_->text().isEmpty()) return;
  simulation_.sendToProgram(board_, input_->text().toStdString() + '\n');
  input_->clear();
}

} // namespace app
