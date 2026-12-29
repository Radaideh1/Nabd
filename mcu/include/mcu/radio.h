// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mcu {

// The radio of a processor, as a program sees it. Whoever runs the machine says what is
// on the other side. No call waits: a program asks again later, as WiFi.h does.
class Radio {
public:
  using Time = std::int64_t; // of the machine, in nanoseconds
  // The same numbers are in mcu/arduino/__net.h.
  enum class What : int {
    Reset = 0,
    Join = 1,     // texts: name, password
    Leave, Status, Address, Gateway, Strength,
    Open = 7,     // texts: name, password
    Shut, Guests, OwnAddress,
    Scan = 11,    // how many there are
    ScanStrength, ScanSecret, ScanName, // of number a; the last one gives a text
    LocalName = 15, // text
    Find = 16,    // text: the address of a name
    Connect = 17, // address a, port b: a socket or -1
    Listen, Unlisten, Accept, // port a
    State = 21,   // socket a: 0 closed, 1 on the way, 2 open
    Space, Available, Close, Peer,
    Hear = 26,    // ESP-NOW, a: on
    AskTime = 27, UnixTime = 28, // seconds since 1970, or -1
    Mac = 29, Delivered = 30, // -1 without one, else the address and 2^48 if it arrived
    Waiting = 31, // whether one of ESP-NOW waits
  };
  struct Frame {
    std::uint64_t from = 0, to = 0;
    std::string bytes = {};
  };

  virtual ~Radio() = default;
  virtual std::int64_t number(Time now, What what, std::int64_t a, std::int64_t b) = 0;
  virtual std::int64_t number(Time now, What what, const std::string &s, const std::string &t) = 0;
  virtual std::string text(Time now, What what, std::int64_t a) = 0;
  virtual std::size_t send(Time now, int socket, std::string_view bytes) = 0; // how many were taken
  virtual std::string read(Time now, int socket, std::size_t most, bool keep) = 0;
  virtual bool shout(Time now, std::uint64_t to, std::string bytes) = 0; // ESP-NOW
  virtual std::optional<Frame> frame(Time now) = 0;
};

} // namespace mcu
