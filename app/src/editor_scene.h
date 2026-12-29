// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"
#include "items.h"
#include "simulation.h"

#include <QGraphicsScene>

#include <map>
#include <optional>

namespace app {

inline constexpr char kComponentMimeType[] = "application/x-circuit-component";

// Shows the document and turns mouse actions into edits. While something is
// dragged, the scene shows a changed copy; the document changes on release.
class EditorScene : public QGraphicsScene {
  Q_OBJECT

public:
  EditorScene(Editor &editor, Simulation &simulation, QObject *parent = nullptr);

  edit::Ids selectedIds() const;
  void select(const edit::Ids &ids);

  bool wireTool() const { return wireTool_; }
  // The selected component, if it is the only one.
  std::optional<io::ItemId> selectedComponent() const;

public slots:
  // With the wire tool, a wire can also start on another wire.
  void setWireTool(bool on);
  void placeComponent(const QString &variant, QPointF at); // text for findVariant()
  void setLabel(io::ItemId component, const QString &label);
  void setData(io::ItemId component, const std::vector<std::uint8_t> &data);
  void setValues(io::ItemId component, const std::vector<double> &values);
  void setTexts(io::ItemId component, const std::map<std::string, std::string> &texts, const std::vector<double> &values);
  void setProgram(io::ItemId component, const std::string &code, const std::string &file, const mcu::Files &more = {});
  void deleteSelection();
  void rotateSelection(int quarterTurns);
  void nudgeSelection(int dx, int dy);
  void changeInputs(int difference);
  void copy();
  void cut();
  void paste();
  void selectEverything();
  void operateSelection(); // toggles switches and presses buttons
  // Stops a drag or an unfinished wire. False if there was none.
  bool cancel();

signals:
  void hintChanged(const QString &hint);
  void wireToolChanged(bool on);
  void clipboardChanged(bool hasContent);
  void detailsRequested(); // a double-click on the selected component
  void menuRequested(const QPoint &screenPosition);

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseMoveEvent(QGraphicsSceneMouseEvent *) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override;
  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *) override;
  void contextMenuEvent(QGraphicsSceneContextMenuEvent *) override;
  void dragEnterEvent(QGraphicsSceneDragDropEvent *) override;
  void dragMoveEvent(QGraphicsSceneDragDropEvent *) override;
  void dragLeaveEvent(QGraphicsSceneDragDropEvent *) override;
  void dropEvent(QGraphicsSceneDragDropEvent *) override;
  void drawBackground(QPainter *, const QRectF &) override;

private:
  enum class Mode { Idle, Pressed, Moving, Segment, Wiring };

  // Somewhere a wire can start or end: a pin, a junction or a wire.
  struct Anchor {
    std::optional<io::WireEnd> end = {};
    io::ItemId wire = 0;
    io::Point point = {};
  };

  void show(const io::Document &doc);
  void updateValues();
  void releasePressedButton();
  std::optional<Anchor> anchorAt(QPointF at, bool pinsOnly) const;
  DocumentItem *itemUnder(QPointF at) const;
  void startWire(const Anchor &from, QPointF at);
  void wireClick(QPointF at);
  void updateWirePreview(QPointF at);
  edit::Path pathTo(const std::optional<Anchor> &target, io::Point point) const;
  void updateHint();

  Editor &editor_;
  Simulation &simulation_;
  std::map<io::ItemId, ComponentItem *> components_;
  std::map<io::ItemId, WireItem *> wires_;
  std::map<io::ItemId, JunctionItem *> junctions_;

  Mode mode_ = Mode::Idle;
  bool wireTool_ = false;
  QPointF pressedAt_;
  io::ItemId pressedItem_ = 0;
  bool selectOnlyPressed_ = false; // on release, if it was not a drag
  bool rightClickUsed_ = false;    // it cancelled a wire: no menu
  bool operatePressed_ = false;    // the same: a plain click on a switch
  io::ItemId pressedButton_ = 0;

  Anchor wireStart_;
  edit::Path corners_;       // chosen by the user, without the start
  bool wireButtonDown_ = false; // the press that started the wire is held
  QGraphicsPathItem *wirePreview_;
  QGraphicsEllipseItem *marker_; // where a wire would connect

  io::Document clipboard_;
  int pasteCount_ = 0;
};

} // namespace app
