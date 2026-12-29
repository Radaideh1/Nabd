// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/network.h"

#include <catch2/catch_test_macros.hpp>

using namespace net;

namespace {

struct Lab {
  Network n;
  Time now = 0;
  Lab() {
    n.setRouters({{"lab", "secret123"}}, 0);
    n.addBoard(1, "ESP32", 0);
    n.addBoard(2, "ESP32-C3", 0);
  }
  void wait(double seconds) {
    now += static_cast<Time>(seconds * 1e9);
    n.advance(now);
  }
  void joinBoth() {
    n.join(1, "lab", "secret123", now);
    n.join(2, "lab", "secret123", now);
    wait(3);
    REQUIRE(n.link(1) == Link::Joined);
    REQUIRE(n.link(2) == Link::Joined);
  }
  // Board 1 to a server on board 2.
  std::pair<int, int> connected() {
    joinBoth();
    n.listen(2, 80, now);
    const int a = n.connect(1, n.address(2), 80, now);
    wait(0.1);
    const int b = n.accept(2, 80);
    REQUIRE(n.state(1, a) == State::Open);
    REQUIRE(b > 0);
    return {a, b};
  }
  std::string note(HostId id) {
    std::string all;
    for (const std::string &s : n.takeNotes(id)) all += s + "|";
    return all;
  }
};

struct Echo : Service {
  void received(Network &n, int socket, std::string_view bytes) override {
    n.send(self_, socket, std::string("<") + std::string(bytes) + ">", n.now());
    if (bytes == "bye") n.close(self_, socket, n.now());
  }
};

} // namespace

TEST_CASE("Addresses are read and written", "[net]") {
  CHECK(shown(0xC0A80101) == "192.168.1.1");
  CHECK(addressOf("192.168.1.1") == 0xC0A80101);
  for (const char *bad : {"", "1.2.3", "1.2.3.4.5", "1.2.3.256", "a.b.c.d", "1..2.3", "1.2.3.4 "}) CHECK_FALSE(addressOf(bad));
}

TEST_CASE("A board joins a router with the right name and password", "[net]") {
  Lab lab;
  CHECK(lab.n.link(1) == Link::Idle);
  CHECK(lab.n.address(1) == 0);
  lab.n.join(1, "lab", "secret123", 0);
  CHECK(lab.n.link(1) != Link::Joined); // it takes a while
  lab.wait(3);
  CHECK(lab.n.link(1) == Link::Joined);
  CHECK(shown(lab.n.address(1)) == "192.168.1.100");
  CHECK(shown(lab.n.gateway(1)) == "192.168.1.1");
  CHECK(lab.n.strength(1) == -50);
  CHECK(lab.note(1).empty());

  lab.n.leave(1, lab.now);
  CHECK(lab.n.link(1) == Link::Left);
  CHECK(lab.n.address(1) == 0);
}

TEST_CASE("Joining fails with a reason", "[net]") {
  Lab lab;
  SECTION("wrong password") {
    lab.n.join(1, "lab", "secret124", 0);
    lab.wait(3);
    CHECK(lab.n.link(1) == Link::WrongPassword);
    CHECK(lab.note(1).find("password") != std::string::npos);
  }
  SECTION("unknown name") {
    lab.n.join(1, "Lab", "secret123", 0);
    lab.wait(3);
    CHECK(lab.n.link(1) == Link::NoName);
    CHECK(lab.note(1).find("\"lab\"") != std::string::npos); // which there are
  }
  SECTION("no router") {
    lab.n.setRouters({}, 0);
    lab.n.join(1, "lab", "secret123", 0);
    lab.wait(3);
    CHECK(lab.n.link(1) == Link::NoName);
    CHECK(lab.note(1).find("no router") != std::string::npos);
  }
  SECTION("too far away") {
    lab.n.setRouters({{"lab", "secret123", -95}}, 0);
    lab.n.join(1, "lab", "secret123", 0);
    lab.wait(3);
    CHECK(lab.n.link(1) == Link::NoName);
    CHECK(lab.note(1).find("weak") != std::string::npos);
  }
  // It goes on trying, and works as soon as the router is right.
  lab.n.setRouters({{"lab", "secret124"}, {"Lab", "secret123"}}, lab.now);
  if (lab.n.link(1) != Link::Joined) lab.wait(6);
  CHECK((lab.n.link(1) == Link::Joined || lab.n.link(1) == Link::WrongPassword));
}

TEST_CASE("An open router needs no password", "[net]") {
  Lab lab;
  lab.n.setRouters({{"open", ""}}, 0);
  lab.n.join(1, "open", "", 0);
  lab.wait(3);
  CHECK(lab.n.link(1) == Link::Joined);
}

TEST_CASE("A router that goes away ends the connection, and the board comes back with it", "[net]") {
  Lab lab;
  const auto [a, b] = lab.connected();
  lab.n.setRouters({{"lab", "secret123", -50, false}}, lab.now);
  CHECK(lab.n.link(1) == Link::Lost);
  CHECK(lab.n.state(1, a) == State::Closed);
  CHECK(lab.n.state(2, b) == State::Closed);
  lab.wait(5);
  CHECK(lab.n.link(1) != Link::Joined);
  lab.n.setRouters({{"lab", "secret123"}}, lab.now);
  lab.wait(5);
  CHECK(lab.n.link(1) == Link::Joined);
}

TEST_CASE("Bytes arrive in order, after some time, and once", "[net]") {
  Lab lab;
  const auto [a, b] = lab.connected();
  CHECK(lab.n.send(1, a, "hello ", lab.now) == 6);
  CHECK(lab.n.send(1, a, "world", lab.now) == 5);
  CHECK(lab.n.available(2, b) == 0);
  CHECK(lab.n.next() >= lab.now + kLeast);
  lab.wait(0.05);
  CHECK(lab.n.available(2, b) == 11);
  CHECK(lab.n.read(2, b, 5, true, lab.now) == "hello");
  CHECK(lab.n.read(2, b, 6, false, lab.now) == "hello ");
  CHECK(lab.n.read(2, b, 100, false, lab.now) == "world");
  CHECK(lab.n.read(2, b, 100, false, lab.now).empty());
  CHECK(lab.n.peer(2, b) == lab.n.address(1));

  // What was sent before the end can still be read after it.
  lab.n.send(2, b, "last", lab.now);
  lab.n.close(2, b, lab.now);
  lab.wait(0.05);
  CHECK(lab.n.available(1, a) == 4);
  CHECK(lab.n.read(1, a, 100, false, lab.now) == "last");
  CHECK(lab.n.state(1, a) == State::Closed);
}

TEST_CASE("Who does not read stops the other one", "[net]") {
  Lab lab;
  const auto [a, b] = lab.connected();
  const std::string much(10'000, 'x');
  std::size_t sent = 0;
  for (int i = 0; i < 10; ++i) {
    sent += lab.n.send(1, a, much, lab.now);
    lab.wait(0.05);
  }
  CHECK(sent == Network::kWindow);
  CHECK(lab.n.space(1, a) == 0);
  CHECK(lab.n.read(2, b, 1000, false, lab.now).size() == 1000);
  lab.wait(0.05);
  CHECK(lab.n.space(1, a) == 1000);
}

TEST_CASE("Connections that cannot be made", "[net]") {
  Lab lab;
  lab.joinBoth();
  const int refused = lab.n.connect(1, lab.n.address(2), 81, lab.now); // nobody listens
  CHECK(lab.n.state(1, refused) == State::Connecting);
  lab.wait(0.1);
  CHECK(lab.n.state(1, refused) == State::Closed);
  CHECK(lab.note(1).find("81") != std::string::npos);

  const int nobody = lab.n.connect(1, *addressOf("192.168.1.77"), 80, lab.now);
  lab.wait(1);
  CHECK(lab.n.state(1, nobody) == State::Connecting); // no answer at all
  lab.wait(30);
  CHECK(lab.n.state(1, nobody) == State::Closed);

  CHECK(lab.n.find(1, "example.com") == 0);
  CHECK(lab.note(1).find("example.com") != std::string::npos);

  int last = 0;
  for (int i = 0; i < 40; ++i) last = lab.n.connect(1, lab.n.address(2), 80, lab.now);
  CHECK(last == -1);
  CHECK(lab.note(1).find("stop()") != std::string::npos);
}

TEST_CASE("A service answers, can be off, and has a name", "[net]") {
  Lab lab;
  lab.n.addService(9, "echo", {7}, std::make_unique<Echo>(), 0);
  lab.joinBoth();
  const Address address = lab.n.find(1, "ECHO");
  REQUIRE(address != 0);
  CHECK(lab.n.find(1, shown(address)) == address);
  const int s = lab.n.connect(1, address, 7, lab.now);
  lab.wait(0.1);
  lab.n.send(1, s, "a", lab.now);
  lab.wait(0.1);
  CHECK(lab.n.read(1, s, 100, false, lab.now) == "<a>");
  lab.n.setOn(9, false, lab.now);
  lab.wait(0.1);
  CHECK(lab.n.state(1, s) == State::Closed);
  const int again = lab.n.connect(1, address, 7, lab.now);
  lab.wait(0.1);
  CHECK(lab.n.state(1, again) == State::Closed);
  lab.n.setOn(9, true, lab.now);
  const int third = lab.n.connect(1, address, 7, lab.now);
  lab.wait(0.1);
  CHECK(lab.n.state(1, third) == State::Open);
}

TEST_CASE("A reset in the middle of a connection", "[net]") {
  Lab lab;
  const auto [a, b] = lab.connected();
  lab.n.send(1, a, "half", lab.now);
  lab.n.reset(1, lab.now);
  CHECK(lab.n.link(1) == Link::Idle);
  CHECK(lab.n.state(1, a) == State::Closed);
  lab.wait(0.1);
  CHECK(lab.n.read(2, b, 100, false, lab.now) == "half");
  CHECK(lab.n.state(2, b) == State::Closed);
  lab.wait(5);
  CHECK(lab.n.link(1) == Link::Idle); // nobody called join()
}

TEST_CASE("A board opens an access point of its own", "[net]") {
  Lab lab;
  lab.n.setRouters({}, 0);
  CHECK_FALSE(lab.n.open(1, "mine", "short", 0));
  CHECK(lab.note(1).find("8") != std::string::npos);
  REQUIRE(lab.n.open(1, "mine", "12345678", 0));
  CHECK(shown(lab.n.ownAddress(1)) == "192.168.4.1");
  lab.n.join(2, "mine", "12345678", 0);
  lab.wait(3);
  REQUIRE(lab.n.link(2) == Link::Joined);
  CHECK(shown(lab.n.address(2)) == "192.168.4.2");
  CHECK(shown(lab.n.gateway(2)) == "192.168.4.1");
  CHECK(lab.n.guests(1) == 1);
  lab.n.listen(1, 80, lab.now);
  const int s = lab.n.connect(2, lab.n.ownAddress(1), 80, lab.now);
  lab.wait(0.1);
  CHECK(lab.n.state(2, s) == State::Open);
  lab.n.shut(1, lab.now);
  CHECK(lab.n.link(2) == Link::Lost);
}

TEST_CASE("ESP-NOW goes to one board or to all, without a router", "[net]") {
  Lab lab;
  lab.n.setRouters({}, 0);
  lab.n.addBoard(3, "ESP32", 0);
  lab.n.hear(2, true);
  lab.n.hear(3, true);
  CHECK(lab.n.shout(1, macOf(2), "one", 0));
  lab.wait(0.05);
  const auto frame = lab.n.frame(2);
  REQUIRE(frame);
  CHECK(frame->bytes == "one");
  CHECK(frame->from == macOf(1));
  CHECK_FALSE(lab.n.frame(2));
  CHECK_FALSE(lab.n.frame(3));
  CHECK(lab.n.delivered(1) == std::pair(macOf(2), true));

  CHECK(lab.n.shout(1, kEveryone, "all", lab.now));
  CHECK(lab.n.shout(1, 0x123456, "nobody", lab.now));
  lab.wait(0.1);
  CHECK(lab.n.frame(2)->bytes == "all");
  CHECK(lab.n.frame(3)->bytes == "all");
  CHECK(lab.n.delivered(1) == std::pair(kEveryone, true));
  CHECK(lab.n.delivered(1) == std::pair(Mac{0x123456}, false));
}

TEST_CASE("The time comes from the internet of the router", "[net]") {
  Lab lab;
  lab.n.askTime(1, 0);
  lab.wait(1);
  CHECK_FALSE(lab.n.knowsTime(1)); // not joined
  lab.n.join(1, "lab", "secret123", lab.now);
  lab.wait(4);
  CHECK(lab.n.knowsTime(1));

  Lab dark;
  dark.n.setRouters({{"lab", "secret123", -50, true, false}}, 0);
  dark.n.join(1, "lab", "secret123", 0);
  dark.n.askTime(1, 0);
  dark.wait(4);
  CHECK_FALSE(dark.n.knowsTime(1));
  CHECK(dark.note(1).find("internet") != std::string::npos);
}

TEST_CASE("A weak signal makes messages slower but loses none", "[net]") {
  const auto time = [](double dbm) {
    Lab lab;
    lab.n.setRouters({{"lab", "secret123", dbm}}, 0);
    const auto [a, b] = [&] {
      lab.n.join(1, "lab", "secret123", 0);
      lab.n.join(2, "lab", "secret123", 0);
      lab.wait(10);
      lab.n.listen(2, 80, lab.now);
      const int s = lab.n.connect(1, lab.n.address(2), 80, lab.now);
      lab.wait(10);
      return std::pair(s, lab.n.accept(2, 80));
    }();
    const Time start = lab.now;
    for (int i = 0; i < 50; ++i) lab.n.send(1, a, "0123456789", lab.now);
    while (lab.n.available(2, b) < 500 && lab.now < start + 100 * kSecond) lab.wait(0.001);
    CHECK(lab.n.available(2, b) == 500);
    return lab.now - start;
  };
  CHECK(time(-88) > 5 * time(-50));
}

TEST_CASE("The network does the same however its time is cut", "[net]") {
  const auto run = [](double step) {
    Lab lab;
    lab.n.setRouters({{"lab", "secret123", -84}}, 0);
    lab.n.addService(9, "echo", {7}, std::make_unique<Echo>(), 0);
    lab.n.join(1, "lab", "secret123", 0);
    for (Time t = 0; t < 10 * kSecond; t += static_cast<Time>(step * 1e9)) lab.wait(step);
    const int s = lab.n.connect(1, lab.n.find(1, "echo"), 7, 10 * kSecond);
    lab.n.advance(11 * kSecond);
    lab.n.send(1, s, "abc", 11 * kSecond);
    std::vector<Time> times;
    while (lab.n.next() != kNever && times.size() < 5) times.push_back(lab.n.next()), lab.n.advance(times.back());
    return times;
  };
  CHECK(run(0.01) == run(2.5));
  CHECK_FALSE(run(0.01).empty());
}
