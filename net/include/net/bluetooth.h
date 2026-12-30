// SPDX-License-Identifier: GPL-3.0-or-later
// Bluetooth Low Energy as far as programs need it: boards offer values (GATT), and
// another board or the phone of the simulator connects, reads, writes and is told.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace net {

class Bluetooth {
public:
  using Id = std::uint32_t;
  using Time = std::int64_t; // nanoseconds
  static constexpr Id kPhone = 0xFFFF'FFFE;
  static constexpr Time kInterval = 10'000'000; // what one side says arrives this much later
  static constexpr std::size_t kValues = 32, kBytes = 512, kWaiting = 64;
  enum Property { kRead = 2, kWriteQuick = 4, kWrite = 8, kNotify = 16, kIndicate = 32 };

  struct Value {
    std::string service = {}, uuid = {}, bytes = {};
    int properties = kRead;
  };
  struct Server {
    std::string name = {};
    bool advertising = false;
    std::vector<Value> values = {};
  };
  struct Event {
    enum class Kind : std::uint8_t { None, Connected, Disconnected, Written, Notified } kind = Kind::None;
    int index = 0;
    std::string bytes = {};
    Time at = 0;
  };

  void begin(Id id, std::string name) { servers_[id].name = std::move(name); }
  int add(Id id, std::string service, std::string uuid); // its number, or -1
  void setProperties(Id id, int index, int properties);
  void advertise(Id id, bool on);
  void set(Id id, int index, std::string bytes);
  void notify(Id id, int index, Time now); // to the one that is connected

  std::vector<Id> advertising() const;
  const Server *server(Id id) const;
  bool connect(Id central, Id peripheral, Time now);
  void disconnect(Id one, Time now); // either side
  Id peer(Id one) const;             // 0: with nobody
  // By the central. False if this value cannot be written.
  bool write(Id central, int index, std::string bytes, Time now);
  // The next event for this one that has arrived, or one of kind None.
  Event take(Id one, Time now);
  void reset(Id id, Time now);
  void clear() { servers_.clear(), links_.clear(), events_.clear(); }

private:
  void tell(Id to, Event::Kind kind, Time now, int index = 0, std::string bytes = {});
  Value *value(Id id, int index);
  std::map<Id, Server> servers_;
  std::map<Id, Id> links_; // both ways
  std::map<Id, std::deque<Event>> events_;
};

} // namespace net
