// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/mqtt.h"
#include "net/web.h"

#include <catch2/catch_test_macros.hpp>

using namespace net;

namespace {

std::string text(std::string_view s) { return std::string{static_cast<char>(s.size() >> 8), static_cast<char>(s.size() & 255)} + std::string(s); }
std::string packet(int head, const std::string &body) { return std::string{static_cast<char>(head), static_cast<char>(body.size())} + body; }
std::string hello(const std::string &id, int flags = 2, const std::string &more = "", int seconds = 60) {
  return packet(0x10, text("MQTT") + std::string{4, static_cast<char>(flags), 0, static_cast<char>(seconds)} + text(id) + more);
}
std::string publish(const std::string &topic, const std::string &message, int flags = 0) { return packet(0x30 | flags, text(topic) + message); }
std::string subscribe(const std::string &filter, int qos = 0) { return packet(0x82, std::string{0, 7} + text(filter) + static_cast<char>(qos)); }
const std::string kWelcome{0x20, 2, 0, 0};

struct Lab {
  Network n;
  Time now = 0;
  Broker *broker = nullptr;
  WebServer *web = nullptr;
  Browser *browser = nullptr;
  int sockets[4] = {};
  Lab() {
    n.setRouters({{"lab", ""}}, 0);
    for (HostId b = 1; b <= 3; ++b) n.addBoard(b, "Board " + std::to_string(b), 0), n.join(b, "lab", "", 0);
    add(10, "broker", 1883, broker);
    add(11, "server", 80, web);
    add(12, "computer", 0, browser);
    wait(3);
  }
  template <typename Kind> void add(HostId id, const char *name, int port, Kind *&to) {
    auto made = std::make_unique<Kind>();
    to = made.get();
    n.addService(id, name, port ? std::vector<int>{port} : std::vector<int>{}, std::move(made), 0);
  }
  void wait(double seconds) {
    now += static_cast<Time>(seconds * 1e9);
    n.advance(now);
  }
  void open(HostId b, const char *to = "broker", int port = 1883) {
    sockets[b] = n.connect(b, n.find(b, to), port, now);
    wait(0.05);
    REQUIRE(n.state(b, sockets[b]) == State::Open);
  }
  void send(HostId b, const std::string &bytes) {
    n.send(b, sockets[b], bytes, now);
    wait(0.05);
  }
  std::string got(HostId b) { return n.read(b, sockets[b], 100'000, false, now); }
  bool gone(HostId b) { return n.state(b, sockets[b]) == State::Closed; }
  std::string note(HostId id) {
    std::string all;
    for (const std::string &s : n.takeNotes(id)) all += s + "|";
    return all;
  }
};

} // namespace

TEST_CASE("Filters of MQTT", "[net][mqtt]") {
  CHECK(matches("a/b", "a/b"));
  CHECK_FALSE(matches("a/b", "a/b/c"));
  CHECK_FALSE(matches("a/b/c", "a/b"));
  CHECK(matches("a/+", "a/b"));
  CHECK(matches("+/b", "a/b"));
  CHECK_FALSE(matches("a/+", "a/b/c"));
  CHECK_FALSE(matches("a/+", "a"));
  CHECK(matches("a/+/c", "a//c"));
  CHECK(matches("#", "a/b/c"));
  CHECK(matches("a/#", "a/b/c"));
  CHECK(matches("a/#", "a"));
  CHECK_FALSE(matches("#", "$SYS/x"));
  CHECK_FALSE(matches("A", "a"));
}

TEST_CASE("A message goes to those that subscribed", "[net][mqtt]") {
  Lab lab;
  for (const HostId b : {1u, 2u, 3u}) {
    lab.open(b);
    lab.send(b, hello("c" + std::to_string(b)));
    CHECK(lab.got(b) == kWelcome);
  }
  lab.send(2, subscribe("home/+"));
  CHECK(lab.got(2) == std::string{static_cast<char>(0x90), 3, 0, 7, 0});
  lab.send(1, publish("home/temp", "21.5"));
  CHECK(lab.got(2) == publish("home/temp", "21.5"));
  CHECK(lab.got(3).empty());
  CHECK(lab.got(1).empty());
  // Two packets in one piece, and one packet in many.
  lab.send(1, publish("home/a", "1") + publish("home/b", "2"));
  CHECK(lab.got(2) == publish("home/a", "1") + publish("home/b", "2"));
  for (const char c : publish("home/c", "3")) lab.send(1, std::string(1, c));
  CHECK(lab.got(2) == publish("home/c", "3"));

  lab.send(2, packet(0xA2, std::string{0, 8} + text("home/+")));
  CHECK(lab.got(2) == std::string{static_cast<char>(0xB0), 2, 0, 8});
  lab.send(1, publish("home/temp", "22"));
  CHECK(lab.got(2).empty());
  lab.send(1, std::string{static_cast<char>(0xC0), 0});
  CHECK(lab.got(1) == std::string{static_cast<char>(0xD0), 0});
}

TEST_CASE("Retained messages and QoS 1", "[net][mqtt]") {
  Lab lab;
  lab.open(1);
  lab.send(1, hello("a"));
  lab.got(1);
  lab.send(1, packet(0x33, text("lamp") + std::string{0, 5} + "on")); // QoS 1, retained
  CHECK(lab.got(1) == std::string{0x40, 2, 0, 5});
  lab.open(2);
  lab.send(2, hello("b"));
  lab.got(2);
  lab.send(2, subscribe("lamp", 1));
  const std::string all = lab.got(2);
  REQUIRE(all.size() > 5);
  CHECK(all.substr(0, 5) == std::string{static_cast<char>(0x90), 3, 0, 7, 1});
  CHECK(all.substr(5) == packet(0x31, text("lamp") + "on")); // that one is sent once
  lab.send(1, publish("lamp", "off", 2 + 1).insert(8, std::string{0, 6}).replace(1, 1, std::string(1, 11)));
  CHECK(lab.got(2) == packet(0x32, text("lamp") + std::string{0, 1} + "off")); // now it is new
  lab.send(1, publish("lamp", "", 1)); // forgets it
  CHECK(lab.broker->retained().empty());
}

TEST_CASE("Clients that the broker does not want", "[net][mqtt]") {
  Lab lab;
  lab.open(1);
  SECTION("the same id twice") {
    lab.send(1, hello("same"));
    lab.open(2);
    lab.send(2, hello("same"));
    CHECK(lab.gone(1));
    CHECK_FALSE(lab.gone(2));
    CHECK(lab.note(1).find("\"same\"") != std::string::npos);
  }
  SECTION("wrong password") {
    lab.broker->setUser("me", "1234");
    lab.send(1, hello("a", 0xC2, text("me") + text("123")));
    CHECK(lab.got(1) == std::string{0x20, 2, 0, 5});
    CHECK(lab.gone(1));
    CHECK(lab.note(1).find("password") != std::string::npos);
    lab.open(2);
    lab.send(2, hello("a", 0xC2, text("me") + text("1234")));
    CHECK(lab.got(2) == kWelcome);
  }
  SECTION("something else") {
    lab.send(1, "GET / HTTP/1.1\r\n\r\n");
    CHECK(lab.gone(1));
  }
  SECTION("a length without an end") {
    lab.send(1, std::string{0x10} + std::string(6, static_cast<char>(0xFF)));
    CHECK(lab.gone(1));
  }
  SECTION("texts that are longer than the packet") {
    lab.send(1, std::string{0x10, 4, 0, 60, 'M', 'Q'});
    CHECK(lab.gone(1));
  }
}

TEST_CASE("The last will comes when a client is lost, and not when it says goodbye", "[net][mqtt]") {
  Lab lab;
  lab.open(2);
  lab.send(2, hello("watch"));
  lab.send(2, subscribe("state"));
  lab.got(2);
  lab.open(1);
  lab.send(1, hello("a", 0x06, text("state") + text("lost"), 2));
  lab.got(1);
  SECTION("reset") {
    lab.n.reset(1, lab.now);
    lab.wait(0.1);
    CHECK(lab.got(2) == publish("state", "lost"));
  }
  SECTION("silent for longer than its keep alive") {
    lab.wait(2.5);
    CHECK_FALSE(lab.gone(1));
    lab.wait(1);
    CHECK(lab.gone(1));
    CHECK(lab.got(2) == publish("state", "lost"));
    CHECK(lab.note(1).find("loop()") != std::string::npos);
  }
  SECTION("goodbye") {
    lab.send(1, std::string{static_cast<char>(0xE0), 0});
    CHECK(lab.gone(1));
    CHECK(lab.got(2).empty());
  }
}

TEST_CASE("The dashboard hears and sends", "[net][mqtt]") {
  Lab lab;
  std::string heard;
  lab.broker->setListener([&](const std::string &topic, const std::string &message, Time) { heard += topic + "=" + message + ";"; });
  lab.open(1);
  lab.send(1, hello("a"));
  lab.send(1, subscribe("lamp"));
  lab.got(1);
  lab.send(1, publish("t", "20"));
  CHECK(heard == "t=20;");
  lab.broker->publish(lab.n, "lamp", "1", true, lab.now);
  lab.wait(0.05);
  CHECK(lab.got(1) == publish("lamp", "1"));
  CHECK(lab.broker->retained().at("lamp") == "1");

  Widget w;
  show(w, "21.5", 5);
  CHECK(w.value == 21.5);
  show(w, "warm", 6);
  CHECK_FALSE(w.value);
  CHECK(w.text == "warm");
  CHECK(w.history.size() == 1);
  CHECK(numberIn(" 3 ") == 3);
  CHECK(numberIn("-1e2") == -100);
  CHECK(numberIn("ON") == 1);
  CHECK_FALSE(numberIn("3 C"));
  CHECK_FALSE(numberIn("nan"));
  CHECK_FALSE(numberIn(""));
}

TEST_CASE("Who does not listen loses messages, and the broker goes on", "[net][mqtt]") {
  Lab lab;
  for (const HostId b : {1u, 2u}) lab.open(b), lab.send(b, hello(std::to_string(b))), lab.got(b);
  lab.send(2, subscribe("x"));
  lab.got(2);
  for (int i = 0; i < 400; ++i) lab.send(1, publish("x", std::string(100, 'y')));
  CHECK(lab.n.available(2, lab.sockets[2]) < 40'000);
  CHECK(lab.note(2).find("loop()") != std::string::npos);
}

// Each look at the clients once asked for one more look for each of them: with three of
// them three times as many every 90 seconds, until the memory was full.
TEST_CASE("A broker with clients that stay does not plan more and more", "[net][mqtt]") {
  Lab lab;
  for (const HostId b : {1u, 2u, 3u}) lab.open(b), lab.send(b, hello("c" + std::to_string(b)));
  for (int minute = 0; minute < 120; ++minute) {
    for (const HostId b : {1u, 2u, 3u}) lab.send(b, minute % 2 ? publish("a", "b") : std::string{static_cast<char>(0xC0), 0});
    lab.broker->publish(lab.n, "from", "the dashboard", false, lab.now);
    lab.wait(60);
    CAPTURE(minute);
    REQUIRE(lab.n.waiting() < 10);
    for (const HostId b : {1u, 2u, 3u}) REQUIRE_FALSE(lab.gone(b));
  }
  // It still sees when one of them is silent, each at its own time.
  lab.send(2, publish("a", "b"));
  lab.wait(40);
  CHECK(lab.gone(1));
  CHECK_FALSE(lab.gone(2));
  CHECK(lab.gone(3));
  lab.wait(60);
  CHECK(lab.gone(2));
}

TEST_CASE("HTTP is taken apart", "[net][http]") {
  Http h;
  std::string buffer = "POST /a?b=1 HTTP/1.1\r\nHost: x\r\nContent-LENGTH:  5\r\n\r\nhel";
  CHECK(take(buffer, false, false, h) == Read::More);
  buffer += "loGET";
  REQUIRE(take(buffer, false, false, h) == Read::Done);
  CHECK(h.first[0] == "POST");
  CHECK(h.first[1] == "/a?b=1");
  CHECK(h.fields.at("content-length") == "5");
  CHECK(h.body == "hello");
  CHECK(buffer == "GET");
  std::string answer = "HTTP/1.1 200 OK\r\n\r\nall";
  CHECK(take(answer, true, false, h) == Read::More);
  CHECK(take(answer, true, true, h) == Read::Done);
  CHECK(h.body == "all");
  for (std::string bad : {"hello\r\n\r\n", "GET /\r\n\r\n", "GET / HTTP/1.1\r\nContent-Length: -5\r\n\r\n", "GET / HTTP/1.1\r\nContent-Length: 99999999999\r\n\r\n"}) CHECK(take(bad, false, false, h) == Read::Broken);
  std::string bare = "HTTP/1.1 200 OK\nContent-Type: text/html\nContent-Length: 2\n\r\nabc";
  REQUIRE(take(bare, true, false, h) == Read::Done);
  CHECK(h.first[2] == "OK");
  CHECK(h.fields.at("content-type") == "text/html");
  CHECK(h.body == "ab");
  std::string endless(200'000, 'x');
  CHECK(take(endless, false, false, h) == Read::Broken);
}

TEST_CASE("The web server gives its pages and keeps what is sent", "[net][http]") {
  Lab lab;
  lab.web->setPages({{"/data", "{\"t\": 20}"}, {"/", "<h1>Hi</h1>"}});
  lab.open(1, "server", 80);
  lab.send(1, "GET /data?x=1 HTTP/1.1\r\nHost: server\r\n\r\n");
  const std::string answer = lab.got(1);
  CHECK(answer.starts_with("HTTP/1.1 200 OK\r\n"));
  CHECK(answer.find("application/json") != std::string::npos);
  CHECK(answer.ends_with("\r\n\r\n{\"t\": 20}"));
  lab.send(1, "GET /none HTTP/1.1\r\n\r\n"); // the same connection goes on
  CHECK(lab.got(1).starts_with("HTTP/1.1 404"));
  lab.send(1, "POST /log HTTP/1.1\r\nConnection: close\r\nContent-Length: 2\r\n\r\n42");
  CHECK(lab.got(1).starts_with("HTTP/1.1 200"));
  CHECK(lab.gone(1));
  CHECK(lab.web->posted().at("/log") == "42");
  lab.open(2, "server", 80);
  lab.send(2, "GET /log HTTP/1.0\r\n\r\n");
  CHECK(lab.got(2).ends_with("42"));
  CHECK(lab.gone(2));
}

TEST_CASE("The browser opens pages", "[net][http]") {
  Lab lab;
  lab.web->setPages({{"/", "<h1>Hi</h1>"}});
  lab.browser->open(lab.n, "server", lab.now);
  CHECK(lab.browser->page().is == Browser::Is::Loading);
  lab.wait(0.1);
  CHECK(lab.browser->page().is == Browser::Is::Done);
  CHECK(lab.browser->page().address == "http://server/");
  CHECK(lab.browser->page().status == 200);
  CHECK(lab.browser->page().body == "<h1>Hi</h1>");
  CHECK(lab.browser->page().type.starts_with("text/html"));

  lab.browser->open(lab.n, "http://google.com/x", lab.now);
  lab.wait(0.1);
  CHECK(lab.browser->page().is == Browser::Is::Failed);
  CHECK(lab.browser->page().error.find("google.com") != std::string::npos);

  // A board that has a server, but never answers.
  lab.n.listen(1, 80, lab.now);
  lab.browser->open(lab.n, shown(lab.n.address(1)), lab.now);
  lab.wait(1);
  CHECK(lab.browser->page().is == Browser::Is::Loading);
  lab.wait(10);
  CHECK(lab.browser->page().is == Browser::Is::Failed);

  // One that answers by hand and just ends, with a redirect first.
  const auto serve = [&](const char *answer) {
    lab.wait(0.05);
    int s = -1;
    for (int next; (next = lab.n.accept(1, 80)) > 0;) s = next;
    REQUIRE(s > 0);
    const std::string asked = lab.n.read(1, s, 10'000, false, lab.now);
    lab.n.send(1, s, answer, lab.now);
    lab.n.close(1, s, lab.now);
    lab.wait(0.05);
    return asked;
  };
  lab.browser->open(lab.n, "192.168.1.100/a", lab.now, "x=1");
  CHECK(serve("HTTP/1.1 303 See Other\r\nLocation: /b\r\n\r\n").starts_with("POST /a HTTP/1.1\r\n"));
  CHECK(serve("HTTP/1.1 200 OK\r\n\r\nplain").starts_with("GET /b HTTP/1.1\r\n"));
  CHECK(lab.browser->page().is == Browser::Is::Done);
  CHECK(lab.browser->page().body == "plain");
  CHECK(lab.browser->page().address == "http://192.168.1.100/b");
}
