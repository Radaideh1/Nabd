// SPDX-License-Identifier: GPL-3.0-or-later
#include "power_dialog.h"

#include "analog/value_text.h"
#include "editor.h"
#include "simulation.h"
#include "symbols.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QTimer>
#include <QVBoxLayout>

namespace app {

PowerDialog::PowerDialog(const Editor &editor, const Simulation &simulation, QWidget *parent)
    : QDialog(parent), editor_(editor), simulation_(simulation), text_(new QPlainTextEdit) {
  setWindowTitle(tr("Power report"));
  text_->setReadOnly(true);
  text_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  text_->setLineWrapMode(QPlainTextEdit::NoWrap);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
  auto *layout = new QVBoxLayout(this);
  layout->addWidget(text_);
  layout->addWidget(buttons);
  resize(520, 420);
  auto *timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, [this] {
    if (isVisible()) refresh();
  });
  timer->start(500);
}

void PowerDialog::refresh() {
  const io::PowerMeter &meter = simulation_.power();
  const auto name = [this](io::ItemId item) {
    const auto it = editor_.document().components.find(item);
    if (it == editor_.document().components.end()) return QString();
    if (!it->second.label.empty()) return QString::fromStdString(it->second.label);
    const Symbol *symbol = findSymbol(it->second.type);
    return symbol ? QCoreApplication::translate("Symbols", symbol->name) : QString::fromStdString(it->second.type);
  };
  const auto amperes = [](double value) { return QString::fromStdString(analog::formatValue(value, "A")); };
  const auto time = [](double hours) {
    if (hours < 1) return tr("%1 minutes").arg(hours * 60, 0, 'f', 0);
    if (hours < 72) return tr("%1 hours").arg(hours, 0, 'f', 1);
    return tr("%1 days").arg(hours / 24, 0, 'f', 0);
  };
  QString text;
  if (meter.uses().empty() && meter.batteries().empty()) {
    text = tr("Nothing is measured yet. Run the simulation.");
  } else {
    text = tr("Mean values over %1 s of simulated time. Reset starts again.").arg(meter.seconds(), 0, 'f', 1) + "\n";
    for (const io::PowerMeter::Battery &b : meter.batteries()) {
      text += "\n" + name(b.item) + "\n";
      if (b.amperes < -1e-6) {
        text += "  " + tr("is charged with %1").arg(amperes(-b.amperes)) + "\n";
      } else if (b.hoursFull > 0) {
        text += "  " + tr("gives %1 on average").arg(amperes(b.amperes)) + "\n";
        text += "  " + tr("lasts %1 from full").arg(time(b.hoursFull)) + "\n";
        text += "  " + tr("lasts %1 from its %2 % of now").arg(time(b.hoursLeft)).arg(b.charge, 0, 'f', 0) + "\n";
      } else {
        text += "  " + tr("gives nothing") + "\n";
      }
    }
    text += "\n" + tr("What goes through each part on average:") + "\n";
    for (const io::PowerMeter::Use &u : meter.uses()) text += QString("  %1  %2\n").arg(amperes(u.amperes), -10).arg(name(u.item));
    text += "\n" + tr("Boards are counted with typical values at 3.3 V. A real development board takes some mA more, also while it sleeps.");
  }
  if (text != text_->toPlainText()) text_->setPlainText(text);
}

} // namespace app
