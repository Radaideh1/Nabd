// SPDX-License-Identifier: GPL-3.0-or-later
#include "value_dialog.h"

#include "analog/part_type.h"
#include "analog/value_text.h"
#include "symbols.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace app {

bool ValueDialog::handles(const std::string &type) {
  const analog::PartType *part = analog::findPartType(type);
  return part && !part->parameters.empty();
}

ValueDialog::ValueDialog(const io::Component &component, QWidget *parent)
    : QDialog(parent), type_(component.type), values_(component.values), message_(new QLabel) {
  setWindowTitle(QCoreApplication::translate("Symbols", findSymbol(type_)->name));
  auto *layout = new QFormLayout(this);
  const auto parameters = analog::findPartType(type_)->parameters;
  for (std::size_t i = 0; i < parameters.size(); ++i) {
    auto *field = new QLineEdit(QString::fromStdString(analog::formatValue(values_[i], parameters[i].unit)));
    layout->addRow(QCoreApplication::translate("Values", parameters[i].name) + ':', field);
    connect(field, &QLineEdit::textEdited, this, &ValueDialog::check);
    fields_.push_back(field);
  }
  for (const analog::Parameter &p : parameters)
    if (*p.note) {
      auto *note = new QLabel(QCoreApplication::translate("Values", p.note));
      note->setWordWrap(true);
      layout->addRow(note);
    }
  message_->setWordWrap(true);
  message_->setMinimumWidth(300);
  layout->addRow(message_);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  ok_ = buttons->button(QDialogButtonBox::Ok);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addRow(buttons);
  fields_.front()->selectAll();
  check();
}

void ValueDialog::check() {
  const auto parameters = analog::findPartType(type_)->parameters;
  QString problem;
  for (std::size_t i = 0; i < fields_.size(); ++i) {
    if (!fields_[i]->isModified()) continue; // keeps a value that has more digits than shown
    const analog::Parameter &p = parameters[i];
    const auto value = analog::parseValue(fields_[i]->text().toStdString(), p.unit);
    if (value && *value >= p.low && *value <= p.high) values_[i] = *value;
    else if (problem.isEmpty())
      problem = value ? tr("From %1 to %2.").arg(QString::fromStdString(analog::formatValue(p.low, p.unit)), QString::fromStdString(analog::formatValue(p.high, p.unit)))
                      : tr("This is not a value in %1.").arg(QString::fromUtf8(p.unit));
  }
  ok_->setEnabled(problem.isEmpty());
  message_->setText(problem.isEmpty() ? tr("For example 10k, 4.7k or 220. m is milli, k is kilo and M is mega.") : "⚠ " + problem);
}

} // namespace app
