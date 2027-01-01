// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "net/bluetooth.h"

#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace net {

using Time = std::int64_t; // nanoseconds
inline constexpr Time kNever = std::numeric_limits<Time>::max();
inline constexpr Time kMillisecond = 1'000'000, kSecond = 1'000'000'000;
// Nothing that a host does reaches another one earlier. So hosts may be simulated
// this far apart.
inline constexpr Time kLeast = kMillisecond;

using HostId = std::uint32_t; // chosen from outside, not 0
using Address = std::uint32_t; // 192.168.1.1 is 0xC0A80101; 0 is none
using Mac = std::uint64_t;     // the lowest 48 bits
inline constexpr Mac kEveryone = 0xFFFF'FFFF'FFFF;

std::string shown(Address address);
std::optional<Address> addressOf(std::string_view text); // four numbers
Mac macOf(HostId host);

// Seconds since 1970 at time 0: the first of January 2027, noon. The clocks begin
// at the same moment.
inline constexpr std::int64_t kStartOfTime = 1'798'804'800;

struct Router {
  std::string name = {}, password = {}; // no password: open for all
  double dbm = -50;     // how strong its signal is at all boards
  bool on = true;
  bool internet = true; // only the time comes from there
  bool operator==(const Router &) const = default;
};

// The numbers are those of WiFi.status().
enum class Link : std::uint8_t { Idle = 0, NoName = 1, Joined = 3, WrongPassword = 4, Lost = 5, Left = 6 };

enum class State : std::uint8_t { Closed, Connecting, Open };

class Network;

// A computer that is not a board. It is told what arrives, at that moment.
class Service {
public:
  virtual ~Service() = default;
  virtual void start(Network &, HostId self) { self_ = self; } // also after it was off
  virtual void stop() {}                 // its connections are gone already
  virtual void opened(Network &, int /*socket*/) {}
  virtual void received(Network &, int socket, std::string_view bytes) = 0;
  virtual void closed(Network &, int /*socket*/) {} // or never opened
  virtual void woke(Network &) {}        // see Network::wake()

protected:
  HostId self_ = 0;
};

struct Frame { // of ESP-NOW
  Mac from = 0, to = 0;
  std::string bytes = {};
};

// Something that went over the network, for the user.
struct Message {
  Time at = 0;
  std::string from = {}, to = {}, text = {};
  bool good = true;
  bool operator==(const Message &) const = default;
};

// Several boards use it at slightly different times: a call has the time of its board.
// What it causes elsewhere waits as an event until advance(). Before that no board may
// pass next(). The same calls at the same times always do the same.
class Network {
public:
  // --- What is there ---
  void setRouters(std::vector<Router> routers, Time now);
  const std::vector<Router> &routers() const { return routers_; }
  void addBoard(HostId id, std::string name, Time now);
  // `ports`: where it listens.
  void addService(HostId id, std::string name, std::vector<int> ports, std::unique_ptr<Service> service, Time now);
  void rename(HostId id, std::string name);
  void setOn(HostId id, bool on, Time now); // services only
  void remove(HostId id, Time now);
  bool has(HostId id) const { return hosts_.contains(id); }
  Service *service(HostId id);
  const Service *service(HostId id) const { return const_cast<Network *>(this)->service(id); }
  // A board began anew: it knows nothing any more.
  void reset(HostId id, Time now);
  // Everything begins anew at time 0.
  void restart();

  // --- Time ---
  Time next() const { return events_.empty() ? kNever : std::get<0>(events_.begin()->first); }
  void advance(Time to); // does everything that is due until then
  Time now() const { return now_; } // for services
  void wake(HostId id, Time at);    // calls Service::woke()
  std::size_t waiting() const { return events_.size(); } // events that are still to come

  // --- Wi-Fi of a board ---
  void join(HostId id, std::string name, std::string password, Time now);
  void leave(HostId id, Time now);
  Link link(HostId id) const;
  Address address(HostId id) const;     // 0 without one
  Address gateway(HostId id) const;
  double strength(HostId id) const;     // dBm, 0 without one
  std::vector<Router> heard(HostId id) const; // those that it can find, the strongest first
  // Its own access point. False if the name or the password is not possible.
  bool open(HostId id, std::string name, std::string password, Time now);
  void shut(HostId id, Time now);
  int guests(HostId id) const;
  Address ownAddress(HostId id) const;  // of its access point, 0 without one
  void setLocalName(HostId id, std::string name); // name.local
  // The address of the host with this name, or 0. The reason goes to the notes.
  Address find(HostId id, std::string_view name);

  // --- Connections. A socket has a number for each host. ---
  static constexpr std::size_t kWindow = 16 * 1024; // bytes on the way or not read yet
  static constexpr int kSockets = 16;               // of a board
  int connect(HostId id, Address to, int port, Time now); // -1 if there are too many
  void listen(HostId id, int port, Time now);
  void unlisten(HostId id, int port, Time now);
  int accept(HostId id, int port);                  // -1 without a new one
  State state(HostId id, int socket) const;
  std::size_t space(HostId id, int socket) const;   // so much can be sent now
  std::size_t send(HostId id, int socket, std::string_view bytes, Time now); // how many were taken
  std::size_t available(HostId id, int socket) const;
  std::string read(HostId id, int socket, std::size_t most, bool keep, Time now);
  void close(HostId id, int socket, Time now);
  Address peer(HostId id, int socket) const;

  // --- ESP-NOW: from board to board without a router ---
  void hear(HostId id, bool on);
  bool shout(HostId id, Mac to, std::string bytes, Time now); // false if too much waits
  std::optional<Frame> frame(HostId id);         // the next one that arrived
  bool frameWaits(HostId id) const;
  std::optional<std::pair<Mac, bool>> delivered(HostId id); // of the next one that was sent

  // --- Time server ---
  Bluetooth &bluetooth() { return bluetooth_; }
  const Bluetooth &bluetooth() const { return bluetooth_; }

  void askTime(HostId id, Time now);
  bool knowsTime(HostId id) const;

  // --- For the user ---
  std::string nameOf(HostId id) const; // 0 is the dashboard
  void note(HostId id, std::string text); // once for each text
  bool hasNotes() const { return hasNotes_; }
  std::vector<std::string> takeNotes(HostId id);
  void log(HostId from, HostId to, std::string text, bool good = true);
  static constexpr std::size_t kLog = 2000;
  const std::deque<Message> &messages() const { return log_; }
  std::uint64_t logged() const { return logged_; } // all of them
  // Who is at the other end.
  HostId peerHost(HostId id, int socket) const;

private:
  struct End {
    State state = State::Closed;
    HostId host = 0; // the other one
    int socket = 0;
    std::string inbox = {};
    std::size_t waiting = 0; // sent and not read yet
    std::size_t taken = 0;   // read here, but the other side does not know yet
    Time last = 0;           // when the last bytes arrive there
  };
  struct Host {
    std::string name = {}, localName = {};
    std::unique_ptr<Service> service = {}; // null for a board
    bool on = true;
    Address address = 0;      // in the lab
    std::vector<int> servicePorts = {};
    // Wi-Fi
    bool wants = false;
    std::string routerName = {}, password = {};
    unsigned attempt = 0;
    Link link = Link::Idle;
    HostId at = 0;            // the board whose access point it joined; 0: a router
    Address guest = 0;        // its address there
    bool opened = false;      // its own access point
    std::string ownName = {}, ownPassword = {};
    // Connections
    std::map<int, End> ends = {};
    int nextSocket = 1;
    std::map<int, std::deque<int>> ports = {};
    // ESP-NOW
    bool hears = false;
    std::deque<Frame> frames = {};
    std::deque<std::pair<Mac, bool>> results = {};
    int flying = 0;
    bool wantsTime = false, knowsTime = false;
    std::uint64_t sequence = 0;
    std::uint32_t dice = 1;
    std::vector<std::string> notes = {};
    std::set<std::string> told = {};
  };
  struct Event {
    enum class Kind : std::uint8_t { Join, Connect, Accept, Refuse, Data, Read, Close, Frame, Delivered, Clock, Wake } kind;
    HostId from = 0, to = 0;
    int fromSocket = 0, toSocket = 0;
    unsigned number = 0;   // port, attempt, count of bytes
    std::string bytes = {};
    Mac mac = 0;
    bool good = true;
  };
  using Key = std::tuple<Time, HostId, std::uint64_t>;

  Host *host(HostId id);
  const Host *host(HostId id) const { return const_cast<Network *>(this)->host(id); }
  End *end(HostId id, int socket);
  const End *end(HostId id, int socket) const { return const_cast<Network *>(this)->end(id, socket); }
  void post(Host &source, HostId id, Time at, Event event);
  Time delay(HostId from, HostId to, std::size_t bytes); // of one message
  double roll(Host &h); // 0 to 1
  const Router *routerOf(const Host &h) const;
  bool inLab(const Host &h) const { return h.service || (h.link == Link::Joined && h.at == 0); }
  HostId hostAt(HostId asking, Address address) const; // 0 if it cannot be reached
  void finish(Event &event);
  void tryJoin(HostId id, Host &h, Time now);
  void lose(HostId id, Host &h, Link link, Time now); // the Wi-Fi is gone
  void dropAll(HostId id, Host &h, Time now); // its connections
  void check(Time now); // whether all are still where they were
  Address freeAddress(int first) const;

  std::vector<Router> routers_;
  Bluetooth bluetooth_;
  std::map<HostId, Host> hosts_;
  std::map<Key, Event> events_;
  Time now_ = 0;
  std::deque<Message> log_;
  std::uint64_t logged_ = 0;
  bool hasNotes_ = false; // some that were not taken
};

} // namespace net
