// SPDX-License-Identifier: GPL-3.0-or-later
#include "network_panel.h"

#include "phone_panel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace app {
namespace {

constexpr int kMaxLines = 2000;

QString described(const net::Message &m) {
  return QString("%1 s  %2 → %3  %4%5").arg(static_cast<double>(m.at) * 1e-9, 9, 'f', 3).arg(QString::fromStdString(m.from), QString::fromStdString(m.to), QString::fromStdString(m.text).simplified(), m.good ? "" : "  ✗");
}

// A page gets nothing but its own text: no pictures, files or other pages by itself.
class PageView : public QTextBrowser {
public:
  using QTextBrowser::QTextBrowser;
  QVariant loadResource(int, const QUrl &) override { return QByteArray(""); }
};

} // namespace

NetworkPanel::NetworkPanel(Simulation &simulation, QWidget *parent)
    : QWidget(parent), simulation_(simulation), tabs_(new QTabWidget), messages_(new QPlainTextEdit), address_(new QLineEdit), text_(new PageView), state_(new QLabel), forms_(new QWidget), formsLayout_(new QVBoxLayout(forms_)) {
  tabs_->addTab(makeMessages(), tr("Messages in the network"));
  tabs_->addTab(makeBrowser(), tr("Browser"));
  auto *phone = new PhonePanel(simulation_);
  tabs_->addTab(phone, tr("Phone (Bluetooth)"));
  connect(&simulation_, &Simulation::valuesChanged, phone, &PhonePanel::refresh);
  connect(tabs_, &QTabWidget::currentChanged, phone, &PhonePanel::refresh);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(6, 6, 6, 6);
  layout->addWidget(tabs_);
  connect(tabs_, &QTabWidget::currentChanged, this, &NetworkPanel::updateMessages);
  connect(&simulation_, &Simulation::valuesChanged, this, [this] {
    updateMessages();
    updatePage();
  });
  updatePage();
}

QWidget *NetworkPanel::makeMessages() {
  messages_->setObjectName("network");
  messages_->setAccessibleName(tr("Messages in the network"));
  messages_->setPlaceholderText(tr("What boards send through Wi-Fi, MQTT, HTTP and ESP-NOW appears here. Nothing leaves your computer: it all happens inside the simulator."));
  messages_->setReadOnly(true);
  messages_->setMaximumBlockCount(kMaxLines);
  messages_->setLineWrapMode(QPlainTextEdit::NoWrap);
  messages_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  auto *clear = new QPushButton(tr("Clear"));
  connect(clear, &QPushButton::clicked, this, [this] {
    shown_ = simulation_.network().logged();
    messages_->clear();
  });
  auto *page = new QWidget;
  auto *layout = new QHBoxLayout(page);
  layout->setContentsMargins(4, 4, 4, 4);
  layout->addWidget(messages_, 1);
  layout->addWidget(clear, 0, Qt::AlignTop);
  return page;
}

QWidget *NetworkPanel::makeBrowser() {
  address_->setObjectName("address");
  address_->setAccessibleName(tr("Address"));
  address_->setPlaceholderText(tr("Address of a board, for example 192.168.1.100, or the name of a web server"));
  text_->setObjectName("page");
  text_->setAccessibleName(tr("Page"));
  text_->setOpenLinks(false);
  // Pages are made for white paper; some choose only the color of their letters.
  text_->setStyleSheet("QTextBrowser { background: white; color: black; }");
  state_->setObjectName("state");
  state_->setWordWrap(true);
  state_->setTextFormat(Qt::PlainText);
  auto *go = new QPushButton(tr("Open"));
  auto *row = new QHBoxLayout;
  row->addWidget(address_, 1);
  row->addWidget(go);
  auto *area = new QScrollArea;
  area->setWidgetResizable(true);
  area->setWidget(forms_);
  area->setFrameShape(QFrame::NoFrame);
  area->setMinimumWidth(240);
  area->hide();
  auto *middle = new QHBoxLayout;
  middle->addWidget(text_, 2);
  middle->addWidget(area, 1);
  auto *page = new QWidget;
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(4, 4, 4, 4);
  layout->addLayout(row);
  layout->addLayout(middle, 1);
  layout->addWidget(state_);
  connect(go, &QPushButton::clicked, this, [this] { open(address_->text()); });
  connect(address_, &QLineEdit::returnPressed, this, [this] { open(address_->text()); });
  connect(text_, &QTextBrowser::anchorClicked, this, [this](const QUrl &link) { open(follow(QString::fromStdString(page_.address), link.toString())); });
  return page;
}

void NetworkPanel::open(const QString &address) {
  if (address.trimmed().isEmpty()) return;
  tabs_->setCurrentIndex(1);
  address_->setText(address.trimmed());
  simulation_.browse(address.trimmed().toStdString());
}

void NetworkPanel::updateMessages() {
  const net::Network &network = simulation_.network();
  const std::uint64_t all = network.logged();
  if (all < shown_) { // it started again
    messages_->clear();
    shown_ = 0;
  }
  if (all == shown_ || tabs_->currentIndex() != 0) return;
  const auto &log = network.messages();
  const std::uint64_t missing = std::min<std::uint64_t>(all - shown_, log.size());
  QStringList lines;
  if (missing < all - shown_) lines << "...";
  for (auto m = log.end() - static_cast<std::ptrdiff_t>(missing); m != log.end(); ++m) lines << described(*m);
  shown_ = all;
  // Follows the end, unless the user looks at something further up.
  QScrollBar *bar = messages_->verticalScrollBar();
  const bool follow = bar->value() >= bar->maximum() - 1;
  const int at = bar->value();
  messages_->appendPlainText(lines.join('\n'));
  bar->setValue(follow ? bar->maximum() : at);
}

void NetworkPanel::updatePage() {
  using Is = net::Browser::Is;
  const net::Browser::Page &page = simulation_.page();
  if (page != page_) {
    page_ = page;
    if (page.is == Is::Done) {
      const QString body = QString::fromStdString(page.body);
      const bool html = QString::fromStdString(page.type).contains("html", Qt::CaseInsensitive);
      content_ = html ? readPage(body) : WebPage{};
      if (html) text_->setHtml(content_.html);
      else text_->setPlainText(body);
      if (!address_->hasFocus()) address_->setText(QString::fromStdString(page.address));
      loadedAt_ = simulation_.analogTime();
      showForms();
    } else if (page.is == Is::Failed) {
      content_ = {};
      text_->clear();
      showForms();
    }
  }
  QString state;
  if (page.is == Is::Empty) state = tr("Type the address that a board prints with Serial.println(WiFi.localIP()).");
  else if (page.is == Is::Loading) state = simulation_.running() ? tr("Waiting for %1").arg(QString::fromStdString(page.address)) : tr("Waiting. The simulation is paused: press Run.");
  else if (page.is == Is::Failed) state = "⚠ " + QString::fromStdString(page.error);
  else {
    if (page.status != 200) state = tr("⚠ The server answers with %1.  ").arg(page.status);
    if (content_.scripts) state += tr("⚠ This page has parts that need JavaScript. They do nothing here, but links and forms work.");
  }
  if (state_->text() != state) state_->setText(state); // this runs for every frame
  state_->setVisible(!state.isEmpty());
  if (page.is == Is::Done && content_.refresh > 0 && isVisible() && simulation_.analogTime() >= loadedAt_ + content_.refresh) {
    loadedAt_ = simulation_.analogTime() + 1e9; // until the answer is here
    simulation_.browse((content_.refreshTo.isEmpty() ? QString::fromStdString(page_.address) : follow(QString::fromStdString(page_.address), content_.refreshTo)).toStdString());
  }
}

void NetworkPanel::showForms() {
  while (QLayoutItem *item = formsLayout_->takeAt(0)) {
    if (item->widget()) item->widget()->hide(), item->widget()->deleteLater(); // a button in it may have been clicked just now
    delete item;
  }
  for (const WebForm &form : content_.forms) {
    auto *box = new QWidget;
    auto *layout = new QFormLayout(box);
    bool hasButton = false;
    const auto addButton = [&](const WebField &field) {
      auto *button = new QPushButton(field.label);
      layout->addRow(button);
      connect(button, &QPushButton::clicked, this, [this, form, box, field] { submit(form, box, field); });
      hasButton = true;
    };
    for (qsizetype i = 0; i < form.fields.size(); ++i) {
      const WebField &f = form.fields[i];
      const QString label = f.label.isEmpty() || f.label.endsWith(':') ? f.label : f.label + ':';
      QWidget *widget = nullptr;
      switch (f.kind) {
      case WebField::Kind::Text:
      case WebField::Kind::Number: {
        auto *line = new QLineEdit(f.value);
        if (f.secret) line->setEchoMode(QLineEdit::Password);
        connect(line, &QLineEdit::returnPressed, this, [this, form, box] { submit(form, box, {}); });
        widget = line;
        break;
      }
      case WebField::Kind::Slider: {
        auto *slider = new QSlider(Qt::Horizontal);
        slider->setRange(static_cast<int>(f.low), static_cast<int>(std::max(f.low, f.high)));
        slider->setValue(f.value.isEmpty() ? static_cast<int>((f.low + f.high) / 2) : static_cast<int>(f.value.toDouble()));
        slider->setToolTip(QString::number(slider->value()));
        connect(slider, &QSlider::valueChanged, slider, [slider](int value) { slider->setToolTip(QString::number(value)); });
        widget = slider;
        break;
      }
      case WebField::Kind::Box: {
        auto *check = new QCheckBox;
        check->setChecked(f.checked);
        widget = check;
        break;
      }
      case WebField::Kind::Choice: {
        auto *choice = new QComboBox;
        for (qsizetype k = 0; k < f.choices.size(); ++k) choice->addItem(f.choices[k], f.choiceValues[k]);
        choice->setCurrentIndex(choice->findData(f.value));
        widget = choice;
        break;
      }
      case WebField::Kind::Hidden: break;
      case WebField::Kind::Button: addButton(f); break;
      }
      if (!widget) continue;
      widget->setObjectName(QString("field%1").arg(i));
      widget->setAccessibleName(f.label);
      layout->addRow(label, widget);
    }
    if (!hasButton) addButton({.kind = WebField::Kind::Button, .label = tr("Send")});
    formsLayout_->addWidget(box);
  }
  formsLayout_->addStretch(1);
  forms_->parentWidget()->parentWidget()->setVisible(!content_.forms.isEmpty()); // the area that scrolls
}

void NetworkPanel::submit(const WebForm &form, const QWidget *fields, const WebField &button) {
  QList<QPair<QString, QString>> all;
  for (qsizetype i = 0; i < form.fields.size(); ++i) {
    const WebField &f = form.fields[i];
    if (f.name.isEmpty() || f.kind == WebField::Kind::Button) continue;
    const QWidget *widget = fields->findChild<QWidget *>(QString("field%1").arg(i));
    if (const auto *line = qobject_cast<const QLineEdit *>(widget)) all << qMakePair(f.name, line->text());
    else if (const auto *slider = qobject_cast<const QSlider *>(widget)) all << qMakePair(f.name, QString::number(slider->value()));
    else if (const auto *choice = qobject_cast<const QComboBox *>(widget)) all << qMakePair(f.name, choice->currentData().toString());
    else if (const auto *check = qobject_cast<const QCheckBox *>(widget); check && !check->isChecked()) continue;
    else all << qMakePair(f.name, f.value); // hidden, or a box that is checked
  }
  if (!button.name.isEmpty()) all << qMakePair(button.name, button.value);
  const QString here = QString::fromStdString(page_.address);
  QString to = form.action.isEmpty() ? here : follow(here, form.action);
  if (form.post) return simulation_.browse(to.toStdString(), encoded(all).toStdString());
  to = to.section('?', 0, 0);
  simulation_.browse((all.isEmpty() ? to : to + '?' + encoded(all)).toStdString());
}

} // namespace app
