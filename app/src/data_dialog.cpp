// SPDX-License-Identifier: GPL-3.0-or-later
#include "data_dialog.h"

#include "core/instrument_components.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace app {
namespace {

constexpr int kHexColumn = 8;
constexpr int kValueRole = Qt::UserRole; // of the item in the last column

QString hex(unsigned value) { return QString("%1").arg(value, 2, 16, QChar('0')).toUpper(); }

} // namespace

bool DataDialog::handles(const std::string &type) { return type == "rom" || type == "sequencer"; }

DataDialog::DataDialog(const io::Component &component, QWidget *parent)
    : QDialog(parent), fixed_(component.type == "rom"), table_(new QTableWidget(0, 9)), count_(new QSpinBox), text_(new QLineEdit) {
  setWindowTitle(fixed_ ? tr("Contents of the ROM") : tr("Data of the sequencer"));
  auto *layout = new QVBoxLayout(this);
  auto *help = new QLabel(tr("Click a bit to change it, or type a hexadecimal number in the last column."));
  help->setWordWrap(true);
  layout->addWidget(help);

  QStringList names;
  for (int bit = 7; bit >= 0; --bit) names << (fixed_ ? QString("D%1") : QString("Q%1")).arg(bit);
  table_->setHorizontalHeaderLabels(names << tr("Hex"));
  table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table_->horizontalHeader()->setMinimumSectionSize(30);
  table_->setSelectionMode(QAbstractItemView::SingleSelection);
  table_->setAccessibleName(windowTitle());
  layout->addWidget(table_, 1);

  auto *row = new QHBoxLayout;
  auto *countLabel = new QLabel(tr("&Number of values:"));
  countLabel->setBuddy(count_);
  count_->setRange(1, static_cast<int>(core::kMaxData));
  row->addWidget(countLabel);
  row->addWidget(count_);
  countLabel->setVisible(!fixed_);
  count_->setVisible(!fixed_);
  text_->setPlaceholderText(tr("Text"));
  text_->setAccessibleName(tr("Text"));
  text_->setMaxLength(static_cast<int>(fixed_ ? core::kRomBytes : core::kMaxData));
  row->addWidget(text_, 1);
  auto *fill = new QPushButton(tr("&Fill with text"));
  fill->setAutoDefault(false);
  fill->setToolTip(tr("Writes the letters as ASCII codes, for the ASCII display"));
  row->addWidget(fill);
  layout->addLayout(row);

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  const auto &before = component.params.data;
  setRows(fixed_ ? static_cast<int>(core::kRomBytes) : std::max(1, static_cast<int>(before.size())));
  for (std::size_t i = 0; i < before.size(); ++i) setByte(static_cast<int>(i), before[i]);
  count_->setValue(table_->rowCount());
  connect(count_, &QSpinBox::valueChanged, this, &DataDialog::setRows);
  connect(fill, &QPushButton::clicked, this, &DataDialog::fillWithText);
  connect(table_, &QTableWidget::cellClicked, this, &DataDialog::toggle);
  connect(table_, &QTableWidget::cellActivated, this, &DataDialog::toggle);
  connect(table_, &QTableWidget::itemChanged, this, &DataDialog::hexEdited);
  resize(440, 480);
}

void DataDialog::setRows(int count) {
  const QSignalBlocker quiet(table_);
  const int before = table_->rowCount();
  table_->setRowCount(count);
  for (int row = before; row < count; ++row) {
    for (int column = 0; column <= kHexColumn; ++column) {
      auto *item = new QTableWidgetItem;
      item->setTextAlignment(Qt::AlignCenter);
      if (column != kHexColumn) item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      table_->setItem(row, column, item);
    }
    table_->setVerticalHeaderItem(row, new QTableWidgetItem(hex(static_cast<unsigned>(row))));
    setByte(row, 0);
  }
}

void DataDialog::setByte(int row, unsigned value) {
  const QSignalBlocker quiet(table_);
  for (int column = 0; column < kHexColumn; ++column) {
    const bool one = (value >> (7 - column) & 1) != 0;
    QTableWidgetItem *item = table_->item(row, column);
    item->setText(one ? "1" : "0");
    QFont font = table_->font();
    font.setBold(one);
    item->setFont(font);
  }
  table_->item(row, kHexColumn)->setText(hex(value));
  table_->item(row, kHexColumn)->setData(kValueRole, value);
}

unsigned DataDialog::byte(int row) const { return table_->item(row, kHexColumn)->data(kValueRole).toUInt(); }

void DataDialog::toggle(int row, int column) {
  if (column < kHexColumn) setByte(row, byte(row) ^ (1u << (7 - column)));
}

void DataDialog::hexEdited(QTableWidgetItem *item) {
  if (item->column() != kHexColumn) return;
  bool valid = false;
  const unsigned value = item->text().trimmed().toUInt(&valid, 16);
  setByte(item->row(), valid && value < 256 ? value : byte(item->row())); // or back to the old one
}

void DataDialog::fillWithText() {
  const QByteArray text = text_->text().toLatin1();
  if (text.isEmpty()) return;
  if (!fixed_) count_->setValue(static_cast<int>(text.size()));
  for (int row = 0; row < table_->rowCount(); ++row) setByte(row, row < text.size() ? static_cast<unsigned char>(text[row]) : 0);
}

std::vector<std::uint8_t> DataDialog::bytes() const {
  std::vector<std::uint8_t> list;
  for (int row = 0; row < table_->rowCount(); ++row) list.push_back(static_cast<std::uint8_t>(byte(row)));
  // The rest of a ROM is 0 anyway.
  while (fixed_ && !list.empty() && list.back() == 0) list.pop_back();
  return list;
}

} // namespace app
