// SPDX-License-Identifier: GPL-3.0-or-later
#include "palette.h"

#include "core/chips.h"
#include "editor_scene.h"
#include "symbols.h"

#include <QAction>
#include <QCoreApplication>
#include <QEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QRegularExpression>
#include <QSettings>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace app {
namespace {

constexpr int kTypeRole = Qt::UserRole; // text for findVariant(), empty for a group title
constexpr int kKeywordsRole = Qt::UserRole + 1;
constexpr int kCategoryRole = Qt::UserRole + 2; // of a title, not translated
constexpr QSize kIconSize(44, 30);
constexpr std::uint32_t kWideInputs[] = {3, 4, 6, 8};
const char *const kWideGates = QT_TRANSLATE_NOOP("Symbols", "Gates with more inputs");

const char *const kLabKit = QT_TRANSLATE_NOOP("Symbols", "Digital lab kit");

constexpr auto kCollapsedKey = "palette/closedGroups2"; // the groups were divided anew

// Makers write a chip as 74LS08, SN74HC08N or CD4017BE; here it is 7408 or 4017.
QString plainChipNumber(const QString &word) {
  static const QRegularExpression pattern("^(?:sn|dm|hd|mc|cd|hef)?(74|40|45)(?:ls|als|hct|hc|f|s)?(\\d*)[a-z]*$", QRegularExpression::CaseInsensitiveOption);
  const QRegularExpressionMatch match = pattern.match(word);
  return match.hasMatch() ? match.captured(1) + match.captured(2) : word;
}

// Sections with a title that opens and closes them.
class ComponentTree : public QTreeWidget {
public:
  using QTreeWidget::QTreeWidget;

protected:
  QStringList mimeTypes() const override { return {QString::fromLatin1(kComponentMimeType)}; }
  QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override {
    if (items.isEmpty()) return nullptr;
    auto *mime = new QMimeData;
    mime->setData(QString::fromLatin1(kComponentMimeType), items.first()->data(0, kTypeRole).toString().toUtf8());
    return mime;
  }
};

QIcon symbolIcon(const Variant &variant, const QPalette &palette, qreal pixelRatio) {
  QPixmap pixmap(kIconSize * pixelRatio);
  pixmap.setDevicePixelRatio(pixelRatio);
  pixmap.fill(Qt::transparent);
  QPainter g(&pixmap);
  g.setRenderHint(QPainter::Antialiasing);
  g.translate(kIconSize.width() / 2.0, kIconSize.height() / 2.0);
  const QRectF body = variant.symbol->body(variant.params);
  const double scale = variant.symbol->icon ? 6 : std::min(6.0, kIconSize.height() / (body.height() + 0.4));
  g.scale(scale, scale);
  const SymbolColors colors{palette.color(QPalette::Text), palette.color(QPalette::Base)};
  g.setPen(QPen(colors.line, kLineWidth * 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  if (variant.symbol->icon) variant.symbol->icon(g, colors);
  else variant.symbol->draw(g, variant.params, colors, {});
  return QIcon(pixmap);
}

QString translated(const char *text) { return QCoreApplication::translate("Symbols", text); }

} // namespace

Palette::Palette(QWidget *parent) : QWidget(parent), search_(new QLineEdit), tree_(new ComponentTree) {
  search_->setPlaceholderText(tr("Search components"));
  search_->setClearButtonEnabled(true);
  search_->setAccessibleName(tr("Search components"));
  tree_->setAccessibleName(tr("Components"));
  tree_->setHeaderHidden(true);
  tree_->setIconSize(kIconSize);
  tree_->setIndentation(14);
  tree_->setExpandsOnDoubleClick(false); // one click is enough
  tree_->setDragEnabled(true);
  tree_->setDragDropMode(QAbstractItemView::DragOnly);
  tree_->setFrameShape(QFrame::NoFrame);
  tree_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  tree_->setContextMenuPolicy(Qt::ActionsContextMenu);

  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(6, 6, 6, 6);
  layout->addWidget(search_);
  layout->addWidget(tree_);

  const auto addEntry = [this](const char *category, const QString &name, const QString &variant, const char *keywords) {
    auto *item = new QTreeWidgetItem(section(category), {name});
    item->setData(0, kTypeRole, variant);
    item->setData(0, kKeywordsRole, translated(category) + ' ' + QString::fromLatin1(keywords));
    item->setToolTip(0, tr("%1\nDrag into the drawing area, or double-click to place").arg(name));
  };
  const char *const firstChips = findSymbol(labKit().front())->category;
  for (const Symbol &symbol : symbols()) {
    if (symbol.category == firstChips && !hasSection(kLabKit))
      for (const char *type : labKit()) addEntry(kLabKit, translated(findSymbol(type)->name), QString::fromLatin1(type), "");
    addEntry(symbol.category, translated(symbol.name), QString::fromLatin1(symbol.type), symbol.keywords);
    if (!symbol.variableInputs || symbol.category != findSymbol("and")->category) continue;
    for (const std::uint32_t inputs : kWideInputs)
      addEntry(kWideGates, tr("%1, %2 inputs").arg(translated(symbol.name)).arg(inputs), QString("%1:%2").arg(symbol.type).arg(inputs),
               symbol.keywords);
  }
  // Closed at first: the long lists, which would hide what comes after them.
  QStringList closed{QString::fromLatin1(kWideGates)};
  for (const char *type : {"andoc", "anddm"}) closed << QString::fromLatin1(findSymbol(type)->category);
  for (const Symbol &symbol : symbols())
    if (std::any_of(core::chips().begin(), core::chips().end(), [&](const core::Chip &chip) { return std::string_view(chip.id) == symbol.type; }))
      closed << QString::fromLatin1(symbol.category);
  closed.removeDuplicates();
  const QStringList collapsed = QSettings().value(kCollapsedKey, closed).toStringList();
  for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
    QTreeWidgetItem *title = tree_->topLevelItem(i);
    title->setText(0, tr("%1 (%2)").arg(title->text(0)).arg(title->childCount()));
    title->setExpanded(!collapsed.contains(title->data(0, kCategoryRole).toString()));
  }
  updateColors();

  const auto addAction = [this](const QString &text, bool expand) {
    auto *action = new QAction(text, tree_);
    connect(action, &QAction::triggered, this, [this, expand] { expand ? tree_->expandAll() : tree_->collapseAll(); });
    tree_->addAction(action);
  };
  addAction(tr("Open all groups"), true);
  addAction(tr("Close all groups"), false);

  const auto choose = [this](const QTreeWidgetItem *item) {
    if (item && !item->isHidden() && item->parent()) emit componentChosen(item->data(0, kTypeRole).toString());
  };
  connect(search_, &QLineEdit::textChanged, this, &Palette::filter);
  connect(search_, &QLineEdit::returnPressed, this, [this, choose] { choose(tree_->currentItem()); });
  // itemActivated covers Enter and, on every platform, the double-click.
  connect(tree_, &QTreeWidget::itemActivated, this, choose);
  connect(tree_, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem *item) {
    if (!item->parent()) item->setExpanded(!item->isExpanded());
  });
  connect(tree_, &QTreeWidget::itemExpanded, this, &Palette::saveCollapsed);
  connect(tree_, &QTreeWidget::itemCollapsed, this, &Palette::saveCollapsed);
}

bool Palette::hasSection(const char *category) const {
  for (int i = 0; i < tree_->topLevelItemCount(); ++i)
    if (tree_->topLevelItem(i)->data(0, kCategoryRole).toString() == QLatin1String(category)) return true;
  return false;
}

QTreeWidgetItem *Palette::section(const char *category) {
  const QString id = QString::fromLatin1(category);
  for (int i = 0; i < tree_->topLevelItemCount(); ++i)
    if (tree_->topLevelItem(i)->data(0, kCategoryRole).toString() == id) return tree_->topLevelItem(i);
  auto *title = new QTreeWidgetItem(tree_, {translated(category)});
  title->setData(0, kCategoryRole, id);
  title->setFlags(Qt::ItemIsEnabled);
  title->setSizeHint(0, {0, fontMetrics().height() + 12});
  QFont font = title->font(0);
  font.setBold(true);
  title->setFont(0, font);
  return title;
}

void Palette::saveCollapsed() {
  if (searching_) return; // the search opens groups only for its results
  QStringList collapsed;
  for (int i = 0; i < tree_->topLevelItemCount(); ++i)
    if (!tree_->topLevelItem(i)->isExpanded()) collapsed << tree_->topLevelItem(i)->data(0, kCategoryRole).toString();
  collapsed_ = collapsed;
  QSettings().setValue(kCollapsedKey, collapsed);
}

void Palette::focusSearch() {
  search_->setFocus();
  search_->selectAll();
}

void Palette::filter(const QString &text) {
  QStringList words = text.split(' ', Qt::SkipEmptyParts);
  for (QString &word : words) word = plainChipNumber(word);
  // In "nand 3", the 3 is a number of its own and not a part of 7437.
  const auto matches = [&words](const QString &all, const QString &word) {
    if (words.size() > 1 && word.size() == 1 && word[0].isDigit()) return all.contains(QRegularExpression("\\b" + word + "\\b"));
    return all.contains(word, Qt::CaseInsensitive);
  };
  if (!searching_) saveCollapsed(); // to come back to it after the search
  searching_ = true;
  QTreeWidgetItem *first = nullptr;
  for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
    QTreeWidgetItem *title = tree_->topLevelItem(i);
    bool any = false;
    // Its chips are found in their own groups.
    const bool repeated = title->data(0, kCategoryRole).toString() == QLatin1String(kLabKit) && !words.isEmpty();
    for (int row = 0; row < title->childCount(); ++row) {
      QTreeWidgetItem *item = title->child(row);
      const QString all = item->text(0) + ' ' + item->data(0, kTypeRole).toString() + ' ' + item->data(0, kKeywordsRole).toString();
      const bool match = !repeated && std::all_of(words.begin(), words.end(), [&](const QString &w) { return matches(all, w); });
      item->setHidden(!match);
      if (!match) continue;
      any = true;
      // Prefer a name that starts with the text: "or" means OR, not XOR.
      if (!first || (item->text(0).startsWith(text, Qt::CaseInsensitive) && !first->text(0).startsWith(text, Qt::CaseInsensitive)))
        first = item;
    }
    title->setHidden(!any);
    title->setExpanded(words.isEmpty() ? !collapsed_.contains(title->data(0, kCategoryRole).toString()) : any);
  }
  searching_ = !words.isEmpty();
  tree_->setCurrentItem(words.isEmpty() ? nullptr : first);
}

void Palette::updateColors() {
  for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
    QTreeWidgetItem *title = tree_->topLevelItem(i);
    title->setBackground(0, palette().color(QPalette::AlternateBase));
    for (int row = 0; row < title->childCount(); ++row)
      title->child(row)->setIcon(0, symbolIcon(findVariant(title->child(row)->data(0, kTypeRole).toString().toStdString()), palette(), devicePixelRatioF()));
  }
}

void Palette::changeEvent(QEvent *event) {
  if (event->type() == QEvent::PaletteChange) updateColors();
  QWidget::changeEvent(event);
}

} // namespace app
