// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/circuit.h"
#include "mcu/radio.h"
#include "net/mqtt.h"
#include "net/web.h"

#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace io {

// A part of the network or of the dashboard, and the texts that belong to it, see
// Component::texts. A web server also has its pages there: "/data" and what is on it.
struct NetworkPart {
  struct Text {
    std::string_view key = {}, name = {}, standard = {}, note = {};
  };
  std::string_view type = {};
  std::vector<Text> texts = {};
  bool hasPages = false;
};
const NetworkPart *findNetworkPart(std::string_view type); // null for all others
std::map<std::string, std::string> standardTexts(std::string_view type);
bool isPagePath(std::string_view path); // "/" or "/data"
inline constexpr std::size_t kMaxTextBytes = 64 * 1024, kMaxPages = 50;

// The network of a circuit: its routers and servers, the radios of its boards, the
// dashboard, and the browser on the computer of the user.
class Wireless {
public:
  Wireless();
  ~Wireless();
  Wireless(const Wireless &) = delete;
  Wireless &operator=(const Wireless &) = delete;

  struct Board {
    ItemId item = 0;
    std::string name = {};
  };
  // Those that stay the same go on.
  void set(const Circuit &circuit, const std::vector<Board> &boards, double now);
  // What sliders and switches stand at now.
  void takeSettings(const std::vector<analog::Part> &parts, double now);
  void restart(); // everything begins anew at time 0
  bool hasParts() const { return !parts_.empty(); }

  mcu::Radio *radio(ItemId board, double start); // of a processor whose time began then
  void reset(ItemId board, double now);
  net::Network &network() { return *network_; }
  const net::Network &network() const { return *network_; }

  const net::Widget *widget(ItemId item) const; // of a part of the dashboard
  void browse(const std::string &address, double now, std::optional<std::string> form = {});
  const net::Browser::Page &page() const;

private:
  class Antenna;
  struct Part {
    ItemId item = 0;
    std::size_t number = 0; // among the analog parts
    const NetworkPart *type = nullptr;
    std::map<std::string, std::string> texts = {};
    std::vector<double> values = {};
    double setting = 0;
    net::Widget widget = {};
    bool told = false; // of a switch or slider: the broker knows where it stands
    std::string text(std::string_view key) const;
    bool isWidget() const { return type->type.starts_with("dash_"); }
  };
  void setRouters(double now);
  void tellControls(double now);
  void hear(const std::string &topic, const std::string &message, net::Time at);
  ItemId activeBroker() const; // the first that is on, or 0
  net::Broker *broker();

  std::unique_ptr<net::Network> network_;
  std::map<ItemId, std::unique_ptr<Antenna>> antennas_;
  std::vector<Part> parts_; // without the boards
};

} // namespace io
