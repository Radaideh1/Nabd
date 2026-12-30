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
    // Bluetooth Low Energy. A value is read with text(), and set with send() to
    // socket kBleOwn + its number, or written to the other side with kBlePeer + number.
    BleBegin = 32, // text: name
    BleAdd = 33,   // texts: service, value; gives its number
    BleProperties = 34, // number a, b
    BleAdvertise = 35,  // a: on
    BleScan = 36,       // how many offer themselves
    BleFound = 37,      // of number a: its id
    BleName = 38,       // text, of id a
    BleConnect = 39,    // to id a
    BleDisconnect = 40,
    BleConnected = 41,
    BleFind = 42,   // texts: service, value of the other side; gives its number or -1
    BleEvent = 43,  // the next one: kind, and 256 times the number of the value
    BleBytes = 44,  // text: what came with it
    BleOwn = 45,    // text: own value a
    BlePeer = 46,   // text: value a of the other side
    BleNotify = 47, // value a
    BleServices = 48, // text: services that id a offers
    Cable = 49,       // joins the first router by wire; 0 if there is none
  };
  struct Frame {
    std::uint64_t from = 0, to = 0;
    std::string bytes = {};
  };

  static constexpr int kBleOwn = 0x100000, kBlePeerValue = 0x200000;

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
