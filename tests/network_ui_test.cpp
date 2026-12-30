// SPDX-License-Identifier: GPL-3.0-or-later
// Parts of a network and the dashboard, in the real window.
#include "network_dialog.h"
#include "network_panel.h"
#include "palette.h"
#include "ui_lab.h"
#include "web_page.h"

#include <QCheckBox>
#include <QDockWidget>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QTextBrowser>

using namespace test_ui;

namespace {

struct Net : Lab {
  io::Document next = {};
  ItemId add(const char *type, Point at, std::map<std::string, std::string> texts = {}) {
    const ItemId id = edit::addComponent(next, type, at);
    for (auto &[key, text] : texts) next.components.at(id).texts[key] = text;
    return id;
  }
  ItemId board(Point at, const std::string &code) {
    const ItemId id = add("esp32", at);
    next.components.at(id).code = code;
    return id;
  }
  void start() {
    window.editor().apply("network", next);
    window.view().fitCircuit();
    QApplication::processEvents();
  }
  NetworkPanel &panel() { return *window.findChild<NetworkPanel *>(); }
  QString page() { return panel().findChild<QTextBrowser *>("page")->toPlainText().simplified(); }
  QString state() { return panel().findChild<QLabel *>("state")->text(); }
};
const std::string kServer = R"(#include <WiFi.h>
WiFiServer server(80);
void setup() { Serial.begin(115200); WiFi.begin("lab", "secret123"); while (WiFi.status() != WL_CONNECTED) delay(100); server.begin(); }
void loop() {
  WiFiClient c = server.accept();
  if (!c) return;
  Serial.println(c.readStringUntil('\r'));
  c.println("HTTP/1.1 200 OK\nContent-Type: text/html\nConnection: close\n");
  c.println("<h1>Lamp</h1><p><a href=\"/on\"><button>ON</button></a><form action=\"/set\">Level: <input type=\"range\" name=\"v\" value=\"30\"><input type=\"submit\" value=\"Go\"></form><script>x()</script>");
  c.stop();
}
)";

} // namespace

TEST_CASE("The small browser takes a page apart", "[network-ui]") {
  const WebPage p = readPage(R"~(<!DOCTYPE html><html><head><title>My &amp; board</title><meta http-equiv="refresh" content="5; url='/x'"></head><body><!-- <form> -->
    <button onclick="location.href='/on'">On</button><button onclick="f()">No</button>
    <form action='/save' method=POST>Name: <input name=who placeholder="you"><input type="password" name="pw" placeholder="Password">
    <select name="c"><option value="1">One<option value="2" selected>Two</select><input type="checkbox" name="b" checked><input type="hidden" name="h" value="a&quot;b"><button type="submit" name="go" value="1">Save it</button></form>)~");
  CHECK(p.title == "My & board");
  CHECK(p.refresh == 5);
  CHECK(p.refreshTo == "/x");
  CHECK(p.scripts);
  CHECK(p.html.contains("<a href=\"/on\">"));
  REQUIRE(p.forms.size() == 1);
  const WebForm &f = p.forms[0];
  CHECK(f.post);
  CHECK(f.action == "/save");
  REQUIRE(f.fields.size() == 6);
  CHECK(f.fields[0].label == "Name:");
  CHECK(f.fields[1].secret);
  CHECK(f.fields[1].label == "Password");
  CHECK(f.fields[2].choices == QStringList{"One", "Two"});
  CHECK(f.fields[2].value == "2");
  CHECK(f.fields[3].checked);
  CHECK(f.fields[4].value == "a\"b");
  CHECK(f.fields[5].label == "Save it");
  CHECK(readPage("<form><input").forms.size() == 1); // what is not complete does no harm
  CHECK(readPage("").html.isEmpty());

  CHECK(encoded({{"a b", "1&2"}, {"c", QString::fromUtf8("ä")}}) == "a+b=1%262&c=%C3%A4");
  CHECK(follow("http://server/a/b?x=1", "c") == "http://server/a/c");
  CHECK(follow("http://server/a", "/on") == "http://server/on");
  CHECK(follow("http://server/a", "http://1.2.3.4/z#top") == "http://1.2.3.4/z");
}

TEST_CASE("The page of a board opens, with its links and forms", "[network-ui]") {
  Net w;
  w.add("router", {-20, -10});
  const ItemId board = w.board({10, 0}, kServer);
  w.start();
  w.run(3);
  CHECK(w.sim.programNotes(board).empty());
  w.trigger("Network");
  w.panel().open("192.168.1.100");
  CHECK(w.state().contains("paused"));
  w.run(0.3);
  CHECK(w.page().contains("Lamp"));
  CHECK(w.page().contains("ON"));
  CHECK(w.state().contains("JavaScript"));
  w.screenshot("network_browser");
  auto *slider = w.panel().findChild<QSlider *>();
  REQUIRE(slider);
  slider->setValue(70);
  for (auto *button : w.panel().findChildren<QPushButton *>())
    if (button->text() == "Go") {
      button->click();
      break;
    }
  w.run(0.3);
  emit w.panel().findChild<QTextBrowser *>("page")->anchorClicked(QUrl("/on"));
  w.run(0.3);
  w.window.board().showBoard(board);
  CHECK(w.monitor() == "GET / HTTP/1.1\nGET /set?v=70 HTTP/1.1\nGET /on HTTP/1.1\n");
  w.panel().open("nobody");
  CHECK(w.state().contains("nobody"));
}

TEST_CASE("A part of the network is edited in one window", "[network-ui]") {
  io::Document doc;
  const ItemId router = edit::addComponent(doc, "router", {}), web = edit::addComponent(doc, "web_server", {}), gauge = edit::addComponent(doc, "dash_gauge", {}), slider = edit::addComponent(doc, "dash_slider", {});
  const auto type = [](QDialog &d, const char *field, const QString &text) {
    auto *line = d.findChild<QLineEdit *>(field);
    REQUIRE(line);
    line->selectAll();
    QTest::keyClicks(line, text);
  };
  const auto ok = [](QDialog &d) {
    for (auto *b : d.findChildren<QPushButton *>())
      if (b->text().remove('&') == "OK") return b->isEnabled();
    FAIL_CHECK("no OK");
    return false;
  };
  {
    NetworkDialog d(doc.components.at(router));
    CHECK(ok(d));
    type(d, "password", "short");
    CHECK_FALSE(ok(d));
    type(d, "password", "long enough");
    type(d, "name", " home ");
    CHECK(ok(d));
    d.findChild<QCheckBox *>()->click();
    CHECK(d.texts().at("name") == "home");
    CHECK(d.texts().at("password") == "long enough");
    CHECK(d.values() == std::vector<double>{0});
    type(d, "name", " ");
    CHECK_FALSE(ok(d));
  }
  {
    NetworkDialog d(doc.components.at(web));
    CHECK(d.findChild<QListWidget *>("pages")->count() == 1);
    type(d, "path", "weather");
    for (auto *b : d.findChildren<QPushButton *>())
      if (b->text() == "&Add") b->click();
    d.findChild<QPlainTextEdit *>("page")->setPlainText("sun");
    CHECK(d.texts().at("/weather") == "sun");
    CHECK(d.texts().at("/data") == "{\"temperature\": 21.5}");
    for (auto *b : d.findChildren<QPushButton *>())
      if (b->text() == "&Remove") b->click();
    CHECK_FALSE(d.texts().contains("/weather"));
    d.show();
    if (const QString folder = qEnvironmentVariable("SCREENSHOTS"); !folder.isEmpty()) d.grab().save(folder + "/network_dialog.png");
  }
  {
    NetworkDialog d(doc.components.at(gauge));
    type(d, "Highest value", "-5");
    CHECK_FALSE(ok(d));
    type(d, "Highest value", "50");
    type(d, "topic", "a/+");
    CHECK(ok(d));
    CHECK(d.values() == std::vector<double>{0, 50});
  }
  {
    NetworkDialog d(doc.components.at(slider));
    type(d, "topic", "a/#");
    CHECK_FALSE(ok(d));
  }
}

TEST_CASE("The dashboard is operated with the mouse, and a double-click elsewhere edits it", "[network-ui]") {
  Net w;
  const ItemId broker = w.add("mqtt_broker", {-20, 0});
  const ItemId button = w.add("dash_switch", {0, -8}, {{"topic", "lamp"}, {"title", "Lamp"}}), slider = w.add("dash_slider", {0, 2}, {{"topic", "speed"}, {"unit", "%"}});
  const ItemId value = w.add("dash_value", {20, -8}, {{"topic", "lamp"}}), gauge = w.add("dash_gauge", {20, 4}, {{"topic", "speed"}}), curve = w.add("dash_curve", {42, 0}, {{"topic", "speed"}});
  w.add("router", {-20, 14});
  w.add("web_server", {-4, 14});
  w.start();
  w.run(0.1);
  // Where they stand is told at once.
  CHECK(w.sim.widget(value)->text == "0");
  CHECK(w.sim.widget(gauge)->value == 0);
  w.click({0, -7});
  w.run(0.1);
  CHECK(w.sim.widget(value)->text == "1");
  w.click({4, -10}); // the title: only selects
  w.run(0.1);
  CHECK(w.sim.widget(value)->text == "1");
  for (const int x : {-3, 0, 4, 2}) {
    w.click({x, 2});
    w.run(5);
  }
  CHECK(w.sim.widget(gauge)->value == 70);
  CHECK(w.sim.widget(curve)->history.size() == 5);
  w.click({60, 30});
  w.screenshot("network_dashboard");
  w.trigger("Dark");
  w.screenshot("network_dashboard_dark");
  w.trigger("Light");
  // The broker forgets, and hears it again.
  const QPoint knob = w.at({-20, 4});
  QTest::mouseClick(w.canvas, Qt::LeftButton, {}, knob);
  CHECK(w.sim.inputPosition(broker) == core::Logic::Zero);
  w.click({0, -7});
  w.run(0.1);
  CHECK(w.sim.widget(value)->text == "1");
  QTest::mouseClick(w.canvas, Qt::LeftButton, {}, knob);
  w.run(0.1);
  CHECK(w.sim.widget(value)->text == "0");
  CHECK(w.sim.inputPosition(button) == core::Logic::Zero);
  CHECK(w.sim.number(slider) == 70);

  int asked = 0;
  QObject::connect(&w.window.scene(), &EditorScene::detailsRequested, &w.window, [&] { ++asked; });
  QTimer::singleShot(200, &w.window, [] {
    if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) dialog->reject();
  });
  QTest::mouseDClick(w.canvas, Qt::LeftButton, {}, w.at({4, -10}));
  CHECK(asked == 1);
  QTest::qWait(300);
  QTest::mouseDClick(w.canvas, Qt::LeftButton, {}, w.at({0, -7}));
  CHECK(asked == 1);
}

TEST_CASE("The examples of the network do what they say", "[network-ui]") {
  Net w;
  const auto part = [&](const char *topic) {
    for (const auto &[id, c] : w.doc().components)
      if (const auto t = c.texts.find("topic"); t != c.texts.end() && t->second == topic) return id;
    throw std::runtime_error("no such topic");
  };
  const auto boards = [&] {
    std::vector<ItemId> all;
    for (const auto &[id, c] : w.doc().components)
      if (c.type == "esp32") all.push_back(id);
    return all;
  };
  const auto quiet = [&] {
    for (const ItemId id : boards()) CHECK(w.sim.programNotes(id).empty());
  };

  w.open("Weather through MQTT");
  w.run(4);
  const ItemId gauge = part("garden/temperature"), lamp = part("garden/lamp");
  CHECK(w.sim.widget(gauge)->value > 15);
  CHECK(w.sim.widget(part("garden/note"))->text == "all good");
  const auto light = [&] {
    for (const auto &[id, c] : w.doc().components)
      if (c.type == "lightdiode") return w.sim.load(id) > 0.1;
    return false;
  };
  CHECK_FALSE(light());
  w.sim.toggle(lamp);
  w.run(0.3);
  CHECK(light());
  w.checkNoClashes();
  w.window.findChild<QDockWidget *>("network")->raise();
  CHECK(w.panel().findChild<QPlainTextEdit *>("network")->toPlainText().contains("garden/lamp"));
  w.screenshot("network_mqtt");
  quiet();

  w.open("Lamp in the browser");
  w.run(2);
  CHECK(w.monitor().contains("Open http://192.168.1.100"));
  w.panel().open("192.168.1.100");
  w.run(0.3);
  CHECK(w.page().contains("It shines with 0 %"));
  emit w.panel().findChild<QTextBrowser *>("page")->anchorClicked(QUrl("/on"));
  w.run(0.3);
  CHECK(w.page().contains("It shines with 100 %"));
  CHECK(light());
  w.window.findChild<QDockWidget *>("network")->raise();
  w.screenshot("network_lamp");
  quiet();

  w.open("Umbrella lamp");
  w.run(3);
  CHECK(w.monitor().contains("clouds, 14.5 C, rain 80 %"));
  CHECK(light());
  quiet();

  w.open("Clock from the network");
  w.run(3);
  CHECK(w.monitor().contains("Friday, 01 January 2027 15:00:0"));
  w.screenshot("network_clock");
  quiet();

  w.open("Remote button with ESP-NOW");
  w.run(1);
  CHECK_FALSE(light());
  const ItemId button = w.find("pushcontact", "Button");
  w.sim.pressButton(button);
  w.run(0.2);
  CHECK(light());
  w.screenshot("network_espnow");
  quiet();
}

TEST_CASE("The phone connects to a board over Bluetooth and writes a value", "[network-ui]") {
  Net w;
  w.board({0, 0}, R"(#include <BLEDevice.h>
BLECharacteristic *c;
class Heard : public BLECharacteristicCallbacks { void onWrite(BLECharacteristic *v) { v->setValue("got " + v->getValue()); } };
void setup() {
  BLEDevice::init("lamp");
  BLEService *s = BLEDevice::createServer()->createService("1234");
  c = s->createCharacteristic("abcd", BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE);
  c->setCallbacks(new Heard());
  c->setValue("off");
  BLEDevice::startAdvertising();
}
void loop() {})");
  w.start();
  w.run(0.3);
  w.trigger("Network");
  auto *devices = w.panel().findChild<QListWidget *>("phoneDevices");
  REQUIRE(devices->count() == 1);
  CHECK(devices->item(0)->text() == "lamp");
  w.panel().findChild<QPushButton *>("phoneConnect")->click();
  auto *values = w.panel().findChild<QListWidget *>("phoneValues");
  REQUIRE(values->count() == 1);
  CHECK(values->item(0)->text() == "abcd:  off");
  w.panel().findChild<QLineEdit *>("phoneText")->setText("on");
  w.panel().findChild<QPushButton *>("phoneWrite")->click();
  w.run(0.3);
  CHECK(values->item(0)->text() == "abcd:  got on");
}

TEST_CASE("The examples of radio and industrial links do what they say", "[network-ui]") {
  Net w;
  const auto part = [&](const char *topic) {
    for (const auto &[id, c] : w.doc().components)
      if (c.texts.contains("topic") && c.texts.at("topic") == topic) return id;
    return ItemId{0};
  };
  w.open("Sensor node and gateway with LoRa");
  w.run(6);
  REQUIRE(part("field/temperature") != 0);
  CHECK(w.sim.widget(part("field/temperature"))->text.size() >= 3);
  w.checkNoClashes();
  for (const auto &[id, c] : w.doc().components)
    if (c.type == "esp32") CHECK(w.sim.programNotes(id).empty());

  for (const auto &[name, expected] : {std::pair{"Sensor on RS-485 with Modbus", " C, "}, std::pair{"Two boards on CAN", "0x123: "}, std::pair{"Position from GPS", "31.95"}}) {
    CAPTURE(name);
    w.open(name);
    w.run(3);
    // The monitor shows one board; on CAN the second one hears.
    ItemId shown = 0;
    for (const auto &[id, c] : w.doc().components)
      if (c.type == "esp32") shown = id;
    w.window.board().showBoard(shown);
    w.run(1.5);
    INFO(w.monitor().toStdString());
    CHECK(w.monitor().contains(expected));
  }
}
