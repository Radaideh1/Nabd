// SPDX-License-Identifier: GPL-3.0-or-later
// Programs that use HTTP, MQTT and JSON, with the parts of the network and the dashboard.
#include "lab.h"

using namespace test;

namespace {

const std::string kHttp = "#include <HTTPClient.h>\n", kServer = "#include <WebServer.h>\nWebServer server(80);\n", kJson = "#include <ArduinoJson.h>\n";
const std::string kMqtt = "#include <WiFi.h>\n#include <PubSubClient.h>\nWiFiClient net;\nPubSubClient mqtt(net);\n"
                          "void got(char *topic, byte *payload, unsigned int length) { Serial.print(topic); Serial.print('='); Serial.write(payload, length); Serial.println(); }\n";
const std::string kConnect = kJoin + "mqtt.setServer(\"broker\", 1883); mqtt.setCallback(got); ";

} // namespace

TEST_CASE("HTTPClient asks a web server of the circuit", "[wifi][http]") {
  WifiLab lab;
  const auto web = lab.item("web_server", {{"name", "weather"}, {"/data", "{\"temperature\": 21.5, \"days\": [\"sun\", \"rain\"]}"}});
  const auto a = lab.sketch(kHttp + kJson, kJoin, R"(
    HTTPClient http; http.begin("http://weather/data");
    int code = http.GET(); Serial.println(code);
    if (code == HTTP_CODE_OK) {
      JsonDocument doc; Serial.println(http.getSize()); DeserializationError e = deserializeJson(doc, http.getString());
      Serial.println(e.c_str()); float t = doc["temperature"]; Serial.println(t); Serial.println(doc["days"][1].as<String>());
    } else Serial.println(http.errorToString(code));
    http.end();
    http.begin("http://weather/nothing"); Serial.println(http.GET()); http.end();
    http.begin("http://weather/log"); http.addHeader("Content-Type", "text/plain"); Serial.println(http.POST("hello")); http.end();
    http.begin("http://weather/log"); http.GET(); Serial.println(http.getString()); http.end();
    delay(5000);)");
  lab.start();
  lab.run(4);
  CHECK(lab.text(a) == "200\n46\nOk\n21.50\nrain\n404\n200\nhello\n");
  CHECK(lab.notes(a).empty());
  lab.setting(web, 0);
  lab.run(5);
  CHECK(lab.text(a).find("connection refused") != std::string::npos);
  CHECK_FALSE(lab.notes(a).empty());
}

TEST_CASE("A board has pages of its own, for the browser and for other boards", "[wifi][http]") {
  WifiLab lab;
  const auto server = lab.sketch("#include <WiFi.h>\n" + kServer + R"(
    int level = 0;
    void home() { server.send(200, "text/html", "<h1>Level " + String(level) + "</h1>"); }
    void set() { if (!server.hasArg("v")) { server.send(400, "text/plain", "no v"); return; } level = server.arg("v").toInt(); server.sendHeader("Location", "/"); server.send(303); })",
                                 kJoin + R"(server.on("/", home); server.on("/set", set); server.on("/plain", HTTP_POST, []() { server.send(200, "text/plain", server.arg("plain") + "|" + server.arg("name")); });
    server.onNotFound([]() { server.send(404, "text/plain", "nothing at " + server.uri()); }); server.begin();)",
                                 "server.handleClient();");
  const auto client = lab.sketch(kHttp, kJoin + "delay(1000);", R"(
    HTTPClient http; http.begin("http://192.168.1.100/plain"); http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    Serial.println(http.POST("name=A+b%21&x=1")); Serial.println(http.getString()); http.end(); delay(60000);)");
  lab.start();
  lab.run(3);
  CHECK(lab.text(client) == "200\nname=A+b%21&x=1|A b!\n");
  const auto page = [&](const std::string &address, std::optional<std::string> form = {}) {
    lab.air().browse(address, lab.analog.time(), std::move(form));
    lab.run(0.5);
    return lab.air().page();
  };
  CHECK(page("192.168.1.100").body == "<h1>Level 0</h1>");
  const net::Browser::Page moved = page("192.168.1.100/set?v=42");
  CHECK(moved.status == 200);
  CHECK(moved.body == "<h1>Level 42</h1>");
  CHECK(moved.address == "http://192.168.1.100/");
  CHECK(page("192.168.1.100/set").status == 400);
  CHECK(page("192.168.1.100/set", "v=7").body == "<h1>Level 7</h1>");
  CHECK(page("192.168.1.100/a%20b").body == "nothing at /a b");
  CHECK(page("192.168.1.100/plain").status == 404); // only for POST
  CHECK(lab.notes(server).empty());
}

TEST_CASE("A program that forgets handleClient() or send() is told so", "[wifi][http]") {
  WifiLab lab;
  const auto silent = lab.sketch("#include <WiFi.h>\n" + kServer, kJoin + "server.on(\"/\", []() { server.send(200); }); server.begin();", "delay(100);");
  const auto mute = lab.sketch("#include <WiFi.h>\n" + kServer, kJoin + "server.on(\"/\", []() { }); server.begin();", "server.handleClient();");
  lab.start();
  lab.run(2);
  lab.air().browse("192.168.1.100", lab.analog.time());
  lab.run(10);
  CHECK(lab.air().page().is == net::Browser::Is::Failed);
  CHECK_FALSE(lab.air().page().error.empty());
  lab.air().browse("192.168.1.101", lab.analog.time());
  lab.run(2);
  CHECK(lab.air().page().is == net::Browser::Is::Failed);
  CHECK(lab.notes(mute).find("without server.send()") != std::string::npos);
  CHECK(lab.text(silent).empty());
}

TEST_CASE("Two boards exchange values through the broker, and the dashboard shows them and sends one back", "[wifi][mqtt]") {
  WifiLab lab;
  lab.item("mqtt_broker");
  const auto shown = lab.item("dash_gauge", {{"topic", "room/temperature"}}), lamp = lab.item("dash_switch", {{"topic", "room/lamp"}, {"on", "ON"}, {"off", "OFF"}});
  const auto sensor = lab.sketch(kMqtt, kConnect + "mqtt.connect(\"sensor\");", "static float t = 20; mqtt.loop(); t += 0.5; mqtt.publish(\"room/temperature\", String(t, 1).c_str(), true); delay(1000);");
  const auto display = lab.sketch(kMqtt, kConnect + "if (mqtt.connect(\"display\")) mqtt.subscribe(\"room/#\");", "mqtt.loop(); delay(10);", "esp32c3");
  lab.setting(lamp, 0);
  lab.start();
  lab.run(3.5);
  const std::string seen = lab.text(display);
  CHECK(seen.find("room/lamp=OFF\n") != std::string::npos); // it was told before the board came
  CHECK(seen.find("room/temperature=21.0\n") != std::string::npos);
  REQUIRE(lab.air().widget(shown));
  CHECK(lab.air().widget(shown)->value >= 21);
  lab.setting(lamp, 1);
  lab.run(0.2);
  CHECK(lab.text(display).ends_with("room/lamp=ON\n"));
  CHECK(lab.notes(sensor).empty());
  CHECK(lab.notes(display).empty());
}

TEST_CASE("The broker goes away and comes back", "[wifi][mqtt]") {
  WifiLab lab;
  const auto broker = lab.item("mqtt_broker");
  const auto a = lab.sketch(kMqtt, kConnect, R"(
    if (!mqtt.connected()) { Serial.print("state "); Serial.println(mqtt.state()); if (mqtt.connect("a")) { Serial.println("in"); mqtt.subscribe("a"); } else delay(1000); }
    mqtt.loop(); delay(10);)");
  lab.start();
  lab.run(3);
  CHECK(lab.text(a) == "state -1\nin\n");
  lab.setting(broker, 0);
  lab.run(2);
  CHECK(lab.text(a).find("state -3\nstate -2\n") != std::string::npos);
  lab.setting(broker, 1);
  lab.run(3);
  CHECK(lab.text(a).ends_with("in\n"));
}

TEST_CASE("MQTT names what goes wrong", "[wifi][mqtt]") {
  SECTION("user and password") {
    WifiLab lab;
    lab.item("mqtt_broker", {{"user", "me"}, {"password", "key"}});
    const auto a = lab.sketch(kMqtt, kConnect + "Serial.println(mqtt.connect(\"a\")); Serial.println(mqtt.state()); Serial.println(mqtt.connect(\"a\", \"me\", \"bad\")); Serial.println(mqtt.connect(\"a\", \"me\", \"key\"));");
    lab.start();
    lab.run(3);
    CHECK(lab.text(a) == "0\n5\n0\n1\n");
    CHECK_FALSE(lab.notes(a).empty());
  }
  SECTION("a message that is too long") {
    WifiLab lab;
    const auto shown = lab.item("dash_value", {{"topic", "a"}});
    lab.item("mqtt_broker");
    const auto a = lab.sketch(kMqtt, kConnect + "mqtt.connect(\"a\"); String s; for (int i = 0; i < 300; i++) s += 'x'; Serial.println(mqtt.publish(\"a\", s.c_str())); mqtt.setBufferSize(512); Serial.println(mqtt.publish(\"a\", s.c_str()));");
    lab.start();
    lab.run(3);
    CHECK(lab.text(a) == "0\n1\n");
    CHECK(lab.notes(a).find("setBufferSize()") != std::string::npos);
    CHECK(lab.air().widget(shown)->text.size() >= 250);
  }
  SECTION("a message that is too long for the one that gets it") {
    WifiLab lab;
    lab.item("mqtt_broker");
    const auto a = lab.sketch(kMqtt, kConnect + "mqtt.connect(\"a\"); mqtt.subscribe(\"a\");", "mqtt.loop(); delay(1);");
    lab.sketch(kMqtt, kConnect + "delay(500); mqtt.setBufferSize(512); mqtt.connect(\"b\"); String s; for (int i = 0; i < 300; i++) s += 'x'; mqtt.publish(\"a\", s.c_str()); mqtt.publish(\"a\", \"short\");");
    lab.start();
    lab.run(3);
    CHECK(lab.text(a) == "a=short\n");
    CHECK(lab.notes(a).find("left out") != std::string::npos);
  }
  SECTION("two boards with one name throw each other out") {
    WifiLab lab;
    lab.item("mqtt_broker");
    const std::string loop = "if (!mqtt.connected()) { Serial.print('c'); mqtt.connect(\"same\"); } mqtt.loop(); delay(100);";
    const auto a = lab.sketch(kMqtt, kConnect, loop), b = lab.sketch(kMqtt, kConnect, loop);
    lab.start();
    lab.run(5);
    CHECK(lab.text(a).size() > 3);
    CHECK((lab.notes(a) + lab.notes(b)).find("same") != std::string::npos);
  }
  SECTION("a program that never calls loop()") {
    WifiLab lab;
    lab.item("mqtt_broker");
    const auto a = lab.sketch(kMqtt, kConnect + "mqtt.connect(\"a\"); mqtt.subscribe(\"b\");", "delay(1000);");
    lab.start();
    lab.run(40);
    CHECK_FALSE(lab.notes(a).empty());
  }
}

TEST_CASE("Letters of other languages, and the last will of a board", "[wifi][mqtt]") {
  WifiLab lab;
  lab.item("mqtt_broker");
  const auto shown = lab.item("dash_value", {{"topic", "ort"}}), state = lab.item("dash_value", {{"topic", "state"}});
  const auto a = lab.sketch(kMqtt, kConnect + "mqtt.setKeepAlive(2); mqtt.connect(\"a\", \"state\", 0, true, \"gone\"); mqtt.publish(\"state\", \"here\", true); mqtt.publish(\"ort\", \"Köln مرحبا\");", "if (millis() < 5000) mqtt.loop(); else WiFi.disconnect(); delay(10);");
  lab.start();
  lab.run(4);
  CHECK(lab.air().widget(shown)->text == "Köln مرحبا");
  CHECK(lab.air().widget(state)->text == "here");
  lab.run(8);
  CHECK(lab.air().widget(state)->text == "gone");
  CHECK(lab.text(a).empty());
}

TEST_CASE("A board that starts again in the middle of a connection, and a slice of time do not matter", "[wifi][mqtt]") {
  const auto result = [](double slice, bool again) {
    WifiLab lab;
    lab.item("mqtt_broker");
    lab.item("dash_slider", {{"topic", "speed"}});
    lab.sketch(kMqtt, kConnect + "mqtt.connect(\"a\");", "static int n = 0; mqtt.loop(); mqtt.publish(\"n\", String(n++).c_str()); if (" + std::string(again ? "n == 7" : "false") + ") ESP.restart(); delay(150);");
    const auto b = lab.sketch(kMqtt, kConnect + "mqtt.connect(\"b\"); mqtt.subscribe(\"#\");", "mqtt.loop(); delay(5);");
    lab.start();
    for (double t = 0; t < 4 - slice / 2; t += slice) lab.run(slice);
    return lab.text(b) + lab.notes(b);
  };
  const std::string whole = result(4, false);
  CHECK(whole.find("n=10\n") != std::string::npos);
  CHECK(result(0.01, false) == whole);
  CHECK(result(1.0 / 60, true) == result(0.5, true));
}

TEST_CASE("JSON is written and read", "[mcu][json]") {
  WifiLab lab(false);
  const auto a = lab.sketch(kJson, R"(
    JsonDocument doc; doc["sensor"] = "dht"; doc["t"] = 21.5; doc["f"] = 23.4f; doc["on"] = true; doc["none"] = nullptr; doc["main"]["deep"] = -3;
    JsonArray list = doc["list"].to<JsonArray>(); list.add(1); list.add("t\"wo"); JsonObject o = list.add<JsonObject>(); o["k"] = 2;
    serializeJson(doc, Serial); Serial.println();
    char small[10]; Serial.println(serializeJson(doc, small)); Serial.println(measureJson(doc));
    JsonDocument copy = doc; copy["t"] = 5; copy.remove("list"); Serial.println(doc["t"].as<float>()); serializeJson(copy, Serial); Serial.println();
    StaticJsonDocument<200> in; Serial.println(deserializeJson(in, "{\"w\":[{\"d\":\"\\u0633\\n\"},{\"d\":\"b\"}],\"big\":5000000000}").c_str());
    for (JsonObject x : in["w"].as<JsonArray>()) Serial.println(x["d"].as<const char *>());
    for (JsonPair p : in.as<JsonObject>()) Serial.println(p.key().c_str());
    Serial.println(in["big"].as<long long>()); Serial.println(in["x"] | 7); Serial.println(in["x"]["y"].isNull()); Serial.println(in.containsKey("x"));
    Serial.println(in["w"][1]["d"] == "b"); Serial.println(in["w"].is<JsonArray>()); Serial.println(in["w"].is<JsonObject>());
    const char *bad[] = {"", "{\"a\":", "{a}", "[1,2", "nope", "[[[[[[[[[[[[1]]]]]]]]]]]]"};
    for (const char *text : bad) { DeserializationError e = deserializeJson(in, text); if (e) Serial.println(e.f_str()); }
  )");
  lab.start();
  lab.run(1);
  CHECK(lab.text(a) == "{\"sensor\":\"dht\",\"t\":21.5,\"f\":23.4,\"on\":true,\"none\":null,\"main\":{\"deep\":-3},\"list\":[1,\"t\\\"wo\",{\"k\":2}]}\n9\n102\n21.50\n"
                       "{\"sensor\":\"dht\",\"t\":5,\"f\":23.4,\"on\":true,\"none\":null,\"main\":{\"deep\":-3}}\nOk\nس\n\nb\nw\nbig\n5000000000\n7\n1\n0\n1\n1\n0\n"
                       "EmptyInput\nIncompleteInput\nInvalidInput\nIncompleteInput\nInvalidInput\nTooDeep\n");
  CHECK(lab.notes(a).find("only room for 9") != std::string::npos);
}
