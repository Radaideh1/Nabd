// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor_view.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace app {
namespace {

constexpr double kDefaultZoom = 1.6, kMinZoom = 0.1, kMaxZoom = 8;

} // namespace

EditorView::EditorView(EditorScene &scene, QWidget *parent) : QGraphicsView(&scene, parent), editorScene_(scene) {
  setRenderHint(QPainter::Antialiasing);
  setCacheMode(CacheBackground); // thousands of dots, and a running circuit is drawn all the time
  setDragMode(RubberBandDrag);
  setMouseTracking(true);
  setAcceptDrops(true);
  setFocusPolicy(Qt::StrongFocus);
  setFrameShape(NoFrame);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setAccessibleName(tr("Drawing area"));
  resetZoom();
  connect(&scene, &EditorScene::wireToolChanged, this, &EditorView::updateCursor);
}

void EditorView::zoomBy(double factor) {
  const double now = transform().m11();
  const double next = std::clamp(now * factor, kMinZoom, kMaxZoom);
  scale(next / now, next / now);
}

void EditorView::resetZoom() { setTransform(QTransform::fromScale(kDefaultZoom, kDefaultZoom)); }

void EditorView::fitCircuit() {
  QRectF area;
  for (const QGraphicsItem *item : scene()->items())
    if (dynamic_cast<const DocumentItem *>(item)) area |= item->sceneBoundingRect();
  if (area.isEmpty()) {
    resetZoom();
    centerOn(0, 0);
    return;
  }
  fitInView(area.adjusted(-20, -20, 20, 20), Qt::KeepAspectRatio);
  if (transform().m11() > 2.5) setTransform(QTransform::fromScale(2.5, 2.5));
  centerOn(area.center());
}

void EditorView::wheelEvent(QWheelEvent *event) {
  setTransformationAnchor(AnchorUnderMouse);
  zoomBy(std::pow(1.0015, event->angleDelta().y()));
  setTransformationAnchor(AnchorViewCenter);
  event->accept();
}

void EditorView::updateCursor() {
  viewport()->setCursor(panning_                  ? Qt::ClosedHandCursor
                        : spaceDown_              ? Qt::OpenHandCursor
                        : editorScene_.wireTool() ? Qt::CrossCursor
                                                  : Qt::ArrowCursor);
}

void EditorView::mousePressEvent(QMouseEvent *event) {
  if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && spaceDown_)) {
    panning_ = true;
    panFrom_ = event->position().toPoint();
    updateCursor();
    return;
  }
  QGraphicsView::mousePressEvent(event);
}

void EditorView::mouseMoveEvent(QMouseEvent *event) {
  if (!panning_) {
    QGraphicsView::mouseMoveEvent(event);
    return;
  }
  const QPoint to = event->position().toPoint();
  horizontalScrollBar()->setValue(horizontalScrollBar()->value() - (to.x() - panFrom_.x()));
  verticalScrollBar()->setValue(verticalScrollBar()->value() - (to.y() - panFrom_.y()));
  panFrom_ = to;
}

void EditorView::mouseReleaseEvent(QMouseEvent *event) {
  if (panning_ && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
    panning_ = false;
    updateCursor();
    return;
  }
  QGraphicsView::mouseReleaseEvent(event);
}

void EditorView::keyPressEvent(QKeyEvent *event) {
  switch (event->key()) {
  case Qt::Key_Escape:
    // One step at a time: unfinished wire, wire tool, selection.
    if (editorScene_.cancel()) break;
    if (editorScene_.wireTool()) editorScene_.setWireTool(false);
    else editorScene_.clearSelection();
    break;
  case Qt::Key_Space:
    if (event->isAutoRepeat()) break;
    spaceDown_ = true;
    updateCursor();
    break;
  case Qt::Key_Return:
  case Qt::Key_Enter: editorScene_.operateSelection(); break;
  case Qt::Key_Left: editorScene_.nudgeSelection(-1, 0); break;
  case Qt::Key_Right: editorScene_.nudgeSelection(1, 0); break;
  case Qt::Key_Up: editorScene_.nudgeSelection(0, -1); break;
  case Qt::Key_Down: editorScene_.nudgeSelection(0, 1); break;
  default: QGraphicsView::keyPressEvent(event);
  }
}

void EditorView::keyReleaseEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
    spaceDown_ = false;
    updateCursor();
    return;
  }
  QGraphicsView::keyReleaseEvent(event);
}

void EditorView::changeEvent(QEvent *event) {
  QGraphicsView::changeEvent(event);
  if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) resetCachedContent(); // another theme
}

void EditorView::focusOutEvent(QFocusEvent *event) {
  spaceDown_ = false; // its release would go to another widget
  updateCursor();
  QGraphicsView::focusOutEvent(event);
}

} // namespace app
