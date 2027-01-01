// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor_scene.h"

#include "symbols.h"

#include <QApplication>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneDragDropEvent>
#include <QGraphicsSceneMouseEvent>
#include <QMimeData>
#include <QPainter>
#include <QPalette>

#include <algorithm>
#include <cmath>
#include <utility>

namespace app {
namespace {

constexpr double kExtent = 20000;   // size of the drawing area, scene units
constexpr double kPinReach = 0.7;   // how near a click must be, grid steps
constexpr double kDragStart = 4;    // scene units before a press is a drag

io::Point toGrid(QPointF p) { return {qRound(p.x() / kGrid), qRound(p.y() / kGrid)}; }

double distance(QPointF scene, io::Point p) {
  const QPointF d = scene / kGrid - QPointF(p.x, p.y);
  return std::hypot(d.x(), d.y());
}

io::ItemId addVariant(io::Document &doc, const Variant &variant, io::Point at) {
  const io::ItemId id = edit::addComponent(doc, variant.symbol->type, at);
  edit::setInputs(doc, {id}, variant.params.inputs);
  return id;
}

template <typename Item, typename Value>
void removeMissing(std::map<io::ItemId, Item *> &items, const std::map<io::ItemId, Value> &values) {
  std::erase_if(items, [&](const auto &entry) {
    if (values.contains(entry.first)) return false;
    delete entry.second;
    return true;
  });
}

} // namespace

EditorScene::EditorScene(Editor &editor, Simulation &simulation, QObject *parent)
    : QGraphicsScene(-kExtent / 2, -kExtent / 2, kExtent, kExtent, parent), editor_(editor), simulation_(simulation),
      wirePreview_(addPath({})), marker_(addEllipse(-5, -5, 10, 10)) {
  wirePreview_->setZValue(3);
  marker_->setZValue(4);
  marker_->hide();
  connect(&editor_, &Editor::documentChanged, this, [this] {
    simulation_.setDocument(editor_.document()); // first: show() asks for its nets
    cancel(); // an undo in the middle of a drag must not leave a stale preview
    show(editor_.document());
    updateHint();
  });
  connect(&simulation_, &Simulation::valuesChanged, this, &EditorScene::updateValues);
}

// --- Display ---

void EditorScene::show(const io::Document &doc) {
  removeMissing(wires_, doc.wires);
  removeMissing(junctions_, doc.junctions);
  removeMissing(components_, doc.components);

  const auto itemFor = [this](auto &items, io::ItemId id, double z) {
    auto &item = items[id];
    if (!item) {
      item = new std::remove_pointer_t<std::remove_reference_t<decltype(item)>>(id);
      item->setZValue(z);
      addItem(item);
    }
    return item;
  };

  std::map<io::ItemId, std::vector<bool>> wired;
  for (const auto &[id, component] : doc.components) wired[id].resize(edit::pinCount(component));
  for (const auto &[id, wire] : doc.wires)
    for (const io::WireEnd &end : {wire.a, wire.b})
      if (end.kind == io::WireEnd::Kind::Pin) wired[end.item][end.pin] = true;

  for (const auto &[id, component] : doc.components)
    itemFor(components_, id, 1)->show(component, std::move(wired[id]));
  std::map<std::uint32_t, std::vector<io::ItemId>> nets;
  for (const auto &[id, wire] : doc.wires) {
    itemFor(wires_, id, 0)->show(edit::wirePath(doc, wire));
    if (const auto net = simulation_.wireNet(id)) nets[*net].push_back(id);
  }
  // Each wire gets its dots once: a change for a moment would draw it again.
  std::map<io::ItemId, std::vector<io::Point>> dots;
  for (const auto &[net, ids] : nets) {
    if (ids.size() < 2) continue;
    std::vector<edit::Path> paths;
    for (const io::ItemId id : ids) paths.push_back(wires_[id]->path());
    dots[ids.front()] = edit::branchPoints(paths);
  }
  for (const auto &[id, wire] : doc.wires) wires_[id]->setDots(std::move(dots[id]));
  for (const auto &[id, junction] : doc.junctions)
    itemFor(junctions_, id, 2)->setPos(toScene(junction.position));
  updateValues();
}

void EditorScene::updateValues() {
  for (const auto &[id, item] : wires_) item->setValue(simulation_.wireValue(id), simulation_.wireUnstable(id), simulation_.wireVoltage(id));
  for (const auto &[id, item] : junctions_) item->setValue(simulation_.junctionValue(id));
  for (const auto &[id, item] : components_) {
    ComponentValues values{simulation_.inputPosition(id), simulation_.numbers(id), {}};
    for (std::uint32_t pin = 0; pin < item->pinCount(); ++pin)
      if (const auto value = simulation_.pinValue(id, pin)) values.pins.push_back(*value);
    values.reading = simulation_.reading(id);
    values.load = simulation_.load(id);
    simulation_.describe(id, values.chosen, values.moved, values.turn, values.currents);
    values.details = simulation_.details(id);
    values.faulty = simulation_.faulty(id);
    if (item->pinCount() == 2 && simulation_.hasVoltageCurve(id))
      if (const auto it = editor_.document().components.find(id); it != editor_.document().components.end()) values.plusMarked = it->second.type != "voltmeter";
    if (const auto *program = simulation_.program(id)) values.light = program->light, values.color = program->color;
    if (simulation_.hasPower(id) == true) values.light = 1, values.picture = simulation_.picture(id);
    if (const net::Widget *widget = simulation_.widget(id)) {
      values.widget = *widget;
      if (!widget->history.empty() && editor_.document().components.contains(id) && editor_.document().components.at(id).type == "dash_curve") values.now = simulation_.analogTime();
    }
    item->setValues(std::move(values));
  }
}

void EditorScene::drawBackground(QPainter *g, const QRectF &rect) {
  const QPalette colors = palette();
  const double scale = g->worldTransform().m11();
  // On a scaled screen the edge of the area can lie inside a pixel. A smooth
  // edge would mix in what was there before and leave lines behind.
  const QRectF area = rect.adjusted(-3 / scale, -3 / scale, 3 / scale, 3 / scale);
  g->setRenderHint(QPainter::Antialiasing, false);
  g->fillRect(area, colors.color(QPalette::Base));
  g->setRenderHint(QPainter::Antialiasing);
  const double step = scale < 0.7 ? kGrid * 5 : kGrid; // fewer dots from far away
  if (scale < 0.15) return;
  QColor dot = colors.color(QPalette::Text);
  dot.setAlphaF(0.3F);
  g->setPen(QPen(dot, 1.5 / scale, Qt::SolidLine, Qt::RoundCap));
  QList<QPointF> dots;
  for (double x = std::ceil(area.left() / step) * step; x <= area.right(); x += step)
    for (double y = std::ceil(area.top() / step) * step; y <= area.bottom(); y += step) dots << QPointF(x, y);
  g->drawPoints(dots.constData(), static_cast<int>(dots.size()));
}

void EditorScene::updateHint() {
  if (mode_ == Mode::Wiring)
    emit hintChanged(tr("Click a pin or a wire to connect, or an empty place to add a corner. Esc cancels."));
  else if (editor_.document().components.empty())
    emit hintChanged(tr("Drag a component from the list into the drawing area."));
  else if (wireTool_)
    emit hintChanged(tr("Wire tool: click a pin or a wire to start. Esc returns to selecting."));
  else
    emit hintChanged(tr("Click a pin to start a wire. Click a switch to change it. F2 names a component, F1 shows all keys."));
}

// --- Selection and commands ---

edit::Ids EditorScene::selectedIds() const {
  edit::Ids ids;
  for (const QGraphicsItem *item : selectedItems())
    if (const auto *d = dynamic_cast<const DocumentItem *>(item)) ids.insert(d->id());
  return ids;
}

void EditorScene::select(const edit::Ids &ids) {
  const auto update = [&](const auto &items) {
    for (const auto &[id, item] : items) item->setSelected(ids.contains(id));
  };
  update(components_);
  update(wires_);
  update(junctions_);
}

void EditorScene::selectEverything() {
  for (QGraphicsItem *item : items())
    if (dynamic_cast<DocumentItem *>(item)) item->setSelected(true);
}

void EditorScene::placeComponent(const QString &text, QPointF at) {
  cancel();
  const Variant variant = findVariant(text.toStdString());
  if (!variant.symbol) return;
  io::Document next = editor_.document();
  const io::ItemId id = addVariant(next, variant, toGrid(at));
  edit::connectTouchingPins(next, {id});
  editor_.apply(tr("Place component"), next);
  select({id});
}

void EditorScene::setLabel(io::ItemId component, const QString &label) {
  cancel();
  io::Document next = editor_.document();
  edit::setLabel(next, component, label.toStdString());
  editor_.apply(tr("Name component"), next);
}

void EditorScene::setData(io::ItemId component, const std::vector<std::uint8_t> &data) {
  cancel();
  io::Document next = editor_.document();
  edit::setData(next, component, data);
  editor_.apply(tr("Change data"), next);
}

void EditorScene::setValues(io::ItemId component, const std::vector<double> &values) {
  cancel();
  io::Document next = editor_.document();
  edit::setValues(next, component, values);
  editor_.apply(tr("Change value"), next);
}

void EditorScene::setTexts(io::ItemId component, const std::map<std::string, std::string> &texts, const std::vector<double> &values) {
  cancel();
  io::Document next = editor_.document();
  const auto it = next.components.find(component);
  if (it == next.components.end()) return;
  it->second.texts = texts;
  it->second.values = values;
  editor_.apply(tr("Change part"), next);
}

void EditorScene::setProgram(io::ItemId component, const std::string &code, const std::string &file, const mcu::Files &more) {
  cancel();
  io::Document next = editor_.document();
  const auto it = next.components.find(component);
  if (it == next.components.end()) return;
  it->second.code = code;
  it->second.codeFile = file;
  it->second.moreCode = more;
  editor_.apply(tr("Choose program"), next);
}

std::optional<io::ItemId> EditorScene::selectedComponent() const {
  std::optional<io::ItemId> found;
  for (const io::ItemId id : selectedIds())
    if (components_.contains(id)) {
      if (found) return std::nullopt;
      found = id;
    }
  return found;
}

void EditorScene::deleteSelection() {
  cancel();
  io::Document next = editor_.document();
  edit::removeItems(next, selectedIds());
  editor_.apply(tr("Delete"), next);
}

void EditorScene::rotateSelection(int quarterTurns) {
  cancel();
  const edit::Ids ids = selectedIds();
  io::Document next = editor_.document();
  edit::rotateItems(next, ids, quarterTurns);
  edit::connectTouchingPins(next, ids);
  editor_.apply(tr("Rotate"), next);
}

void EditorScene::nudgeSelection(int dx, int dy) {
  cancel();
  const edit::Ids ids = selectedIds();
  io::Document next = editor_.document();
  edit::moveItems(next, ids, {dx, dy});
  edit::connectTouchingPins(next, ids);
  editor_.apply(tr("Move"), next);
}

void EditorScene::changeInputs(int difference) {
  cancel();
  io::Document next = editor_.document();
  for (const io::ItemId id : selectedIds()) {
    const auto it = next.components.find(id);
    if (it == next.components.end()) continue;
    const int inputs = static_cast<int>(it->second.params.inputs) + difference;
    if (inputs > 0) edit::setInputs(next, {id}, static_cast<std::uint32_t>(inputs));
  }
  editor_.apply(tr("Change number of inputs"), next);
}

void EditorScene::copy() {
  io::Document part = edit::extract(editor_.document(), selectedIds());
  if (part.components.empty()) return; // wires alone cannot be copied
  clipboard_ = std::move(part);
  pasteCount_ = 0;
  emit clipboardChanged(true);
}

void EditorScene::cut() {
  if (edit::extract(editor_.document(), selectedIds()).components.empty()) return;
  copy();
  deleteSelection();
}

void EditorScene::paste() {
  cancel();
  if (clipboard_.components.empty()) return;
  ++pasteCount_;
  io::Document next = editor_.document();
  const edit::Ids ids = edit::insert(next, clipboard_, {2 * pasteCount_, 2 * pasteCount_});
  editor_.apply(tr("Paste"), next);
  select(ids);
}

void EditorScene::setWireTool(bool on) {
  if (on == wireTool_) return;
  cancel();
  wireTool_ = on;
  marker_->hide();
  emit wireToolChanged(on);
  updateHint();
}

void EditorScene::operateSelection() {
  for (const io::ItemId id : selectedIds()) {
    simulation_.toggle(id);
    simulation_.pressButton(id);
    simulation_.releaseButton(id);
    simulation_.nextNumber(id);
  }
}

void EditorScene::releasePressedButton() {
  if (pressedButton_ != 0) simulation_.releaseButton(std::exchange(pressedButton_, 0));
}

bool EditorScene::cancel() {
  releasePressedButton();
  if (mode_ == Mode::Idle) return false;
  const bool active = mode_ != Mode::Pressed;
  mode_ = Mode::Idle;
  wirePreview_->setPath({});
  marker_->hide();
  show(editor_.document());
  updateHint();
  return active;
}

// --- Finding things ---

std::optional<EditorScene::Anchor> EditorScene::anchorAt(QPointF at, bool pinsOnly) const {
  const io::Document &doc = editor_.document();
  std::optional<Anchor> best;
  double nearest = kPinReach;
  for (const auto &[id, component] : doc.components) {
    for (std::uint32_t pin = 0; pin < edit::pinCount(component); ++pin) {
      const io::Point p = edit::pinPosition(component, pin);
      if (const double d = distance(at, p); d < nearest) {
        nearest = d;
        best = Anchor{io::WireEnd::ofPin(id, pin), 0, p};
      }
    }
  }
  if (best || pinsOnly) return best;
  for (const auto &[id, junction] : doc.junctions)
    if (const double d = distance(at, junction.position); d < nearest) {
      nearest = d;
      best = Anchor{io::WireEnd::ofJunction(id), 0, junction.position};
    }
  if (best) return best;
  for (const auto &[id, wire] : doc.wires)
    if (edit::segmentAt(edit::wirePath(doc, wire), toGrid(at))) return Anchor{std::nullopt, id, toGrid(at)};
  return std::nullopt;
}

DocumentItem *EditorScene::itemUnder(QPointF at) const {
  for (QGraphicsItem *item : items(at))
    if (auto *d = dynamic_cast<DocumentItem *>(item)) return d;
  return nullptr;
}

// --- Wiring ---

edit::Path EditorScene::pathTo(const std::optional<Anchor> &target, io::Point point) const {
  const io::Document &doc = editor_.document();
  edit::Path path{wireStart_.point};
  io::Point leaving = wireStart_.end ? edit::endDirection(doc, *wireStart_.end) : io::Point{};
  io::Point heading;
  for (const io::Point corner : corners_) {
    const edit::Path part = edit::route(doc, {path.back(), leaving}, {corner, {}}, heading);
    path.insert(path.end(), part.begin(), part.end());
    leaving = {};
    const io::Point last = part.back() - part[part.size() - 2];
    heading = {(last.x > 0) - (last.x < 0), (last.y > 0) - (last.y < 0)};
  }
  const io::Point arriving = target && target->end ? edit::endDirection(doc, *target->end) : io::Point{};
  const edit::Path part = edit::route(doc, {path.back(), leaving}, {target ? target->point : point, arriving}, heading);
  path.insert(path.end(), part.begin(), part.end());
  return edit::simplified(path);
}

void EditorScene::startWire(const Anchor &from, QPointF at) {
  clearSelection();
  mode_ = Mode::Wiring;
  wireStart_ = from;
  corners_.clear();
  wireButtonDown_ = true;
  pressedAt_ = at;
  updateWirePreview(at);
  updateHint();
}

void EditorScene::updateWirePreview(QPointF at) {
  const auto target = anchorAt(at, false);
  QPen pen(palette().color(QPalette::Highlight), kLineWidth * kGrid);
  pen.setCapStyle(Qt::RoundCap);
  wirePreview_->setPen(pen);
  wirePreview_->setPath(polyline(pathTo(target, toGrid(at))));
}

void EditorScene::wireClick(QPointF at) {
  const auto target = anchorAt(at, false);
  if (!target) {
    if (toGrid(at) != (corners_.empty() ? wireStart_.point : corners_.back())) corners_.push_back(toGrid(at));
    updateWirePreview(at);
    return;
  }
  if (target->point == wireStart_.point) return; // still on the start

  io::Document next = editor_.document();
  const edit::Path path = pathTo(target, target->point);
  const auto resolve = [&next](const Anchor &anchor) {
    if (anchor.end) return *anchor.end;
    // The first split may have cut this wire: then the point can be on the
    // second half, which is the newest item.
    const auto wire = next.wires.find(anchor.wire);
    const bool here = edit::segmentAt(edit::wirePath(next, wire->second), anchor.point).has_value();
    return edit::splitWire(next, here ? anchor.wire : next.nextId - 1, anchor.point);
  };
  const io::WireEnd from = resolve(wireStart_), to = resolve(*target);
  edit::addWire(next, from, to, path);
  cancel();
  editor_.apply(tr("Draw wire"), next);
}

// --- Mouse ---

void EditorScene::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  event->accept(); // otherwise the view starts a selection rectangle
  const QPointF at = event->scenePos();
  rightClickUsed_ = event->button() == Qt::RightButton && mode_ == Mode::Wiring;
  if (rightClickUsed_) {
    cancel();
    return;
  }
  if (event->button() != Qt::LeftButton) {
    event->ignore();
    return;
  }
  if (mode_ == Mode::Wiring) {
    wireClick(at);
    return;
  }
  if (const auto anchor = anchorAt(at, !wireTool_)) {
    startWire(*anchor, at);
    return;
  }

  DocumentItem *item = itemUnder(at);
  const bool extend = event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
  if (!item) {
    if (!extend) clearSelection();
    event->ignore();
    return;
  }
  selectOnlyPressed_ = false;
  if (extend) {
    item->setSelected(!item->isSelected());
    if (!item->isSelected()) return;
  } else if (item->isSelected()) {
    selectOnlyPressed_ = true;
  } else {
    clearSelection();
    item->setSelected(true);
  }
  mode_ = Mode::Pressed;
  pressedAt_ = at;
  pressedItem_ = item->id();
  // Switches work at any time; a drag moves them like other components.
  operatePressed_ = !extend;
  if (operatePressed_ && editor_.document().components.contains(pressedItem_)) {
    pressedButton_ = pressedItem_;
    simulation_.pressButton(pressedItem_);
    if (const auto pad = components_.find(pressedItem_); simulation_.hasKeys(pressedItem_) && pad != components_.end())
      if (const auto key = findSymbol(editor_.document().components.at(pressedItem_).type)->numberAt(pad->second->mapFromScene(at) / kGrid)) simulation_.pressKey(pressedItem_, key->number);
  }
}

void EditorScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event) {
  const QPointF at = event->scenePos();
  if (mode_ == Mode::Idle || mode_ == Mode::Wiring) {
    const bool left = event->buttons() & Qt::LeftButton;
    const auto anchor = mode_ == Mode::Idle && left ? std::nullopt : anchorAt(at, mode_ == Mode::Idle && !wireTool_);
    marker_->setVisible(anchor.has_value());
    if (anchor) {
      marker_->setPen(QPen(palette().color(QPalette::Highlight), 2));
      marker_->setPos(toScene(anchor->point));
    }
    if (mode_ == Mode::Wiring) updateWirePreview(at);
    else QGraphicsScene::mouseMoveEvent(event);
    return;
  }

  if (mode_ == Mode::Pressed) {
    if (std::hypot(at.x() - pressedAt_.x(), at.y() - pressedAt_.y()) < kDragStart) return;
    releasePressedButton();
    const bool aloneOnWire = wires_.contains(pressedItem_) && selectedIds().size() == 1;
    mode_ = aloneOnWire ? Mode::Segment : Mode::Moving;
  }
  const io::Point delta = toGrid(at - pressedAt_);
  io::Document preview = editor_.document();
  if (mode_ == Mode::Moving) edit::moveItems(preview, selectedIds(), delta);
  else if (const auto segment = edit::segmentAt(edit::wirePath(preview, preview.wires.at(pressedItem_)), toGrid(pressedAt_)))
    edit::moveSegment(preview, pressedItem_, *segment, delta);
  show(preview);
}

void EditorScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
  if (event->button() != Qt::LeftButton) {
    event->ignore();
    return;
  }
  const QPointF at = event->scenePos();
  if (mode_ == Mode::Wiring) {
    // Dragging from pin to pin works as well as clicking both.
    const bool dragged = wireButtonDown_ && distance(at, toGrid(pressedAt_)) > 1;
    wireButtonDown_ = false;
    if (dragged) wireClick(at);
    return;
  }
  if (mode_ == Mode::Pressed) {
    mode_ = Mode::Idle;
    if (selectOnlyPressed_) select({pressedItem_});
    releasePressedButton();
    if (!operatePressed_) return;
    const auto pad = components_.find(pressedItem_);
    const Symbol *symbol = pad == components_.end() ? nullptr : findSymbol(editor_.document().components.at(pressedItem_).type);
    if (!symbol || !symbol->toggleAt || symbol->toggleAt(pad->second->mapFromScene(at) / kGrid)) simulation_.toggle(pressedItem_);
    if (symbol) {
      if (const auto choice = symbol->numberAt ? symbol->numberAt(pad->second->mapFromScene(at) / kGrid) : std::nullopt)
        simulation_.choose(pressedItem_, *choice);
    }
    return;
  }
  if (mode_ == Mode::Idle) {
    event->ignore();
    return;
  }

  const io::Point delta = toGrid(at - pressedAt_);
  const edit::Ids ids = selectedIds();
  io::Document next = editor_.document();
  if (mode_ == Mode::Moving) {
    edit::moveItems(next, ids, delta);
    if (delta != io::Point{}) edit::connectTouchingPins(next, ids);
  } else if (const auto segment = edit::segmentAt(edit::wirePath(next, next.wires.at(pressedItem_)), toGrid(pressedAt_))) {
    edit::moveSegment(next, pressedItem_, *segment, delta);
  }
  cancel();
  editor_.apply(tr("Move"), next);
}

void EditorScene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) {
  const QPointF at = event->scenePos();
  if (event->button() == Qt::LeftButton && mode_ == Mode::Idle && !anchorAt(at, !wireTool_)) {
    // Switches and buttons are often clicked fast; those are named with F2.
    const DocumentItem *item = itemUnder(at);
    const auto operates = [&](io::ItemId id) {
      const io::Component &c = editor_.document().components.at(id);
      const Symbol *symbol = findSymbol(c.type);
      const QPointF place = item->mapFromScene(at) / kGrid;
      if (io::findNetworkPart(c.type)) return (symbol->toggleAt && symbol->toggleAt(place)) || (symbol->numberAt && symbol->numberAt(place));
      return simulation_.inputPosition(id) || simulation_.number(id) || simulation_.hasKeys(id);
    };
    if (item && components_.contains(item->id()) && !operates(item->id())) {
      select({item->id()});
      event->accept();
      emit detailsRequested();
      return;
    }
  }
  mousePressEvent(event);
}

void EditorScene::contextMenuEvent(QGraphicsSceneContextMenuEvent *event) {
  event->accept();
  if (std::exchange(rightClickUsed_, false)) return;
  cancel();
  DocumentItem *item = itemUnder(event->scenePos());
  if (!item) clearSelection();
  else if (!item->isSelected()) select({item->id()});
  emit menuRequested(event->screenPos());
}

// --- Dragging from the palette ---

void EditorScene::dragEnterEvent(QGraphicsSceneDragDropEvent *event) {
  event->setAccepted(event->mimeData()->hasFormat(kComponentMimeType));
  if (event->isAccepted()) cancel();
}

void EditorScene::dragMoveEvent(QGraphicsSceneDragDropEvent *event) {
  const Variant variant = findVariant(event->mimeData()->data(kComponentMimeType).toStdString());
  event->setAccepted(variant.symbol != nullptr);
  if (!event->isAccepted()) return;
  io::Document preview = editor_.document();
  addVariant(preview, variant, toGrid(event->scenePos()));
  show(preview);
}

void EditorScene::dragLeaveEvent(QGraphicsSceneDragDropEvent *) { show(editor_.document()); }

void EditorScene::dropEvent(QGraphicsSceneDragDropEvent *event) {
  show(editor_.document());
  placeComponent(QString::fromUtf8(event->mimeData()->data(kComponentMimeType)), event->scenePos());
  event->acceptProposedAction();
}

} // namespace app
