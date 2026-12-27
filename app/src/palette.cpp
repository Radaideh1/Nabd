// SPDX-License-Identifier: GPL-3.0-or-later
#include "palette.h"

#include "editor_scene.h"
#include "symbols.h"

#include <QCoreApplication>
#include <QEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>

namespace app {
namespace {

constexpr int kTypeRole = Qt::UserRole; // empty for a category title
constexpr int kKeywordsRole = Qt::UserRole + 1;
constexpr QSize kIconSize(44, 32);

class ComponentList : public QListWidget {
public:
  using QListWidget::QListWidget;

protected:
  QStringList mimeTypes() const override { return {QString::fromLatin1(kComponentMimeType)}; }
  QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override {
    if (items.isEmpty()) return nullptr;
    auto *mime = new QMimeData;
    mime->setData(QString::fromLatin1(kComponentMimeType), items.first()->data(kTypeRole).toString().toUtf8());
    return mime;
  }
};

QIcon symbolIcon(const Symbol &symbol, const QPalette &palette, qreal pixelRatio) {
  QPixmap pixmap(kIconSize * pixelRatio);
  pixmap.setDevicePixelRatio(pixelRatio);
  pixmap.fill(Qt::transparent);
  QPainter g(&pixmap);
  g.setRenderHint(QPainter::Antialiasing);
  g.translate(kIconSize.width() / 2.0, kIconSize.height() / 2.0);
  g.scale(6.4, 6.4);
  const SymbolColors colors{palette.color(QPalette::Text), palette.color(QPalette::Base)};
  g.setPen(QPen(colors.line, kLineWidth * 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  symbol.draw(g, {}, colors, {});
  return QIcon(pixmap);
}

QString translated(const char *text) { return QCoreApplication::translate("Symbols", text); }

} // namespace

Palette::Palette(QWidget *parent) : QWidget(parent), search_(new QLineEdit), list_(new ComponentList) {
  search_->setPlaceholderText(tr("Search components"));
  search_->setClearButtonEnabled(true);
  search_->setAccessibleName(tr("Search components"));
  list_->setAccessibleName(tr("Components"));
  list_->setIconSize(kIconSize);
  list_->setDragEnabled(true);
  list_->setDragDropMode(QAbstractItemView::DragOnly);
  list_->setFrameShape(QFrame::NoFrame);

  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(6, 6, 6, 6);
  layout->addWidget(search_);
  layout->addWidget(list_);

  QString category;
  for (const Symbol &symbol : symbols()) {
    if (translated(symbol.category) != category) {
      category = translated(symbol.category);
      auto *title = new QListWidgetItem(category, list_);
      title->setFlags(Qt::ItemIsEnabled);
      QFont font = title->font();
      font.setBold(true);
      title->setFont(font);
    }
    auto *item = new QListWidgetItem(translated(symbol.name), list_);
    item->setData(kTypeRole, QString::fromLatin1(symbol.type));
    item->setData(kKeywordsRole, category + ' ' + QString::fromLatin1(symbol.keywords));
    item->setToolTip(tr("Drag into the drawing area, or double-click to place"));
  }
  updateIcons();

  const auto choose = [this](const QListWidgetItem *item) {
    if (item && !item->isHidden() && !item->data(kTypeRole).toString().isEmpty())
      emit componentChosen(item->data(kTypeRole).toString());
  };
  connect(search_, &QLineEdit::textChanged, this, &Palette::filter);
  connect(search_, &QLineEdit::returnPressed, this, [this, choose] { choose(list_->currentItem()); });
  // itemActivated covers Enter and, on every platform, the double-click.
  connect(list_, &QListWidget::itemActivated, this, choose);
}

void Palette::focusSearch() {
  search_->setFocus();
  search_->selectAll();
}

void Palette::filter(const QString &text) {
  const QStringList words = text.split(' ', Qt::SkipEmptyParts);
  QListWidgetItem *title = nullptr, *first = nullptr;
  for (int row = 0; row < list_->count(); ++row) {
    QListWidgetItem *item = list_->item(row);
    if (item->data(kTypeRole).toString().isEmpty()) {
      title = item;
      title->setHidden(true); // shown again by its first match
      continue;
    }
    const QString all = item->text() + ' ' + item->data(kTypeRole).toString() + ' ' + item->data(kKeywordsRole).toString();
    const bool match = std::all_of(words.begin(), words.end(), [&](const QString &w) { return all.contains(w, Qt::CaseInsensitive); });
    item->setHidden(!match);
    if (!match) continue;
    title->setHidden(false);
    // Prefer a name that starts with the text: "or" means OR, not XOR.
    if (!first || (item->text().startsWith(text, Qt::CaseInsensitive) && !first->text().startsWith(text, Qt::CaseInsensitive)))
      first = item;
  }
  list_->setCurrentItem(words.isEmpty() ? nullptr : first);
}

void Palette::updateIcons() {
  for (int row = 0; row < list_->count(); ++row)
    if (const Symbol *symbol = findSymbol(list_->item(row)->data(kTypeRole).toString().toStdString()))
      list_->item(row)->setIcon(symbolIcon(*symbol, palette(), devicePixelRatioF()));
}

void Palette::changeEvent(QEvent *event) {
  if (event->type() == QEvent::PaletteChange) updateIcons();
  QWidget::changeEvent(event);
}

} // namespace app
