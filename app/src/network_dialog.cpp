// SPDX-License-Identifier: GPL-3.0-or-later
#include "network_dialog.h"

#include "analog/part_type.h"
#include "analog/value_text.h"
#include "io/wireless.h"
#include "symbols.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>

#include <memory>

namespace app {
namespace {

QString translated(std::string_view text) { return QCoreApplication::translate("Network", std::string(text).c_str()); }

} // namespace

bool NetworkDialog::handles(const std::string &type) { return io::findNetworkPart(type) != nullptr; }

NetworkDialog::NetworkDialog(const io::Component &component, QWidget *parent)
    : QDialog(parent), type_(component.type), texts_(component.texts), values_(component.values), message_(new QLabel) {
  setWindowTitle(QCoreApplication::translate("Symbols", findSymbol(type_)->name));
  const io::NetworkPart &part = *io::findNetworkPart(type_);
  auto *layout = new QFormLayout(this);
  for (const io::NetworkPart::Text &t : part.texts) {
    const std::string key(t.key);
    const auto now = texts_.try_emplace(key, t.standard).first;
    auto *field = new QLineEdit(QString::fromStdString(now->second));
    field->setObjectName(QString::fromStdString(key));
    field->setMaxLength(200);
    field->setMinimumWidth(260);
    layout->addRow(translated(t.name) + ':', field);
    if (!t.note.empty()) {
      auto *note = new QLabel(translated(t.note));
      note->setTextFormat(Qt::PlainText);
      note->setEnabled(false);
      layout->addRow(QString(), note);
    }
    connect(field, &QLineEdit::textEdited, this, &NetworkDialog::check);
    fields_[key] = field;
  }
  const auto parameters = analog::findPartType(type_)->parameters;
  for (std::size_t i = 0; i < parameters.size(); ++i) {
    const analog::Parameter &p = parameters[i];
    const QString name = QCoreApplication::translate("Values", p.name);
    if (type_ == "router") {
      auto *box = new QCheckBox(tr("%1: boards can ask for the date and time").arg(name));
      box->setChecked(values_[i] >= 0.5);
      layout->addRow(QString(), box);
      connect(box, &QCheckBox::toggled, this, &NetworkDialog::check);
      boxes_[i] = box;
    } else {
      auto *field = new QLineEdit(QString::fromStdString(analog::formatValue(values_[i], p.unit)));
      field->setObjectName(p.name);
      layout->addRow(name + ':', field);
      connect(field, &QLineEdit::textEdited, this, &NetworkDialog::check);
      numbers_[i] = field;
    }
  }
  if (part.hasPages) addPages(*layout);
  message_->setWordWrap(true);
  layout->addRow(message_);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  ok_ = buttons->button(QDialogButtonBox::Ok);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addRow(buttons);
  fields_.at(std::string(part.texts.front().key))->selectAll();
  check();
}

void NetworkDialog::addPages(QFormLayout &layout) {
  pages_ = new QListWidget;
  pages_->setObjectName("pages");
  pages_->setAccessibleName(tr("Pages"));
  pages_->setMaximumHeight(90);
  page_ = new QPlainTextEdit;
  page_->setObjectName("page");
  page_->setAccessibleName(tr("What is on the page"));
  page_->setPlaceholderText(tr("What is on the page: a text, HTML or JSON"));
  page_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  auto *path = new QLineEdit;
  path->setObjectName("path");
  path->setPlaceholderText(tr("Another page, for example /weather"));
  auto *add = new QPushButton(tr("&Add"));
  add->setAutoDefault(false);
  remove_ = new QPushButton(tr("&Remove"));
  remove_->setAutoDefault(false);
  auto *row = new QHBoxLayout;
  row->addWidget(path, 1);
  row->addWidget(add);
  row->addWidget(remove_);
  layout.addRow(tr("Pages:"), pages_);
  layout.addRow(QString(), row);
  layout.addRow(QString(), page_);
  auto *note = new QLabel(tr("What a board sends with POST or PUT is kept under its path until the simulation starts again."));
  note->setWordWrap(true);
  note->setEnabled(false);
  layout.addRow(QString(), note);
  for (const auto &[key, text] : texts_)
    if (io::isPagePath(key)) pages_->addItem(QString::fromStdString(key));
  connect(pages_, &QListWidget::currentRowChanged, this, &NetworkDialog::showPage);
  connect(page_, &QPlainTextEdit::textChanged, this, &NetworkDialog::check);
  connect(remove_, &QPushButton::clicked, this, [this] {
    const std::unique_ptr<QListWidgetItem> item(pages_->takeItem(pages_->currentRow()));
    if (item) texts_.erase(item->text().toStdString());
    showPage();
  });
  const auto addPage = [this, path] {
    QString wanted = path->text().trimmed();
    if (!wanted.startsWith('/')) wanted.prepend('/');
    if (!io::isPagePath(wanted.toStdString()) || pages_->count() >= static_cast<int>(io::kMaxPages)) return path->selectAll();
    const auto found = pages_->findItems(wanted, Qt::MatchExactly);
    if (found.empty()) {
      texts_[wanted.toStdString()];
      pages_->addItem(wanted);
    }
    pages_->setCurrentItem(found.empty() ? pages_->item(pages_->count() - 1) : found.front());
    path->clear();
    page_->setFocus();
  };
  connect(add, &QPushButton::clicked, this, addPage);
  pages_->setCurrentRow(0);
  if (pages_->count() == 0) showPage();
}

void NetworkDialog::showPage() {
  const QListWidgetItem *item = pages_->currentItem();
  const QSignalBlocker quiet(page_);
  page_->setPlainText(item ? QString::fromStdString(texts_[item->text().toStdString()]) : QString());
  page_->setEnabled(item != nullptr);
  remove_->setEnabled(item != nullptr);
}

void NetworkDialog::check() {
  QString problem;
  const auto blame = [&problem](const QString &text) {
    if (problem.isEmpty()) problem = text;
  };
  for (const auto &[key, field] : fields_) {
    // Spaces at the ends cannot be seen, and nothing would work.
    texts_[key] = (key == "password" || key == "on" || key == "off" ? field->text() : field->text().trimmed()).toStdString();
    if (key == "name" && texts_[key].empty()) blame(tr("It needs a name."));
    if (key == "topic" && texts_[key].empty()) blame(tr("It needs a topic."));
    if (key == "topic" && (type_ == "dash_switch" || type_ == "dash_slider") && field->text().contains(QRegularExpression("[+#]"))) blame(tr("+ and # stand for many topics. A message needs a single one."));
  }
  if (type_ == "router") {
    if (const qsizetype length = fields_.at("password")->text().toUtf8().size(); length > 0 && length < 8) blame(tr("A Wi-Fi password has at least 8 letters. Leave it empty for an open Wi-Fi."));
    if (fields_.at("name")->text().toUtf8().size() > 32) blame(tr("The name of a Wi-Fi has 32 letters at most."));
  }
  const auto parameters = analog::findPartType(type_)->parameters;
  for (const auto &[i, box] : boxes_) values_[i] = box->isChecked() ? 1 : 0;
  for (const auto &[i, field] : numbers_) {
    if (!field->isModified()) continue; // keeps a value that has more digits than shown
    const analog::Parameter &p = parameters[i];
    const auto value = analog::parseValue(field->text().toStdString(), p.unit);
    if (value && *value >= p.low && *value <= p.high) values_[i] = *value;
    else blame(value ? tr("From %1 to %2.").arg(QString::fromStdString(analog::formatValue(p.low, p.unit)), QString::fromStdString(analog::formatValue(p.high, p.unit))) : tr("This is not a number."));
  }
  if (values_.size() == 2 && values_[0] >= values_[1]) blame(tr("The lowest value has to be below the highest."));
  if (page_ && pages_->currentItem()) {
    const std::string text = page_->toPlainText().toStdString();
    if (text.size() > io::kMaxTextBytes) blame(tr("This page is too long."));
    else texts_[pages_->currentItem()->text().toStdString()] = text;
  }
  ok_->setEnabled(problem.isEmpty());
  message_->setText(problem.isEmpty() ? QString() : "⚠ " + problem);
}

} // namespace app
