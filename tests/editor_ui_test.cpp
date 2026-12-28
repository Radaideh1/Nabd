// SPDX-License-Identifier: GPL-3.0-or-later
#include "palette.h"
#include "ui_window.h"

#include <QImage>
#include <QLineEdit>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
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
  CHECK(visible() == 302 + 4 * 6 + 20); // and six gates each with 3, 4, 6 and 8 inputs, and the lab kit
  QTest::keyClicks(search, "or");
  QTest::keyClick(search, Qt::Key_Return);
  REQUIRE(w.doc().components.size() == 1);
  CHECK(w.doc().components.begin()->second.type == "or");
  search->setText("inverter");
  CHECK(visible() == 10); // three symbols of NOT, 7404 05 06 14 16, 4000 and 4069
  search->setText("nand 3");
  CHECK(visible() == 4); // and the chips 7410, 7412 and 4023, but not the 7437
  search->setText("jk flip");
  CHECK(visible() == 9); // the 4035 is a register with JK inputs, beside the flip-flops
  for (const char *name : {"74LS163", "sn74hc163n", "74163"}) {
    search->setText(name);
    CHECK(visible() == 1);
  }
  search->setText("CD4017BE");
  CHECK(visible() == 1);
  search->setText("7400");
  CHECK(visible() == 1);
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
    tree->scrollToItem(gates, QAbstractItemView::PositionAtTop); // the list is longer than the window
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

// Every pixel the view asks for must be covered, also those that the area only
// touches. This is what left lines on screens with a scale of 125 %.
TEST_CASE("the background covers what was there before", "[ui][paint]") {
  struct Open : EditorScene {
    using EditorScene::drawBackground;
  };
  Window w;
  for (const double scale : {1.0, 1.25, 1.6, 2.0}) {
    for (const double part : {0.0, 0.2, 0.5, 0.8}) {
      QImage image(60, 60, QImage::Format_RGB32);
      image.fill(Qt::red);
      QPainter g(&image);
      g.setRenderHint(QPainter::Antialiasing);
      g.setClipRect(10, 10, 40, 40);
      g.scale(scale, scale);
      const QRectF area(QPointF(10 + part, 10 + part) / scale, QPointF(49 + part, 49 + part) / scale);
      (w.window.scene().*(&Open::drawBackground))(&g, area);
      g.end();
      int red = 0;
      for (int y = 10; y < 50; ++y)
        for (int x = 10; x < 50; ++x) red += qRed(image.pixel(x, y)) > qBlue(image.pixel(x, y)) + 8;
      CAPTURE(scale, part);
      CHECK(red == 0);
    }
  }
}

// Compares what is on the screen after moves with a fresh drawing. With a scaled
// screen the edges of a repainted area lie between two pixels, at a place that
// depends on the position of the view. The screen of the tests never showed the
// lines, a real one did: set QT_QPA_PLATFORM=windows to check there.
TEST_CASE("moving leaves nothing behind on the screen", "[ui][paint]") {
  Window w;
  w.window.resize(760, 520); // all of it on the screen of the test
  w.window.simulation().setRunning(false);
  const auto onScreen = [&w] {
    QApplication::processEvents();
    return w.window.screen()->grabWindow(w.window.winId()).toImage().convertToFormat(QImage::Format_RGB32);
  };
  w.drop("segdecoder", {0, 0});
  w.click({0, 0});
  int x = 0;
  for (int shift = 0; shift < 8; ++shift) {
    w.view.horizontalScrollBar()->setValue(w.view.horizontalScrollBar()->value() + 1);
    w.view.verticalScrollBar()->setValue(w.view.verticalScrollBar()->value() + 1);
    QTest::mousePress(w.canvas, Qt::LeftButton, {}, w.at({x, 0}));
    const int step = x == 0 ? 1 : -1;
    for (int i = 0; i < 6; ++i) {
      w.moveHeld({x += step, 0});
      QApplication::processEvents();
    }
    QTest::mouseRelease(w.canvas, Qt::LeftButton, {}, w.at({x, 0}));
    const QImage moved = onScreen();
    w.canvas->update();
    const QImage fresh = onScreen();
    REQUIRE(moved.size() == fresh.size());
    REQUIRE(moved.width() >= 760);
    int different = 0;
    for (int row = 0; row < moved.height(); ++row)
      for (int column = 0; column < moved.width(); ++column) different += moved.pixel(column, row) != fresh.pixel(column, row);
    if (const QString folder = qEnvironmentVariable("SCREENSHOTS"); different > 0 && !folder.isEmpty()) moved.save(folder + "/moved.png");
    CAPTURE(shift, w.canvas->devicePixelRatioF());
    CHECK(different == 0);
  }
}
