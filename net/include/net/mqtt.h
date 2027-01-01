// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "net/network.h"

#include <functional>

namespace net {

// Whether a topic is one of those that a filter with + and # stands for.
bool matches(std::string_view filter, std::string_view topic);

// An MQTT broker, version 3.1.1, byte by byte as the real ones. It keeps nothing for
// clients that are away, except for the retained messages.
class Broker : public Service {
public:
  static constexpr int kPort = 1883;

  // With a user, clients have to name both.
  void setUser(std::string user, std::string password) { user_ = std::move(user), password_ = std::move(password); }
  // Is told all that is published: topic and message.
  using Listener = std::function<void(const std::string &, const std::string &, Time)>;
  void setListener(Listener listener) { listener_ = std::move(listener); }
  // From the dashboard. It arrives a moment later, like that of a board.
  void publish(Network &n, std::string topic, std::string message, bool retain, Time now);
  const std::map<std::string, std::string> &retained() const { return retained_; }

  void start(Network &n, HostId self) override;
  void stop() override;
  void opened(Network &n, int socket) override;
  void received(Network &n, int socket, std::string_view bytes) override;
  void closed(Network &n, int socket) override;
  void woke(Network &n) override;

private:
  struct Client {
    std::string buffer = {}, id = {};
    bool connected = false;
    Time heard = 0, patience = 0; // 0: for ever
    bool hasWill = false, willStays = false;
    std::string willTopic = {}, will = {};
    std::map<std::string, int> filters = {}; // with their QoS
  };
  struct Waiting {
    std::string topic, message;
    bool retain;
  };
  bool packet(Network &n, int socket, unsigned char head, std::string_view body); // false: end the connection
  bool connect(Network &n, int socket, std::string_view body);
  void spread(Network &n, HostId from, const std::string &topic, const std::string &message, bool retain);
  void send(Network &n, int socket, const std::string &topic, const std::string &message, int qos, bool retained);
  void look(Network &n, Time at); // at the clients, but asks only once for the next time
  void end(Network &n, int socket, bool withWill);

  std::string user_, password_;
  Listener listener_;
  std::map<int, Client> clients_;
  std::map<std::string, std::string> retained_;
  std::deque<Waiting> waiting_;
  Time looksAt_ = kNever; // when it wants to see next whether all clients are still there
  std::uint16_t number_ = 0;
};

// What a part of the dashboard shows.
struct Widget {
  std::string topic = {};
  std::string text = {};         // the last message
  std::optional<double> value = {}; // if it is a number
  Time at = -1;                  // when it came; below 0: never
  std::vector<std::pair<Time, double>> history = {};
  bool operator==(const Widget &) const = default;
};
inline constexpr std::size_t kHistory = 600; // values of a curve
std::optional<double> numberIn(std::string_view text); // also "on" and "off"
void show(Widget &widget, const std::string &message, Time at);

} // namespace net
