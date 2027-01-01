// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor_scene.h"

#include <QGraphicsView>

namespace app {

// Pan, zoom and keyboard handling around an EditorScene.
class EditorView : public QGraphicsView {
  Q_OBJECT

public:
  explicit EditorView(EditorScene &scene, QWidget *parent = nullptr);

  QPointF visibleCenter() const { return mapToScene(viewport()->rect().center()); }

public slots:
  void zoomIn() { zoomBy(1.25); }
  void zoomOut() { zoomBy(0.8); }
  void resetZoom();
  void fitCircuit();

protected:
  void wheelEvent(QWheelEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void keyPressEvent(QKeyEvent *) override;
  void keyReleaseEvent(QKeyEvent *) override;
  void focusOutEvent(QFocusEvent *) override;
  void changeEvent(QEvent *) override;

private:
  void zoomBy(double factor);
  void updateCursor();

  EditorScene &editorScene_;
  bool spaceDown_ = false;
  bool panning_ = false;
  QPoint panFrom_;
};

} // namespace app
