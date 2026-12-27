// SPDX-License-Identifier: GPL-3.0-or-later
// Drives the real window with mouse and keyboard events.
#include "edit.h"
#include "editor_view.h"
#include "main_window.h"
#include "palette.h"

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QtTest/QTest>

using namespace app;
using io::ItemId;
using io::Point;
using io::WireEnd;

namespace {

struct Window {
  MainWindow window;
  EditorView &view = window.view();
  QWidget *canvas = view.viewport();

  Window() {
    window.show();
    QApplication::processEvents();
  }

  const io::Document &doc() { return window.editor().document(); }
  QPoint at(Point p) { return view.mapFromScene(toScene(p)); }
  Point pinAt(ItemId id, std::uint32_t pin) { return edit::pinPosition(doc().components.at(id), pin); }
  bool connected(ItemId a, std::uint32_t pinA, ItemId b, std::uint32_t pinB) {
    return edit::connected(doc(), WireEnd::ofPin(a, pinA), WireEnd::ofPin(b, pinB));
  }

  // Drops a component as if dragged from the palette.
  ItemId drop(const char *type, Point p) {
    QMimeData mime;
    mime.setData(kComponentMimeType, type);
    QDragEnterEvent enter(at(p), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas, &enter);
    QDragMoveEvent move(at(p), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas, &move);
    QDropEvent event(at(p), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas, &event);
    return doc().components.rbegin()->first;
  }
  void click(Point p, Qt::KeyboardModifiers modifiers = {}) {
    QTest::mouseMove(canvas, at(p));
    QTest::mouseClick(canvas, Qt::LeftButton, modifiers, at(p));
  }
  void drag(Point from, Point to) {
    QTest::mouseMove(canvas, at(from));
    QTest::mousePress(canvas, Qt::LeftButton, {}, at(from));
    moveHeld({(from.x + to.x) / 2, (from.y + to.y) / 2});
    moveHeld(to);
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, at(to));
  }
  void moveHeld(Point p) { // QTest::mouseMove() does not report the button
    QMouseEvent event(QEvent::MouseMove, at(p), canvas->mapToGlobal(at(p)), Qt::NoButton, Qt::LeftButton, {});
    QApplication::sendEvent(canvas, &event);
  }
  void key(Qt::Key k, Qt::KeyboardModifiers modifiers = {}) {
    QTest::keyClick(&view, k, modifiers);
  }
  void trigger(const QString &text) {
    for (QAction *action : window.findChildren<QAction *>())
      if (action->text().remove('&').startsWith(text)) return action->trigger();
    FAIL("no action " << text.toStdString());
  }
};

} // namespace

TEST_CASE("a half adder can be drawn with the mouse", "[ui]") {
  Window w;
  const ItemId a = w.drop("switch", {-20, -6}), b = w.drop("switch", {-20, 4});
  const ItemId x = w.drop("xor", {0, -5}), n = w.drop("and", {0, 5});
  const ItemId sum = w.drop("led", {12, -5}), carry = w.drop("led", {12, 5});
  REQUIRE(w.doc().components.size() == 6);

  w.drag(w.pinAt(a, 0), w.pinAt(x, 0));                       // drag from pin to pin
  w.click(w.pinAt(b, 0)), w.click(w.pinAt(n, 1));             // click both pins
  w.click(w.pinAt(n, 0)), w.click({-14, -6});                 // end on the wire of A
  w.key(Qt::Key_W), w.click({-10, 4});                        // start on the wire of B
  w.click(w.pinAt(x, 1));
  w.key(Qt::Key_Escape);
  w.drag(w.pinAt(x, 2), w.pinAt(sum, 0));
  w.drag(w.pinAt(n, 2), w.pinAt(carry, 0));

  CHECK(w.connected(a, 0, x, 0));
  CHECK(w.connected(a, 0, n, 0));
  CHECK(w.connected(b, 0, x, 1));
  CHECK(w.connected(b, 0, n, 1));
  CHECK(w.connected(x, 2, sum, 0));
  CHECK(w.connected(n, 2, carry, 0));
  CHECK_FALSE(w.connected(a, 0, b, 0));
  CHECK_FALSE(w.connected(x, 2, n, 2));
  CHECK(w.doc().junctions.size() == 2);
  for (const auto &[id, wire] : w.doc().wires) {
    CAPTURE(id);
    CHECK(edit::overlap(w.doc(), edit::wirePath(w.doc(), wire), id) == 0);
  }

  if (const QString file = qEnvironmentVariable("SCREENSHOT"); !file.isEmpty()) {
    w.view.fitCircuit();
    w.window.grab().save(file);
    w.view.resetZoom();
  }

  // Moving the XOR gate changes no connection.
  const Point before = w.doc().components.at(x).position;
  w.view.fitCircuit();
  w.drag(before, before + Point{3, -4});
  CHECK(w.doc().components.at(x).position == before + Point{3, -4});
  CHECK(w.connected(a, 0, x, 0));
  CHECK(w.connected(b, 0, x, 1));
  CHECK(w.connected(x, 2, sum, 0));

  // Everything can be undone and done again.
  const io::Document finished = w.doc();
  while (w.window.editor().undoStack().canUndo()) w.trigger("Undo");
  CHECK(w.doc().components.empty());
  CHECK(w.doc().wires.empty());
  while (w.window.editor().undoStack().canRedo()) w.trigger("Redo");
  CHECK((w.doc() == finished));
}

TEST_CASE("corners, cancel and clicks on nothing", "[ui]") {
  Window w;
  const ItemId a = w.drop("switch", {-10, 0}), b = w.drop("led", {10, 0});
  w.click(w.pinAt(a, 0));
  w.click({0, 8});
  w.click(w.pinAt(b, 0));
  REQUIRE(w.doc().wires.size() == 1);
  CHECK(edit::segmentAt(edit::wirePath(w.doc(), w.doc().wires.begin()->second), {0, 8}));

  const int edits = w.window.editor().undoStack().count();
  w.click(w.pinAt(b, 0));
  w.key(Qt::Key_Escape);
  w.click({0, -10});
  w.click(w.pinAt(b, 0)), w.click(w.pinAt(b, 0)); // start and end on one pin
  w.key(Qt::Key_Escape);
  CHECK(w.window.editor().undoStack().count() == edits);
}

TEST_CASE("select, rotate, copy, paste and delete with the keyboard", "[ui]") {
  Window w;
  const ItemId a = w.drop("and", {-10, 0}), b = w.drop("or", {5, 0});
  w.click({-10, 0});
  CHECK(w.window.scene().selectedIds() == edit::Ids{a});
  w.key(Qt::Key_R);
  CHECK(w.doc().components.at(a).rotation == 1);
  w.key(Qt::Key_R, Qt::ShiftModifier);
  CHECK(w.doc().components.at(a).rotation == 0);
  w.key(Qt::Key_BracketRight);
  CHECK(w.doc().components.at(a).params.inputs == 3);
  w.key(Qt::Key_Right);
  CHECK(w.doc().components.at(a).position == Point{-9, 0});

  w.click({5, 0}, Qt::ControlModifier);
  CHECK(w.window.scene().selectedIds() == edit::Ids{a, b});
  w.key(Qt::Key_C, Qt::ControlModifier);
  w.key(Qt::Key_V, Qt::ControlModifier);
  CHECK(w.doc().components.size() == 4);
  CHECK(w.window.scene().selectedIds().size() == 2); // the copies
  w.key(Qt::Key_Delete);
  CHECK(w.doc().components.size() == 2);
  CHECK(w.doc().components.contains(a));

  w.drag({-18, -8}, {12, 8}); // selection rectangle
  CHECK(w.window.scene().selectedIds() == edit::Ids{a, b});
  w.drag({5, 0}, {7, 3}); // moves both
  CHECK(w.doc().components.at(a).position == Point{-7, 3});
  CHECK(w.doc().components.at(b).position == Point{7, 3});
}

TEST_CASE("a part of a wire can be moved sideways", "[ui]") {
  Window w;
  const ItemId a = w.drop("switch", {-10, 0}), b = w.drop("led", {10, 0});
  w.drag(w.pinAt(a, 0), w.pinAt(b, 0));
  w.drag({0, 0}, {0, 5});
  REQUIRE(w.doc().wires.size() == 1);
  CHECK(edit::segmentAt(edit::wirePath(w.doc(), w.doc().wires.begin()->second), {0, 5}));
  CHECK(w.connected(a, 0, b, 0));
}

TEST_CASE("the palette finds and places components", "[ui]") {
  Window w;
  auto *palette = w.window.findChild<Palette *>();
  auto *search = palette->findChild<QLineEdit *>();
  auto *list = palette->findChild<QListWidget *>();
  const auto visible = [&] {
    int count = 0;
    for (int i = 0; i < list->count(); ++i)
      count += !list->item(i)->isHidden() && !list->item(i)->data(Qt::UserRole).toString().isEmpty();
    return count;
  };
  CHECK(visible() == 15);
  QTest::keyClicks(search, "or");
  QTest::keyClick(search, Qt::Key_Return);
  REQUIRE(w.doc().components.size() == 1);
  CHECK(w.doc().components.begin()->second.type == "or");
  search->setText("inverter");
  CHECK(visible() == 1);
  search->setText("nothing like this");
  CHECK(visible() == 0);
  QTest::keyClick(search, Qt::Key_Return);
  CHECK(w.doc().components.size() == 1);
}

TEST_CASE("the wheel zooms and the middle button pans", "[ui]") {
  Window w;
  const double zoom = w.view.transform().m11();
  const QPoint middle = w.canvas->rect().center();
  QWheelEvent wheel(middle, w.canvas->mapToGlobal(middle), {}, {0, 240}, Qt::NoButton, {}, Qt::NoScrollPhase, false);
  QApplication::sendEvent(w.canvas, &wheel);
  CHECK(w.view.transform().m11() > zoom);

  const QPointF before = w.view.mapToScene(middle);
  QTest::mousePress(w.canvas, Qt::MiddleButton, {}, middle);
  QTest::mouseMove(w.canvas, middle + QPoint(50, 30));
  QTest::mouseRelease(w.canvas, Qt::MiddleButton, {}, middle + QPoint(50, 30));
  const QPointF after = w.view.mapToScene(middle + QPoint(50, 30));
  CHECK((after - before).manhattanLength() < 2);
}
