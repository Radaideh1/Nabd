// SPDX-License-Identifier: GPL-3.0-or-later
// Project files, from random documents to the File menu of the real window.
#include "core/components.h"
#include "document_check.h"
#include "io/project_file.h"
#include "symbols.h"
#include "ui_window.h"

#include <QAbstractButton>
#include <QFile>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTimer>

#include <random>

using namespace test_ui;
using core::Logic;

namespace {

const core::Registry &registry() {
  static const core::Registry r = [] {
    core::Registry reg;
    core::registerComponents(reg);
    return reg;
  }();
  return r;
}

io::Document randomDocument(std::mt19937 &rng) {
  const auto pick = [&rng](std::size_t n) { return static_cast<int>(rng() % n); };
  io::Document doc;
  std::vector<ItemId> ids;
  for (int i = 0; i < 12; ++i) {
    ids.push_back(edit::addComponent(doc, symbols()[static_cast<std::size_t>(pick(symbols().size()))].type, {pick(80) - 40, pick(60) - 30}));
    edit::rotateItems(doc, {ids.back()}, pick(4));
    edit::setInputs(doc, {ids.back()}, static_cast<std::uint32_t>(2 + pick(7)));
    if (pick(2)) edit::setLabel(doc, ids.back(), "Teil " + std::to_string(pick(100)));
    doc.components[ids.back()].params.initial = static_cast<Logic>(pick(4));
  }
  const auto anyPin = [&] {
    ItemId id = 0;
    do id = ids[static_cast<std::size_t>(pick(ids.size()))];
    while (edit::pinCount(doc.components.at(id)) == 0); // parts of the network have none
    return WireEnd::ofPin(id, static_cast<std::uint32_t>(pick(edit::pinCount(doc.components.at(id)))));
  };
  for (int i = 0; i < 15; ++i) {
    WireEnd from = anyPin();
    const WireEnd to = anyPin();
    if (i % 3 == 2 && !doc.wires.empty()) {
      const auto &[id, wire] = *doc.wires.rbegin();
      const edit::Path path = edit::wirePath(doc, wire);
      from = edit::splitWire(doc, id, {(path[0].x + path[1].x) / 2, (path[0].y + path[1].y) / 2});
    }
    edit::addWire(doc, from, to, edit::route(doc, edit::routeEnd(doc, from), edit::routeEnd(doc, to)));
  }
  edit::removeItems(doc, {ids[0]});
  return doc;
}

struct Files : Window {
  QTemporaryDir folder;
  QString path(const char *name) { return folder.filePath(QString::fromUtf8(name)); }

  // Presses a button of the next message box, and keeps its text.
  QString message;
  void answerNext(QMessageBox::StandardButton button) {
    message.clear();
    QTimer::singleShot(0, &window, [this, button] {
      auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (!box) return;
      message = box->text();
      box->button(button)->click();
    });
  }
  void write(const QString &file, const QByteArray &text) {
    QFile f(file);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(text);
  }
};

} // namespace

TEST_CASE("random documents survive saving and loading unchanged", "[files]") {
  std::size_t wires = 0, junctions = 0;
  for (std::uint32_t seed = 0; seed < 100; ++seed) {
    std::mt19937 rng(seed);
    const io::Document doc = randomDocument(rng);
    REQUIRE(problem(doc) == "");
    io::Document loaded = io::fromJson(io::toJson(doc), registry());
    CAPTURE(seed);
    REQUIRE((loaded == doc));
    edit::repair(loaded);
    REQUIRE((loaded == doc)); // nothing to repair in our own files
    wires += doc.wires.size();
    junctions += doc.junctions.size();
  }
  CHECK(wires > 1000);
  CHECK(junctions > 100);
}

TEST_CASE("damaged files are refused or give a usable document", "[files]") {
  int refused = 0, accepted = 0;
  for (std::uint32_t seed = 0; seed < 1500; ++seed) {
    std::mt19937 rng(seed);
    static const std::string good = [] {
      std::mt19937 first(1);
      return io::toJson(randomDocument(first));
    }();
    std::string text = good;
    for (std::uint32_t i = 0; i <= seed % 3; ++i) {
      const std::size_t at = rng() % text.size();
      switch (rng() % 6) { // half of the damage hits numbers
      case 0: text[at] = static_cast<char>(rng()); break;
      case 1: text.erase(at, 1 + rng() % 40); break;
      case 2: text.insert(at, text.substr(rng() % text.size(), rng() % 40)); break;
      default: // another number: likely to be good JSON with bad content
        if (const std::size_t digit = text.find_first_of("0123456789", at); digit != std::string::npos)
          text[digit] = static_cast<char>('0' + rng() % 10);
      }
    }
    CAPTURE(seed);
    try {
      io::Document doc = io::fromJson(text, registry());
      edit::repair(doc);
      REQUIRE(problem(doc) == "");
      Simulation sim;
      sim.setDocument(doc);
      sim.advance(0.05);
      ++accepted;
    } catch (const io::LoadError &error) {
      REQUIRE(std::string(error.what()).size() > 10);
      ++refused;
    }
  }
  CHECK(refused > 300);
  CHECK(accepted > 100);
}

TEST_CASE("wires that do not fit the symbols are drawn again", "[files]") {
  io::Document doc;
  const ItemId a = edit::addComponent(doc, "switch", {0, 0}), b = edit::addComponent(doc, "led", {20, 10});
  doc.wires[doc.nextId++] = {WireEnd::ofPin(a, 0), WireEnd::ofPin(b, 0), {{7, 3}}};
  CHECK(problem(doc) != "");
  edit::repair(doc);
  CHECK(problem(doc) == "");
  CHECK(edit::connected(doc, WireEnd::ofPin(a, 0), WireEnd::ofPin(b, 0)));
}

TEST_CASE("a half adder can be saved and opened again", "[files]") {
  Files w;
  const auto h = w.drawHalfAdder();
  w.click({-20, -6}); // switch A on
  CHECK(w.window.isWindowModified());
  const QString file = w.path("نصف جامع.circuit"); // any language works
  REQUIRE(w.window.saveFile(file));
  CHECK_FALSE(w.window.isWindowModified());
  CHECK(w.window.windowTitle().contains("نصف جامع.circuit"));
  const io::Document saved = w.doc();

  Files other;
  other.drop("clock", {0, 0});
  other.click({0, 0});
  REQUIRE(other.window.openFile(file));
  CHECK((other.doc().wires == saved.wires));
  CHECK((other.doc().junctions == saved.junctions));
  CHECK(other.doc().components.size() == 6);
  CHECK_FALSE(other.window.isWindowModified());
  CHECK_FALSE(other.window.editor().undoStack().canUndo());
  // It works, with the switch as it was left.
  Simulation &sim = other.window.simulation();
  CHECK(sim.inputPosition(h.a) == Logic::One);
  CHECK(sim.inputPosition(h.b) == Logic::Zero);
  CHECK(QTest::qWaitFor([&] { return sim.pinValue(h.sum, 0) == Logic::One; }, 3000));
  CHECK(sim.pinValue(h.carry, 0) == Logic::Zero);

  // Saved again, the file is the same.
  const QString second = other.path("again.circuit");
  REQUIRE(other.window.saveFile(second));
  QFile f1(file), f2(second);
  REQUIRE((f1.open(QIODevice::ReadOnly) && f2.open(QIODevice::ReadOnly)));
  CHECK((f1.readAll() == f2.readAll()));
}

TEST_CASE("opening the same project again forgets the switch positions", "[files]") {
  Files w;
  const ItemId s = w.drop("switch", {0, 0});
  REQUIRE(w.window.saveFile(w.path("one.circuit")));
  w.click({0, 0});
  CHECK(w.window.simulation().inputPosition(s) == Logic::One);
  REQUIRE(w.window.openFile(w.path("one.circuit")));
  CHECK(w.window.simulation().inputPosition(s) == Logic::Zero);
}

TEST_CASE("a file that cannot be opened shows an error and changes nothing", "[files]") {
  Files w;
  w.drop("and", {0, 0});
  const io::Document before = w.doc();
  w.write(w.path("bad.circuit"), "{\"format\": ");
  w.write(w.path("photo.circuit"), QByteArray("\x89PNG\r\n\x1a\n\0\0", 10));
  for (const char *name : {"bad.circuit", "photo.circuit", "missing.circuit"}) {
    CAPTURE(name);
    w.answerNext(QMessageBox::Ok);
    CHECK_FALSE(w.window.openFile(w.path(name)));
    CHECK(w.message.contains(name));
    CHECK((w.doc() == before));
    CHECK(w.window.filePath().isEmpty());
    CHECK(w.window.isWindowModified());
  }
  w.answerNext(QMessageBox::Ok);
  CHECK_FALSE(w.window.saveFile(w.path("no such folder/x.circuit")));
  CHECK(w.message.contains("could not be saved"));
  CHECK(w.window.isWindowModified());
}

TEST_CASE("closing asks about unsaved changes", "[files]") {
  Files w;
  const auto closes = [&](QMessageBox::StandardButton answer) {
    w.window.show();
    w.answerNext(answer);
    const bool closed = w.window.close();
    QApplication::processEvents(); // an answer that was not needed
    return closed;
  };
  CHECK(closes(QMessageBox::Cancel)); // nothing to lose, no question
  CHECK(w.message.isEmpty());

  w.window.show();
  w.drop("and", {0, 0});
  REQUIRE(w.window.saveFile(w.path("p.circuit")));
  w.drop("or", {10, 0});
  CHECK_FALSE(closes(QMessageBox::Cancel));
  CHECK(w.message.contains("save the changes"));
  CHECK(closes(QMessageBox::Save));
  CHECK_FALSE(w.window.isWindowModified());

  Files other;
  REQUIRE(other.window.openFile(w.path("p.circuit")));
  CHECK(other.doc().components.size() == 2);
  other.trigger("Select all");
  other.key(Qt::Key_Delete);
  other.answerNext(QMessageBox::Discard);
  other.trigger("New");
  CHECK(other.message.contains("save the changes"));
  CHECK(other.doc().components.empty());
  CHECK(other.window.filePath().isEmpty());
  CHECK_FALSE(other.window.isWindowModified());

  // Undoing back to the saved state leaves nothing to save.
  other.drop("and", {0, 0});
  CHECK(other.window.isWindowModified());
  other.trigger("Undo");
  CHECK_FALSE(other.window.isWindowModified());
}
