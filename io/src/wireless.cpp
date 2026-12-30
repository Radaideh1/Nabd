// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/wireless.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <utility>

namespace io {
namespace {

constexpr net::HostId kComputer = 0xFFFF'FFFF;

net::Time timeAt(double seconds) { return std::llround(seconds * 1e9); }

std::string shortNumber(double value) {
  char text[32];
  const double rounded = std::round(value * 100) / 100;
  const auto end = std::to_chars(text, text + sizeof(text), rounded == 0 ? 0 : rounded).ptr;
  return {text, end};
}

} // namespace

const NetworkPart *findNetworkPart(std::string_view type) {
  static const NetworkPart::Text kTopic{"topic", "Topic", "home/value", "The name under which the boards publish it"};
  static const NetworkPart::Text kTitle{"title", "Title", "", "Shown instead of the topic"};
  static const NetworkPart::Text kUnit{"unit", "Unit", "", "Shown behind the value, for example °C"};
  static const std::vector<NetworkPart> kParts = {
      {"router", {{"name", "Name (SSID)", "lab", "As in WiFi.begin(\"name\", \"password\")"}, {"password", "Password", "secret123", "At least 8 letters, or empty for an open Wi-Fi"}}},
      {"mqtt_broker", {{"name", "Name", "broker", "As in client.setServer(\"name\", 1883)"}, {"user", "User", "", "Empty: everybody may connect"}, {"password", "Password", "", ""}}},
      {"web_server", {{"name", "Name", "server", "As in http.begin(\"http://name/data\")"}}, true},
      {"dash_value", {kTopic, kTitle, kUnit}},
      {"dash_gauge", {kTopic, kTitle, kUnit}},
      {"dash_curve", {kTopic, kTitle, kUnit}},
      {"dash_switch", {{"topic", "Topic", "home/switch", "The boards subscribe to it"}, kTitle, {"on", "Message for on", "1", ""}, {"off", "Message for off", "0", ""}}},
      {"dash_slider", {{"topic", "Topic", "home/slider", "The boards subscribe to it"}, kTitle, kUnit}},
  };
  const auto it = std::find_if(kParts.begin(), kParts.end(), [type](const NetworkPart &p) { return p.type == type; });
  return it == kParts.end() ? nullptr : &*it;
}

std::map<std::string, std::string> standardTexts(std::string_view type) {
  std::map<std::string, std::string> all;
  if (const NetworkPart *part = findNetworkPart(type)) {
    for (const NetworkPart::Text &t : part->texts) all[std::string(t.key)] = t.standard;
    if (part->hasPages) all["/data"] = "{\"temperature\": 21.5}";
  }
  return all;
}

bool isPagePath(std::string_view path) {
  return path.starts_with('/') && path.size() <= 200 && std::none_of(path.begin(), path.end(), [](char c) { return static_cast<unsigned char>(c) <= ' ' || c == '?' || c == '#'; });
}

// The radio of one board, in the time of its processor.
class Wireless::Antenna : public mcu::Radio {
public:
  Antenna(net::Network &network, ItemId id) : n_(network), id_(id) {}
  net::Time start = 0;

  std::int64_t number(Time now, What what, std::int64_t a, std::int64_t b) override {
    const net::Time at = start + now;
    const int socket = static_cast<int>(a), port = static_cast<int>(a);
    switch (what) {
    case What::Reset: n_.reset(id_, at); return 0;
    case What::Leave: n_.leave(id_, at); return 0;
    case What::Status: return static_cast<int>(n_.link(id_));
    case What::Address: return n_.address(id_);
    case What::Gateway: return n_.gateway(id_);
    case What::Strength: return std::llround(n_.strength(id_));
    case What::Shut: n_.shut(id_, at); return 0;
    case What::Guests: return n_.guests(id_);
    case What::OwnAddress: return n_.ownAddress(id_);
    case What::Scan: return static_cast<std::int64_t>(n_.heard(id_).size());
    case What::ScanStrength:
    case What::ScanSecret: {
      const std::vector<net::Router> all = n_.heard(id_);
      if (a < 0 || a >= static_cast<std::int64_t>(all.size())) return 0;
      const net::Router &r = all[static_cast<std::size_t>(a)];
      return what == What::ScanStrength ? std::llround(r.dbm) : r.password.empty() ? 0 : 1;
    }
    case What::Connect: return n_.connect(id_, static_cast<net::Address>(a), static_cast<int>(b), at);
    case What::Listen: n_.listen(id_, port, at); return 0;
    case What::Unlisten: n_.unlisten(id_, port, at); return 0;
    case What::Accept: return n_.accept(id_, port);
    case What::State: return static_cast<int>(n_.state(id_, socket));
    case What::Space: return static_cast<std::int64_t>(n_.space(id_, socket));
    case What::Available: return static_cast<std::int64_t>(n_.available(id_, socket));
    case What::Close: n_.close(id_, socket, at); return 0;
    case What::Peer: return n_.peer(id_, socket);
    case What::Hear: n_.hear(id_, a != 0); return 0;
    case What::AskTime: n_.askTime(id_, at); return 0;
    case What::UnixTime: return n_.knowsTime(id_) ? net::kStartOfTime + at / net::kSecond : -1;
    case What::Mac: return static_cast<std::int64_t>(net::macOf(id_));
    case What::Delivered: {
      const auto next = n_.delivered(id_);
      return next ? static_cast<std::int64_t>(next->first | (next->second ? std::uint64_t{1} << 48 : 0)) : -1;
    }
    case What::Waiting: return n_.frameWaits(id_) ? 1 : 0;
    case What::Cable: {
      const std::vector<net::Router> all = n_.heard(id_);
      if (all.empty()) return 0;
      n_.join(id_, all.front().name, all.front().password, at);
      return 1;
    }
    case What::BleProperties: n_.bluetooth().setProperties(id_, static_cast<int>(a), static_cast<int>(b)); return 0;
    case What::BleAdvertise: n_.bluetooth().advertise(id_, a != 0); return 0;
    case What::BleScan: return static_cast<std::int64_t>(n_.bluetooth().advertising().size());
    case What::BleFound: {
      const auto all = n_.bluetooth().advertising();
      return a >= 0 && a < static_cast<std::int64_t>(all.size()) ? all[static_cast<std::size_t>(a)] : 0;
    }
    case What::BleConnect: return n_.bluetooth().connect(id_, static_cast<net::HostId>(a), at) ? 1 : 0;
    case What::BleDisconnect: n_.bluetooth().disconnect(id_, at); return 0;
    case What::BleConnected: return n_.bluetooth().peer(id_) != 0 ? 1 : 0;
    case What::BleEvent: {
      net::Bluetooth::Event next = n_.bluetooth().take(id_, at);
      came_ = std::move(next.bytes);
      return static_cast<int>(next.kind) + 256 * next.index;
    }
    case What::BleNotify: n_.bluetooth().notify(id_, static_cast<int>(a), at); return 0;
    case What::BleBegin: case What::BleAdd: case What::BleFind: case What::BleName: case What::BleBytes: case What::BleOwn: case What::BlePeer: case What::BleServices:
    case What::Join: case What::Open: case What::LocalName: case What::Find: case What::ScanName: break; // those with texts
    }
    return 0;
  }
  std::int64_t number(Time now, What what, const std::string &s, const std::string &t) override {
    const net::Time at = start + now;
    if (what == What::Join) return n_.join(id_, s, t, at), 1;
    if (what == What::Open) return n_.open(id_, s, t, at) ? 1 : 0;
    if (what == What::LocalName) return n_.setLocalName(id_, s), 1;
    if (what == What::BleBegin) return n_.bluetooth().begin(id_, s), 1;
    if (what == What::BleAdd) return n_.bluetooth().add(id_, s, t);
    if (what == What::BleFind) {
      if (const auto *other = n_.bluetooth().server(n_.bluetooth().peer(id_)))
        for (std::size_t i = 0; i < other->values.size(); ++i)
          if (other->values[i].service == s && other->values[i].uuid == t) return static_cast<std::int64_t>(i);
      return -1;
    }
    return what == What::Find ? n_.find(id_, s) : 0;
  }
  std::string text(Time, What what, std::int64_t a) override {
    const net::Bluetooth &ble = n_.bluetooth();
    const auto valueOf = [&](net::HostId id) {
      const auto *server = ble.server(id);
      return server && a >= 0 && a < static_cast<std::int64_t>(server->values.size()) ? server->values[static_cast<std::size_t>(a)].bytes : std::string();
    };
    switch (what) {
    case What::BleBytes: return came_;
    case What::BleOwn: return valueOf(id_);
    case What::BlePeer: return valueOf(ble.peer(id_));
    case What::BleName:
    case What::BleServices: {
      const auto *server = ble.server(static_cast<net::HostId>(a));
      if (!server) return {};
      if (what == What::BleName) return server->name;
      std::string all;
      for (const auto &v : server->values) all += v.service + ";";
      return all;
    }
    default: break;
    }
    const std::vector<net::Router> all = n_.heard(id_);
    return what == What::ScanName && a >= 0 && a < static_cast<std::int64_t>(all.size()) ? all[static_cast<std::size_t>(a)].name : std::string();
  }
  std::size_t send(Time now, int socket, std::string_view bytes) override {
    if (socket >= kBlePeerValue) return n_.bluetooth().write(id_, socket - kBlePeerValue, std::string(bytes), start + now) ? bytes.size() : 0;
    if (socket >= kBleOwn) return n_.bluetooth().set(id_, socket - kBleOwn, std::string(bytes)), bytes.size();
    return n_.send(id_, socket, bytes, start + now);
  }
  std::string read(Time now, int socket, std::size_t most, bool keep) override { return n_.read(id_, socket, most, keep, start + now); }
  bool shout(Time now, std::uint64_t to, std::string bytes) override { return n_.shout(id_, to, std::move(bytes), start + now); }
  std::optional<Frame> frame(Time) override {
    auto next = n_.frame(id_);
    return next ? std::optional(Frame{next->from, next->to, std::move(next->bytes)}) : std::nullopt;
  }

private:
  net::Network &n_;
  ItemId id_;
  std::string came_; // with the last event of Bluetooth
};

Wireless::Wireless() : network_(std::make_unique<net::Network>()) { network_->addService(kComputer, "Computer", {}, std::make_unique<net::Browser>(), 0); }
Wireless::~Wireless() = default;

std::string Wireless::Part::text(std::string_view key) const {
  if (const auto it = texts.find(std::string(key)); it != texts.end()) return it->second;
  for (const NetworkPart::Text &t : type->texts)
    if (t.key == key) return std::string(t.standard);
  return {};
}

ItemId Wireless::activeBroker() const {
  const auto it = std::find_if(parts_.begin(), parts_.end(), [](const Part &p) { return p.type->type == "mqtt_broker" && p.setting > 0.5; });
  return it == parts_.end() ? 0 : it->item;
}
net::Broker *Wireless::broker() { return dynamic_cast<net::Broker *>(network_->service(activeBroker())); }

void Wireless::set(const Circuit &circuit, const std::vector<Board> &boards, double now) {
  const net::Time at = timeAt(now);
  std::erase_if(antennas_, [&](const auto &a) {
    const bool gone = std::none_of(boards.begin(), boards.end(), [&](const Board &b) { return b.item == a.first; });
    if (gone) network_->remove(a.first, at);
    return gone;
  });

  const ItemId before = activeBroker();
  std::vector<Part> next;
  for (std::size_t p = 0; p < circuit.analogParts.size(); ++p) {
    const NetworkPart *type = findNetworkPart(circuit.analogParts[p].type->id);
    if (!type) continue;
    Part &part = next.emplace_back(Part{circuit.analogItems[p], p, type, {}, circuit.analogParts[p].values, circuit.analogParts[p].setting});
    if (p < circuit.analogWords.size()) part.texts = circuit.analogWords[p].texts;
    const auto old = std::find_if(parts_.begin(), parts_.end(), [&](const Part &o) { return o.item == part.item && o.type == type; });
    if (old == parts_.end()) continue;
    part.setting = old->setting;
    if (old->text("topic") == part.text("topic")) part.widget = std::move(old->widget);
    part.told = old->told && old->texts == part.texts && old->values == part.values;
  }
  for (const Part &old : parts_)
    if (std::none_of(next.begin(), next.end(), [&](const Part &p) { return p.item == old.item && p.type == old.type; })) network_->remove(old.item, at);
  parts_ = std::move(next);

  for (const Part &p : parts_) {
    const bool isBroker = p.type->type == "mqtt_broker";
    if (!isBroker && !p.type->hasPages) continue;
    if (!network_->has(p.item)) {
      if (isBroker) network_->addService(p.item, p.text("name"), {net::Broker::kPort}, std::make_unique<net::Broker>(), at);
      else network_->addService(p.item, p.text("name"), {net::WebServer::kPort, 443}, std::make_unique<net::WebServer>(), at);
    }
    network_->rename(p.item, p.text("name"));
    network_->setOn(p.item, p.setting > 0.5, at);
    if (auto *broker = dynamic_cast<net::Broker *>(network_->service(p.item))) {
      broker->setUser(p.text("user"), p.text("password"));
      broker->setListener([this, id = p.item](const std::string &topic, const std::string &message, net::Time t) {
        if (activeBroker() == id) hear(topic, message, t);
      });
    }
    if (auto *server = dynamic_cast<net::WebServer *>(network_->service(p.item))) {
      net::WebServer::Pages pages;
      for (const auto &[key, text] : p.texts)
        if (isPagePath(key)) pages[key] = text;
      server->setPages(std::move(pages));
    }
  }
  // The dashboard belongs to the first broker that is on.
  const net::Broker *const first = broker();
  if (activeBroker() != before)
    for (Part &p : parts_) p.told = false;
  for (Part &p : parts_) {
    if (!p.isWidget()) continue;
    p.widget.topic = p.text("topic");
    if (!first || p.widget.at >= 0) continue;
    for (const auto &[topic, message] : first->retained())
      if (net::matches(p.widget.topic, topic)) net::show(p.widget, message, at);
  }
  for (const Board &b : boards) {
    if (network_->has(b.item)) {
      network_->rename(b.item, b.name);
    } else {
      network_->addBoard(b.item, b.name, at);
      antennas_[b.item] = std::make_unique<Antenna>(*network_, b.item);
    }
  }
  setRouters(now);
  tellControls(now);
}

void Wireless::setRouters(double now) {
  std::vector<net::Router> routers;
  for (const Part &p : parts_) {
    if (p.type->type != "router") continue;
    analog::Part like{analog::findPartType("router"), p.values, p.setting};
    routers.push_back({p.text("name"), p.text("password"), analog::chosen(like), true, !p.values.empty() && p.values[0] >= 0.5});
  }
  network_->setRouters(std::move(routers), timeAt(now));
}

void Wireless::takeSettings(const std::vector<analog::Part> &parts, double now) {
  for (Part &p : parts_) {
    if (p.number >= parts.size() || parts[p.number].setting == p.setting) continue;
    p.setting = parts[p.number].setting;
    if (p.type->type == "router") setRouters(now);
    else if (!p.isWidget()) network_->setOn(p.item, p.setting > 0.5, timeAt(now));
    if (p.type->type == "mqtt_broker") // it forgot everything
      for (Part &other : parts_) other.told = false;
    p.told = false;
  }
  tellControls(now);
}

// The switches and sliders of the dashboard. The broker keeps the message, so a board
// that subscribes later gets it too.
void Wireless::tellControls(double now) {
  net::Broker *const to = broker();
  if (!to) return;
  for (Part &p : parts_) {
    const bool isSwitch = p.type->type == "dash_switch";
    if (p.told || (!isSwitch && p.type->type != "dash_slider")) continue;
    const double low = !p.values.empty() ? p.values[0] : 0, high = p.values.size() > 1 ? p.values[1] : 100;
    to->publish(*network_, p.text("topic"), isSwitch ? p.text(p.setting > 0.5 ? "on" : "off") : shortNumber(low + (high - low) * p.setting), true, timeAt(now));
    p.told = true;
  }
}

void Wireless::hear(const std::string &topic, const std::string &message, net::Time at) {
  for (Part &p : parts_)
    if (p.isWidget() && net::matches(p.widget.topic, topic)) net::show(p.widget, message, at);
}

void Wireless::restart() {
  network_->restart();
  for (Part &p : parts_) p.widget = {.topic = p.widget.topic}, p.told = false;
  for (auto &[id, antenna] : antennas_) antenna->start = 0;
  tellControls(0);
}

mcu::Radio *Wireless::radio(ItemId board, double start) {
  const auto it = antennas_.find(board);
  if (it == antennas_.end()) return nullptr;
  it->second->start = timeAt(start);
  return it->second.get();
}

void Wireless::reset(ItemId board, double now) {
  network_->reset(board, timeAt(now));
}

const net::Widget *Wireless::widget(ItemId item) const {
  const auto it = std::find_if(parts_.begin(), parts_.end(), [item](const Part &p) { return p.item == item && p.isWidget(); });
  return it == parts_.end() ? nullptr : &it->widget;
}

void Wireless::browse(const std::string &address, double now, std::optional<std::string> form) {
  dynamic_cast<net::Browser &>(*network_->service(kComputer)).open(*network_, address, timeAt(now), std::move(form));
}
const net::Browser::Page &Wireless::page() const { return dynamic_cast<const net::Browser &>(*std::as_const(*network_).service(kComputer)).page(); }

} // namespace io
