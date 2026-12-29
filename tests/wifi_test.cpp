// SPDX-License-Identifier: GPL-3.0-or-later
#include "lab.h"

using namespace test;

TEST_CASE("A program joins the Wi-Fi and tells its address", "[wifi]") {
  WifiLab lab;
  const auto a = lab.sketch(kWifi, "WiFi.begin(\"lab\", \"secret123\"); while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print(\".\"); } Serial.println(WiFi.localIP()); Serial.println(WiFi.SSID()); Serial.println(WiFi.RSSI()); Serial.println(WiFi.macAddress());");
  lab.start();
  lab.run(3);
  CHECK(lab.text(a) == "...192.168.1.100\nlab\n-50\n24:6F:28:00:03:E9\n");
  CHECK(lab.notes(a).empty());
}

TEST_CASE("The Board panel says why the Wi-Fi does not work", "[wifi]") {
  const std::string print = "Serial.println(WiFi.status()); delay(3000);";
  SECTION("wrong password") {
    WifiLab lab;
    const auto a = lab.sketch(kWifi, "WiFi.begin(\"lab\", \"secret\");", print);
    lab.start();
    lab.run(5);
    CHECK(lab.text(a) == "6\n4\n");
    CHECK(lab.notes(a).find("password for the Wi-Fi \"lab\" is wrong") != std::string::npos);
  }
  SECTION("no router") {
    WifiLab lab(false);
    const auto a = lab.sketch(kWifi, "WiFi.begin(\"lab\", \"secret123\");", print);
    lab.start();
    lab.run(5);
    CHECK(lab.text(a) == "6\n1\n");
    CHECK(lab.notes(a).find("no router") != std::string::npos);
  }
  SECTION("the signal goes down and comes back") {
    WifiLab lab;
    const auto a = lab.sketch(kWifi, "WiFi.begin(\"lab\", \"secret123\");", "Serial.print(WiFi.status()); Serial.print(' '); Serial.println(WiFi.RSSI()); delay(3000);");
    lab.start();
    lab.run(4);
    lab.setting(lab.router, 0.2);
    lab.run(3);
    lab.setting(lab.router, 0);
    lab.run(3);
    lab.setting(lab.router, 0.7);
    lab.run(3);
    CHECK(lab.text(a) == "6 0\n3 -50\n3 -82\n1 0\n3 -50\n");
    CHECK(lab.notes(a).find("lost") != std::string::npos);
  }
}

TEST_CASE("The time comes with the Wi-Fi", "[wifi]") {
  WifiLab lab;
  const auto a = lab.sketch(kWifi + "#include \"time.h\"\n", kJoin + "configTime(3600, 0, \"pool.ntp.org\"); struct tm t; if (getLocalTime(&t)) Serial.println(&t, \"%A %d.%m.%Y %H:%M\");");
  lab.start();
  lab.run(5);
  CHECK(lab.text(a) == "Friday 01.01.2027 13:00\n");
}

TEST_CASE("One board is a server and another one a client", "[wifi]") {
  WifiLab lab;
  const auto server = lab.sketch(kWifi + "WiFiServer server(5000);", kJoin + "server.begin();", "WiFiClient c = server.accept(); if (c) { String s = c.readStringUntil('\\n'); Serial.println(s); c.println(s.toInt() * 2); c.stop(); }");
  const auto client = lab.sketch(kWifi, kJoin + "delay(1000);", "WiFiClient c; if (c.connect(IPAddress(192, 168, 1, 100), 5000)) { c.println(21); Serial.println(c.readStringUntil('\\n').toInt()); c.stop(); } else Serial.println(\"no\"); delay(1000);");
  lab.start();
  lab.run(4);
  CHECK(lab.text(server) == "21\n21\n");
  CHECK(lab.text(client) == "42\n42\n");
  CHECK(lab.notes(server).empty());
  CHECK(lab.notes(client).empty());
}

TEST_CASE("ESP-NOW between boards of two kinds", "[wifi][espnow]") {
  WifiLab lab(false);
  const std::string head = "#include <esp_now.h>\n#include <WiFi.h>\nstruct Data { int id; float t; };\nData d;\n";
  const auto a = lab.sketch(head + "uint8_t to[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};\nesp_now_peer_info_t peer;\nvoid sent(const uint8_t *mac, esp_now_send_status_t s) { Serial.println(s == ESP_NOW_SEND_SUCCESS ? \"ok\" : \"fail\"); }",
                            "WiFi.mode(WIFI_STA); if (esp_now_init() != ESP_OK) Serial.println(\"bad\"); esp_now_register_send_cb(sent); memcpy(peer.peer_addr, to, 6); if (esp_now_add_peer(&peer) != ESP_OK) Serial.println(\"bad\");",
                            "d.id++; d.t = d.id * 1.5; esp_now_send(to, (uint8_t *)&d, sizeof(d)); delay(1000);");
  const auto b = lab.sketch(head + "void got(const esp_now_recv_info_t *info, const uint8_t *data, int n) { memcpy(&d, data, sizeof(d)); Serial.printf(\"%02X %d %.1f\\n\", info->src_addr[5], d.id, d.t); }",
                            "WiFi.mode(WIFI_STA); esp_now_init(); esp_now_register_recv_cb(got);", "delay(100);", "esp32c3");
  lab.start();
  lab.run(2.5);
  CHECK(lab.text(a) == "ok\nok\nok\n");
  CHECK(lab.text(b) == "E8 1 1.5\nE8 2 3.0\nE8 3 4.5\n");
}

TEST_CASE("A program that names nobody gets a note", "[wifi][espnow]") {
  WifiLab lab(false);
  const auto a = lab.sketch("#include <esp_now.h>\n#include <WiFi.h>\n", "Serial.println(esp_now_init() == ESP_OK); WiFi.mode(WIFI_STA); Serial.println(esp_now_init() == ESP_OK); uint8_t to[6] = {1, 2, 3, 4, 5, 6}, x = 1; Serial.println(esp_now_send(to, &x, 1) == ESP_ERR_ESPNOW_NOT_FOUND);");
  lab.start();
  lab.run(0.5);
  CHECK(lab.text(a) == "0\n1\n1\n");
  CHECK(lab.notes(a).find("esp_now_add_peer") != std::string::npos);
}

TEST_CASE("The network gives the same however the time is cut", "[wifi]") {
  const auto run = [](double slice) {
    WifiLab lab;
    lab.setting(lab.router, 0.15); // weak, so chance has a say
    const auto a = lab.sketch(kWifi + "WiFiServer server(5000);", kJoin + "server.begin();", "WiFiClient c = server.accept(); if (c) { Serial.println(micros()); c.println(c.readStringUntil('\\n')); c.stop(); }");
    const auto b = lab.sketch(kWifi, kJoin, "WiFiClient c; if (c.connect(\"192.168.1.100\", 5000)) { c.println(1); c.readStringUntil('\\n'); Serial.println(micros()); c.stop(); }");
    const auto c = lab.sketch(kWifi, "", "Serial.println(micros()); delay(777);");
    lab.start();
    for (double t = 0; t < 2.999; t += slice) lab.run(slice);
    return lab.text(a) + "/" + lab.text(b) + "/" + lab.text(c);
  };
  const std::string whole = run(3);
  INFO(whole);
  CHECK(whole.size() > 60); // all three did something
  CHECK(run(0.1) == whole);
  CHECK(run(0.0125) == whole);
}

TEST_CASE("A reset ends the connections of a board", "[wifi]") {
  WifiLab lab;
  const auto a = lab.sketch(kWifi, kJoin + "Serial.println(\"up\"); delay(500); ESP.restart();");
  lab.start();
  lab.run(6);
  CHECK(lab.text(a).starts_with("up\nup\n"));
}
