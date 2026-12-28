// SPDX-License-Identifier: GPL-3.0-or-later
#include "board_panel.h"

#include "io/boards.h"
#include "symbols.h"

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
#include <QVBoxLayout>

#include <algorithm>

namespace app {
namespace {

constexpr int kMaxLines = 2000;

} // namespace

BoardPanel::BoardPanel(Editor &editor, Simulation &simulation, ProgramFiles &files, QWidget *parent)
    : QWidget(parent), editor_(editor), simulation_(simulation), files_(files), boards_(new QComboBox), file_(new QLabel), message_(new QLabel), choose_(new QPushButton(tr("Choose program..."))),
      open_(new QPushButton), output_(new QPlainTextEdit), input_(new QLineEdit), send_(new QPushButton(tr("Send"))) {
  boards_->setAccessibleName(tr("Board"));
  boards_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  choose_->setToolTip(tr("Use a program from a file. It is loaded again whenever you save it."));
  file_->setTextInteractionFlags(Qt::NoTextInteraction);
  file_->setTextFormat(Qt::PlainText);
  file_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // a long name must not widen the window
  message_->setWordWrap(true);
  message_->setTextFormat(Qt::RichText);
  output_->setReadOnly(true);
  output_->setMaximumBlockCount(kMaxLines);
  output_->setLineWrapMode(QPlainTextEdit::NoWrap);
  output_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  output_->setAccessibleName(tr("Serial monitor"));
  output_->setPlaceholderText(tr("Serial monitor: what the program sends with Serial.print() appears here."));
  input_->setPlaceholderText(tr("Text for Serial.read()"));
  input_->setAccessibleName(tr("Text for the board"));
  auto *clear = new QPushButton(tr("Clear"));

  auto *top = new QHBoxLayout;
  top->addWidget(boards_);
  top->addWidget(file_, 1);
  top->addWidget(choose_);
  top->addWidget(open_);
  auto *bottom = new QHBoxLayout;
  bottom->addWidget(input_, 1);
  bottom->addWidget(send_);
  bottom->addWidget(clear);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(6, 6, 6, 6);
  layout->addLayout(top);
  layout->addWidget(message_);
  layout->addWidget(output_, 1);
  layout->addLayout(bottom);

  connect(boards_, &QComboBox::activated, this, [this] { showBoard(boards_->currentData().toUInt()); });
  connect(choose_, &QPushButton::clicked, this, [this] { emit chooseRequested(board_); });
  connect(open_, &QPushButton::clicked, this, [this] { emit openRequested(board_, 0); });
  connect(message_, &QLabel::linkActivated, this, [this](const QString &line) { emit openRequested(board_, line.toInt()); });
  connect(input_, &QLineEdit::returnPressed, this, &BoardPanel::send);
  connect(send_, &QPushButton::clicked, this, &BoardPanel::send);
  connect(clear, &QPushButton::clicked, this, [this] {
    if (const Simulation::Program *program = simulation_.program(board_)) shown_ = program->sent;
    output_->clear();
  });
  connect(&editor_, &Editor::documentChanged, this, &BoardPanel::updateBoards);
  connect(&simulation_, &Simulation::valuesChanged, this, [this] {
    updateState();
    updateOutput();
  });
  updateBoards();
}

void BoardPanel::showBoard(io::ItemId board) {
  if (board != board_) {
    board_ = board;
    shown_ = 0;
    output_->clear();
    decoder_.resetState();
  }
  boards_->setCurrentIndex(boards_->findData(board_));
  updateState();
  updateOutput();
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
    return m.line > 0 ? QString("<a href='%1' style='color: #0B4F9E'>%2</a>: %3").arg(m.line).arg(tr("Line %1").arg(m.line), text) : text;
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
  const QString text = QString(decoder_.decode(bytes)).remove('\r');
  // Follows the output unless the user looks at something further up.
  QScrollBar *bar = output_->verticalScrollBar();
  const bool follow = bar->value() >= bar->maximum() - 1;
  const int at = bar->value();
  QTextCursor cursor(output_->document());
  cursor.movePosition(QTextCursor::End);
  cursor.insertText(text);
  bar->setValue(follow ? bar->maximum() : at);
}

void BoardPanel::send() {
  if (input_->text().isEmpty()) return;
  simulation_.sendToProgram(board_, input_->text().toStdString() + '\n');
  input_->clear();
}

} // namespace app
