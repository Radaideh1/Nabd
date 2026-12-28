// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Drives the real window with mouse and keyboard events.
#include "edit.h"
#include "editor_view.h"
#include "main_window.h"

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QtTest/QTest>

namespace test_ui {

using namespace app;
using io::ItemId;
using io::Point;
using io::WireEnd;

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
  // Places and wires a half adder in several ways.
  struct HalfAdder {
    ItemId a, b, xorGate, andGate, sum, carry;
  };
  HalfAdder drawHalfAdder() {
    const ItemId a = drop("switch", {-20, -6}), b = drop("switch", {-20, 4});
    const ItemId x = drop("xor", {0, -5}), n = drop("and", {0, 5});
    const ItemId sum = drop("led", {12, -5}), carry = drop("led", {12, 5});
    drag(pinAt(a, 0), pinAt(x, 0));                // drag from pin to pin
    click(pinAt(b, 0)), click(pinAt(n, 1));        // click both pins
    click(pinAt(n, 0)), click({-14, -6});          // end on the wire of A
    key(Qt::Key_W), click({-10, 4});               // start on the wire of B
    click(pinAt(x, 1));
    key(Qt::Key_Escape);
    drag(pinAt(x, 2), pinAt(sum, 0));
    drag(pinAt(n, 2), pinAt(carry, 0));
    return {a, b, x, n, sum, carry};
  }
  // No wire looks connected to something it is not connected to.
  void checkNoClashes() {
    for (const auto &[id, wire] : doc().wires) {
      CAPTURE(id);
      CHECK(edit::clashes(doc(), edit::wirePath(doc(), wire), id) == 0);
    }
  }
  void screenshot(const char *name) { // only when a folder is given
    if (const QString folder = qEnvironmentVariable("SCREENSHOTS"); !folder.isEmpty()) {
      QApplication::processEvents();
      window.grab().save(folder + '/' + name + ".png");
    }
  }
  void key(Qt::Key k, Qt::KeyboardModifiers modifiers = {}) {
    QTest::keyClick(&view, k, modifiers);
  }
  void trigger(const QString &text) {
    // The exact text first: "Run" is not the example "Running light".
    for (const bool exact : {true, false})
      for (QAction *action : window.findChildren<QAction *>())
        if (const QString name = action->text().remove('&'); exact ? name == text : name.startsWith(text)) return action->trigger();
    FAIL("no action " << text.toStdString());
  }
};

} // namespace test_ui
