// SPDX-License-Identifier: GPL-3.0-or-later
#include "palette.h"
#include "ui_window.h"

#include <QLineEdit>
#include <QSettings>
#include <QTreeWidget>

using namespace test_ui;

TEST_CASE("a half adder can be drawn with the mouse", "[ui]") {
  Window w;
  const auto [a, b, x, n, sum, carry] = w.drawHalfAdder();
  REQUIRE(w.doc().components.size() == 6);

  CHECK(w.connected(a, 0, x, 0));
  CHECK(w.connected(a, 0, n, 0));
  CHECK(w.connected(b, 0, x, 1));
  CHECK(w.connected(b, 0, n, 1));
  CHECK(w.connected(x, 2, sum, 0));
  CHECK(w.connected(n, 2, carry, 0));
  CHECK_FALSE(w.connected(a, 0, b, 0));
  CHECK_FALSE(w.connected(x, 2, n, 2));
  CHECK(w.doc().junctions.size() == 2);
  w.checkNoClashes();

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
  auto *tree = palette->findChild<QTreeWidget *>();
  const auto visible = [&] {
    int count = 0;
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
      for (int row = 0; row < tree->topLevelItem(i)->childCount(); ++row) count += !tree->topLevelItem(i)->child(row)->isHidden();
    return count;
  };
  CHECK(visible() == 29 + 4 * 6); // and six gates each with 3, 4, 6 and 8 inputs
  QTest::keyClicks(search, "or");
  QTest::keyClick(search, Qt::Key_Return);
  REQUIRE(w.doc().components.size() == 1);
  CHECK(w.doc().components.begin()->second.type == "or");
  search->setText("inverter");
  CHECK(visible() == 1);
  search->setText("nand 3");
  CHECK(visible() == 1);
  search->setText("flip");
  CHECK(visible() == 3);
  search->setText("nothing like this");
  CHECK(visible() == 0);
  QTest::keyClick(search, Qt::Key_Return);
  CHECK(w.doc().components.size() == 1);
}

TEST_CASE("the groups of the palette open and close", "[ui]") {
  QSettings().remove("palette");
  const auto title = [](Window &w, const QString &name) {
    auto *tree = w.window.findChild<Palette *>()->findChild<QTreeWidget *>();
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
      if (tree->topLevelItem(i)->text(0).startsWith(name + " (")) return tree->topLevelItem(i);
    throw std::runtime_error("no such group");
  };
  {
    Window w;
    auto *tree = w.window.findChild<Palette *>()->findChild<QTreeWidget *>();
    auto *search = w.window.findChild<Palette *>()->findChild<QLineEdit *>();
    QTreeWidgetItem *gates = title(w, "Gates"), *wide = title(w, "Gates with more inputs");
    CHECK(gates->isExpanded());
    CHECK_FALSE(wide->isExpanded());
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(gates).center());
    CHECK_FALSE(gates->isExpanded());
    // A search opens the groups it needs, and only for its own time.
    search->setText("nand");
    CHECK(gates->isExpanded());
    CHECK(wide->isExpanded());
    CHECK(title(w, "Inputs")->isHidden());
    search->clear();
    CHECK_FALSE(gates->isExpanded());
    CHECK_FALSE(wide->isExpanded());
    CHECK(title(w, "Inputs")->isExpanded());
    CHECK_FALSE(title(w, "Inputs")->isHidden());
  }
  Window again; // remembered
  CHECK_FALSE(title(again, "Gates")->isExpanded());
  CHECK(title(again, "Inputs")->isExpanded());
  QSettings().remove("palette");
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
