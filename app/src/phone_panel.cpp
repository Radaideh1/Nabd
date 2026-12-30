// SPDX-License-Identifier: GPL-3.0-or-later
#include "phone_panel.h"

#include "simulation.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace app {
namespace {

// Text as it is, anything else as numbers.
QString shown(const std::string &bytes) {
  for (const char c : bytes)
    if (static_cast<unsigned char>(c) < ' ' && c != '\n' && c != '\r' && c != '\t') return QString::fromLatin1(QByteArray::fromStdString(bytes).toHex(' '));
  return QString::fromStdString(bytes);
}

// Fills a list again only when something changed, so that the choice stays.
void fill(QListWidget &list, const QStringList &lines, const QList<uint> &keys) {
  bool same = list.count() == lines.size();
  for (int i = 0; same && i < list.count(); ++i) same = list.item(i)->text() == lines[i] && list.item(i)->data(Qt::UserRole).toUInt() == keys[i];
  if (same) return;
  const int row = list.currentRow();
  list.clear();
  for (int i = 0; i < lines.size(); ++i) {
    auto *item = new QListWidgetItem(lines[i], &list);
    item->setData(Qt::UserRole, keys[i]);
  }
  if (!lines.isEmpty()) list.setCurrentRow(std::clamp(row, 0, static_cast<int>(lines.size()) - 1));
}

} // namespace

PhonePanel::PhonePanel(Simulation &simulation, QWidget *parent)
    : QWidget(parent), simulation_(simulation), devices_(new QListWidget), values_(new QListWidget), connect_(new QPushButton), write_(new QPushButton(tr("Write"))), text_(new QLineEdit), state_(new QLabel) {
  devices_->setObjectName("phoneDevices");
  devices_->setAccessibleName(tr("Boards that offer Bluetooth"));
  values_->setObjectName("phoneValues");
  values_->setAccessibleName(tr("Values of the connected board"));
  text_->setObjectName("phoneText");
  text_->setAccessibleName(tr("New value"));
  text_->setPlaceholderText(tr("New value for the chosen line"));
  connect_->setObjectName("phoneConnect");
  write_->setObjectName("phoneWrite");
  state_->setWordWrap(true);
  state_->setTextFormat(Qt::PlainText);

  auto *found = new QVBoxLayout;
  found->addWidget(devices_, 1);
  found->addWidget(connect_);
  auto *row = new QHBoxLayout;
  row->addWidget(text_, 1);
  row->addWidget(write_);
  auto *right = new QVBoxLayout;
  right->addWidget(values_, 1);
  right->addLayout(row);
  auto *middle = new QHBoxLayout;
  middle->addLayout(found, 1);
  middle->addLayout(right, 2);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(4, 4, 4, 4);
  layout->addLayout(middle, 1);
  layout->addWidget(state_);

  connect(connect_, &QPushButton::clicked, this, &PhonePanel::connectOrLeave);
  connect(write_, &QPushButton::clicked, this, &PhonePanel::write);
  connect(text_, &QLineEdit::returnPressed, this, &PhonePanel::write);
  connect(values_, &QListWidget::currentRowChanged, this, &PhonePanel::refresh);
  refresh();
}

void PhonePanel::refresh() {
  const net::Bluetooth &ble = simulation_.network().bluetooth();
  const net::Bluetooth::Id peer = ble.peer(net::Bluetooth::kPhone);
  QStringList names, lines;
  QList<uint> ids, numbers;
  for (const net::Bluetooth::Id id : peer != 0 ? std::vector{peer} : ble.advertising()) {
    names << QString::fromStdString(ble.server(id) ? ble.server(id)->name : std::string());
    ids << id;
  }
  fill(*devices_, names, ids);
  const net::Bluetooth::Server *server = peer != 0 ? ble.server(peer) : nullptr;
  if (server)
    for (std::size_t i = 0; i < server->values.size(); ++i) {
      const net::Bluetooth::Value &v = server->values[i];
      lines << QString::fromStdString(v.uuid) + ":  " + ((v.properties & net::Bluetooth::kRead) != 0 ? shown(v.bytes) : tr("(cannot be read)"));
      numbers << static_cast<uint>(i);
    }
  fill(*values_, lines, numbers);
  const int row = values_->currentRow();
  const bool writable = server && row >= 0 && (server->values[static_cast<std::size_t>(row)].properties & (net::Bluetooth::kWrite | net::Bluetooth::kWriteQuick)) != 0;
  connect_->setText(peer != 0 ? tr("Disconnect") : tr("Connect"));
  connect_->setEnabled(peer != 0 || !names.isEmpty());
  write_->setEnabled(writable);
  text_->setEnabled(writable);
  state_->setText(peer != 0 ? tr("The phone is connected.") : names.isEmpty() ? tr("No board offers itself. A program does that with BLEDevice::startAdvertising().") : tr("Choose a board and connect."));
}

void PhonePanel::connectOrLeave() {
  if (simulation_.network().bluetooth().peer(net::Bluetooth::kPhone) != 0) simulation_.phoneDisconnect();
  else if (const QListWidgetItem *item = devices_->currentItem()) simulation_.phoneConnect(item->data(Qt::UserRole).toUInt());
  refresh();
}

void PhonePanel::write() {
  if (!write_->isEnabled() || !values_->currentItem()) return;
  simulation_.phoneWrite(values_->currentRow(), text_->text().toStdString());
  refresh();
}

} // namespace app
