// SPDX-License-Identifier: GPL-3.0-or-later
#include "stored_data.h"

#include "devices/files.h"
#include "io/boards.h"
#include "io/project_file.h"
#include "mcu/flash.h"
#include "symbols.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <set>
#include <span>
#include <string>
#include <utility>

namespace app {
namespace {

constexpr std::size_t kMostText = 64 * 1024, kMostNumbers = 4 * 1024; // that are shown
constexpr int kPause = 250;                                           // milliseconds between two looks
enum Role { PartRole = Qt::UserRole, PathRole, ContentRole };

bool isReadable(std::span<const std::uint8_t> bytes) {
  if (!std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t b) { return (b >= ' ' && b != 0x7F) || b == '\n' || b == '\r' || b == '\t'; })) return false;
  return QByteArrayView(reinterpret_cast<const char *>(bytes.data()), static_cast<qsizetype>(bytes.size())).isValidUtf8();
}

// Sixteen bytes in a line, with their place and as letters. Empty lines (0xFF) are left out.
QString numbersOf(std::span<const std::uint8_t> bytes) {
  QStringList lines;
  bool gap = false;
  for (std::size_t at = 0; at < bytes.size(); at += 16) {
    const auto row = bytes.subspan(at, std::min<std::size_t>(16, bytes.size() - at));
    if (std::all_of(row.begin(), row.end(), [](std::uint8_t b) { return b == 0xFF; })) {
      gap = true;
      continue;
    }
    if (std::exchange(gap, false)) lines << "...";
    if (static_cast<std::size_t>(lines.size()) > kMostNumbers / 16) return lines.join('\n') + "\n...";
    QString line = QString("%1 ").arg(at, 5, 16, QLatin1Char('0')).toUpper(), letters;
    for (const std::uint8_t b : row) line += QString(" %1").arg(b, 2, 16, QLatin1Char('0')).toUpper(), letters += b >= ' ' && b < 0x7F ? QChar(b) : QChar('.');
    lines << line.leftJustified(56) + letters;
  }
  if (lines.isEmpty()) return StoredData::tr("Empty: all bytes are FF.");
  return lines.join('\n');
}
QString contentOf(std::span<const std::uint8_t> bytes) {
  if (!isReadable(bytes)) return numbersOf(bytes);
  const QString text = QString::fromUtf8(reinterpret_cast<const char *>(bytes.data()), static_cast<qsizetype>(std::min(bytes.size(), kMostText))).remove('\r');
  return bytes.size() > kMostText ? text + StoredData::tr("\n... %1 bytes").arg(bytes.size()) : text;
}
QString sizeOf(std::size_t bytes) { return bytes < 10240 ? StoredData::tr("%1 bytes").arg(bytes) : StoredData::tr("%1 KB").arg(bytes / 1024); }

QString valueOf(const mcu::Flash::Value &v) {
  using Kind = mcu::Flash::Kind;
  if (v.kind == Kind::Text) return '"' + contentOf(v.bytes) + '"';
  if (v.kind == Kind::Bytes) return sizeOf(v.bytes.size());
  std::uint64_t raw = 0;
  for (std::size_t i = v.bytes.size(); i-- > 0;) raw = raw << 8 | v.bytes[i];
  if (static_cast<int>(v.kind) % 2 == 1) return QString::number(raw);
  const int unused = 64 - 8 * static_cast<int>(v.bytes.size());
  return QString::number(static_cast<std::int64_t>(raw << unused) >> unused);
}

} // namespace

StoredData::StoredData(Editor &editor, Simulation &simulation, QWidget *parent)
    : QWidget(parent), editor_(editor), simulation_(simulation), all_(new QTreeWidget), content_(new QPlainTextEdit), erase_(new QPushButton(tr("Erase..."))) {
  all_->setObjectName("stored");
  all_->setAccessibleName(tr("Files and values"));
  all_->setColumnCount(2);
  all_->setHeaderLabels({tr("Name"), tr("Value or size")});
  all_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  content_->setObjectName("content");
  content_->setAccessibleName(tr("Content"));
  content_->setReadOnly(true);
  content_->setLineWrapMode(QPlainTextEdit::NoWrap);
  content_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  content_->setPlaceholderText(tr("Values of Preferences and EEPROM, files on an SD card and what is in memory chips appear here. They stay after a reset, and in the project when you save it."));
  erase_->setObjectName("erase");
  erase_->setToolTip(tr("Erase everything that the chosen part keeps"));

  auto *split = new QSplitter;
  split->addWidget(all_);
  split->addWidget(content_);
  split->setStretchFactor(0, 2);
  split->setStretchFactor(1, 3);
  auto *bottom = new QHBoxLayout;
  bottom->addStretch(1);
  bottom->addWidget(erase_);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(4, 4, 4, 4);
  layout->addWidget(split, 1);
  layout->addLayout(bottom);

  connect(all_, &QTreeWidget::currentItemChanged, this, &StoredData::showChosen);
  connect(erase_, &QPushButton::clicked, this, &StoredData::eraseChosen);
  const auto look = [this] {
    if (isVisible() && (!last_.isValid() || last_.elapsed() >= kPause)) update();
  };
  connect(&simulation_, &Simulation::valuesChanged, this, look);
  connect(&editor_, &Editor::documentChanged, this, [this] {
    if (isVisible()) update();
  });
  showChosen();
}

void StoredData::showEvent(QShowEvent *event) {
  QWidget::showEvent(event);
  update();
}

io::ItemId StoredData::chosenPart() const {
  const QTreeWidgetItem *item = all_->currentItem();
  return item ? item->data(0, PartRole).toUInt() : 0;
}

void StoredData::update() {
  last_.start();
  std::map<io::ItemId, Part> next;
  for (const auto &[id, component] : editor_.document().components) {
    if (!io::keepsMemory(component.type)) continue;
    const QString type = QCoreApplication::translate("Symbols", findSymbol(component.type)->name);
    next[id] = {component.label.empty() ? type : QString::fromStdString(component.label), simulation_.memory(id)};
  }
  if (next == shown_ && all_->topLevelItemCount() == static_cast<int>(next.size())) return;
  shown_ = std::move(next);

  // The same place is chosen again, and closed folders stay closed.
  const io::ItemId part = chosenPart();
  const QString path = all_->currentItem() ? all_->currentItem()->data(0, PathRole).toString() : QString();
  std::set<std::pair<io::ItemId, QString>> closed;
  for (QTreeWidgetItemIterator i(all_); *i; ++i)
    if ((*i)->childCount() > 0 && !(*i)->isExpanded()) closed.insert({(*i)->data(0, PartRole).toUInt(), (*i)->data(0, PathRole).toString()});
  const int place = content_->verticalScrollBar()->value();
  const bool atEnd = place > 0 && place == content_->verticalScrollBar()->maximum();
  const QSignalBlocker quiet(all_);
  all_->clear();
  QTreeWidgetItem *chosen = nullptr;
  const auto add = [&](QTreeWidgetItem *parent, io::ItemId id, const QString &where, const QString &name, const QString &value, const QString &content) {
    auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(all_);
    item->setText(0, name), item->setText(1, value);
    item->setData(0, PartRole, id), item->setData(0, PathRole, where), item->setData(0, ContentRole, content);
    if (id == part && where == path) chosen = item;
    return item;
  };
  for (const auto &[id, shown] : shown_) {
    const std::string &type = editor_.document().components.at(id).type;
    QTreeWidgetItem *top = nullptr;
    if (io::findBoard(type)) {
      const mcu::Flash flash = mcu::Flash::from(shown.bytes);
      top = add(nullptr, id, {}, shown.name, flash.spaces.empty() ? tr("empty") : tr("%1 of %2 places").arg(flash.used()).arg(mcu::Flash::kEntries), {});
      for (const auto &[space, values] : flash.spaces) {
        const QString in = QString::fromStdString(space);
        QTreeWidgetItem *folder = add(top, id, in, in, {}, {});
        for (const auto &[name, value] : values) add(folder, id, in + '/' + QString::fromStdString(name), QString::fromStdString(name), valueOf(value), value.kind >= mcu::Flash::Kind::Text ? contentOf(value.bytes) : valueOf(value));
      }
    } else if (type == "sdcard") {
      const devices::Files files = devices::Files::from(shown.bytes);
      top = add(nullptr, id, {}, shown.name, files.all().empty() ? tr("empty") : sizeOf(files.used()), {});
      std::map<std::string, QTreeWidgetItem *, devices::Files::Less> folders;
      for (const auto &[name, entry] : files.all()) { // a folder comes before what is in it
        const std::size_t cut = name.rfind('/');
        const auto parent = folders.find(name.substr(0, cut));
        QTreeWidgetItem *item = add(parent == folders.end() ? top : parent->second, id, QString::fromStdString(name), QString::fromStdString(name.substr(cut + 1)) + (entry.isFolder ? "/" : ""), entry.isFolder ? QString() : sizeOf(entry.data.size()), entry.isFolder ? QString() : contentOf(entry.data));
        if (entry.isFolder) folders[name] = item;
      }
    } else {
      top = add(nullptr, id, {}, shown.name, shown.bytes.empty() ? tr("empty") : tr("in use"), numbersOf(shown.bytes));
    }
    all_->expandItem(top);
  }
  for (QTreeWidgetItemIterator i(all_); *i; ++i) (*i)->setExpanded(!closed.contains({(*i)->data(0, PartRole).toUInt(), (*i)->data(0, PathRole).toString()}));
  all_->setCurrentItem(chosen ? chosen : all_->topLevelItem(0));
  showChosen();
  if (chosen) content_->verticalScrollBar()->setValue(atEnd ? content_->verticalScrollBar()->maximum() : place);
}

void StoredData::showChosen() {
  const QTreeWidgetItem *item = all_->currentItem();
  const QString text = item ? item->data(0, ContentRole).toString() : QString();
  if (content_->toPlainText() != text) content_->setPlainText(text);
  const auto part = shown_.find(chosenPart());
  erase_->setEnabled(part != shown_.end() && !part->second.bytes.empty());
}

void StoredData::eraseChosen() {
  const io::ItemId part = chosenPart();
  const auto it = shown_.find(part);
  if (it == shown_.end()) return;
  if (QMessageBox::question(this, tr("Erase"), tr("Erase everything that \"%1\" keeps? This cannot be undone.").arg(it->second.name), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
  simulation_.erase(part);
  update();
}

} // namespace app
