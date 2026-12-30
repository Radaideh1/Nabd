// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/network.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <utility>

namespace net {
namespace {

constexpr Address kLabNet = 0xC0A80100, kOwnNet = 0xC0A80400; // 192.168.1.x and 192.168.4.x
constexpr Time kJoining = 1200 * kMillisecond, kAgain = 2 * kSecond, kNoAnswer = 20 * kSecond;
constexpr double kGone = -90, kWeak = -75; // dBm: nothing gets through; messages begin to get lost
constexpr std::size_t kMaxFrames = 100;
constexpr int kMaxFlying = 20;

bool same(std::string_view a, std::string_view b) {
  const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [&](char x, char y) { return low(x) == low(y); });
}
std::string quoted(std::string_view text) { return "\"" + std::string(text) + "\""; }

} // namespace

std::string shown(Address a) {
  return std::to_string(a >> 24) + "." + std::to_string(a >> 16 & 255) + "." + std::to_string(a >> 8 & 255) + "." + std::to_string(a & 255);
}

std::optional<Address> addressOf(std::string_view text) {
  Address all = 0;
  const char *at = text.data(), *const end = at + text.size();
  for (int i = 0; i < 4; ++i) {
    unsigned part = 0;
    const auto [after, error] = std::from_chars(at, end, part);
    if (error != std::errc() || part > 255 || after - at > 3) return std::nullopt;
    all = all << 8 | part;
    if (i < 3 && (after == end || *after != '.')) return std::nullopt;
    at = i < 3 ? after + 1 : after;
  }
  return at == end ? std::optional(all) : std::nullopt;
}

Mac macOf(HostId host) { return Mac{0x246F'2800'0000} | (host & 0xFFFFFF); }

// --- What is there ---

Network::Host *Network::host(HostId id) {
  const auto it = hosts_.find(id);
  return it == hosts_.end() ? nullptr : &it->second;
}

Network::End *Network::end(HostId id, int socket) {
  Host *h = host(id);
  if (!h) return nullptr;
  const auto it = h->ends.find(socket);
  return it == h->ends.end() ? nullptr : &it->second;
}

Service *Network::service(HostId id) {
  Host *h = host(id);
  return h ? h->service.get() : nullptr;
}

Address Network::freeAddress(int first) const {
  for (Address a = kLabNet + static_cast<Address>(first);; ++a)
    if (std::none_of(hosts_.begin(), hosts_.end(), [a](const auto &h) { return h.second.address == a; })) return a;
}

void Network::setRouters(std::vector<Router> routers, Time now) {
  if (routers == routers_) return;
  routers_ = std::move(routers);
  check(now);
}

void Network::addBoard(HostId id, std::string name, Time) {
  const Address address = freeAddress(100);
  Host &h = hosts_[id];
  h.name = std::move(name);
  h.address = address;
  h.dice = id * 2654435761u | 1;
}

void Network::addService(HostId id, std::string name, std::vector<int> ports, std::unique_ptr<Service> service, Time now) {
  const Address address = freeAddress(10);
  Host &h = hosts_[id];
  h.name = std::move(name);
  h.address = address;
  h.servicePorts = std::move(ports);
  h.service = std::move(service);
  h.dice = id * 2654435761u | 1;
  now_ = std::max(now_, now);
  h.service->start(*this, id);
}

void Network::rename(HostId id, std::string name) {
  if (Host *h = host(id)) h->name = std::move(name);
}

void Network::setOn(HostId id, bool on, Time now) {
  Host *h = host(id);
  if (!h || !h->service || h->on == on) return;
  now_ = std::max(now_, now);
  h->on = on;
  if (on) {
    h->service->start(*this, id);
  } else {
    dropAll(id, *h, now);
    h->service->stop();
  }
}

void Network::remove(HostId id, Time now) {
  Host *h = host(id);
  if (!h) return;
  dropAll(id, *h, now);
  hosts_.erase(id);
  check(now);
}

void Network::reset(HostId id, Time now) {
  Host *h = host(id);
  if (!h) return;
  dropAll(id, *h, now);
  bluetooth_.reset(id, now);
  Host fresh;
  fresh.name = h->name;
  fresh.address = h->address;
  fresh.dice = h->dice;
  fresh.nextSocket = h->nextSocket;
  fresh.sequence = h->sequence;
  fresh.attempt = h->attempt + 1;
  *h = std::move(fresh);
  check(now);
}

void Network::restart() {
  events_.clear();
  log_.clear();
  logged_ = 0;
  now_ = 0;
  for (auto &[id, h] : hosts_) {
    Host fresh;
    fresh.name = h.name;
    fresh.address = h.address;
    fresh.servicePorts = h.servicePorts;
    fresh.service = std::move(h.service);
    fresh.on = h.on;
    fresh.dice = id * 2654435761u | 1;
    h = std::move(fresh);
  }
  for (auto &[id, h] : hosts_)
    if (h.service) {
      h.service->stop();
      if (h.on) h.service->start(*this, id);
    }
}

// --- Time ---

void Network::post(Host &source, HostId id, Time at, Event event) {
  event.from = id;
  events_.emplace(Key{at, id, source.sequence++}, std::move(event));
}

double Network::roll(Host &h) {
  h.dice ^= h.dice << 13;
  h.dice ^= h.dice >> 17;
  h.dice ^= h.dice << 5;
  return h.dice / 4294967296.0;
}

// The router repeats what was lost, so a weak signal costs time.
Time Network::delay(HostId from, HostId to, std::size_t bytes) {
  Time time = kLeast + static_cast<Time>(bytes) * 800; // 10 million bits in a second
  Host *source = host(from);
  for (const HostId id : {from, to}) {
    const Host *h = host(id);
    if (!h || h->service) continue;
    time += kMillisecond;
    const Router *router = routerOf(*h);
    const double lost = router ? std::clamp((kWeak - router->dbm) / (kWeak - kGone), 0.0, 1.0) * 0.8 : 0;
    for (int again = 1; again < 10 && lost > 0 && source && roll(*source) < lost; ++again) time += 20 * again * kMillisecond;
  }
  return time;
}

void Network::wake(HostId id, Time at) {
  if (Host *h = host(id)) post(*h, id, at, {.kind = Event::Kind::Wake, .to = id});
}

void Network::advance(Time to) {
  while (next() <= to) {
    auto node = events_.extract(events_.begin());
    now_ = std::get<0>(node.key());
    finish(node.mapped());
  }
  now_ = std::max(now_, to);
}

void Network::finish(Event &e) {
  using Kind = Event::Kind;
  Host *h = host(e.to);
  // Its end of a connection, by the number that the other side has for it.
  const auto mine = [&]() -> std::map<int, End>::iterator {
    return std::find_if(h->ends.begin(), h->ends.end(), [&](const auto &entry) { return entry.second.host == e.from && entry.second.socket == e.fromSocket; });
  };
  switch (e.kind) {
  case Kind::Join:
    if (h && h->wants && h->attempt == e.number && h->link != Link::Joined) tryJoin(e.to, *h, now_);
    return;
  case Kind::Clock:
    if (!h || !h->wantsTime || h->knowsTime || h->link != Link::Joined) return;
    if (const Router *router = routerOf(*h); router && router->internet) h->knowsTime = true;
    else note(e.to, "The time server does not answer, because this Wi-Fi has no internet. Switch it on in the values of the router.");
    return;
  case Kind::Wake:
    if (h && h->service && h->on) h->service->woke(*this);
    return;
  case Kind::Connect: {
    const int port = static_cast<int>(e.number);
    Host *source = host(e.from);
    const bool open = h && (h->service ? h->on && std::find(h->servicePorts.begin(), h->servicePorts.end(), port) != h->servicePorts.end() : h->ports.contains(port) && h->ends.size() < kSockets);
    const Time back = now_ + delay(e.to, e.from, 0);
    if (!open) {
      if (h) post(*h, e.to, back, {.kind = Kind::Refuse, .to = e.from, .toSocket = e.fromSocket});
      else if (source) post(*source, e.from, back, {.kind = Kind::Refuse, .to = e.from, .toSocket = e.fromSocket});
      note(e.from, h && h->service && !h->on ? nameOf(e.to) + " is switched off, so it cannot be reached." : "The connection to " + nameOf(e.to) + " was refused: nothing listens at port " + std::to_string(port) + " there.");
      return;
    }
    const int socket = h->nextSocket++;
    h->ends[socket] = {.state = State::Open, .host = e.from, .socket = e.fromSocket, .last = back};
    post(*h, e.to, back, {.kind = Kind::Accept, .to = e.from, .fromSocket = socket, .toSocket = e.fromSocket});
    if (h->service) h->service->opened(*this, socket);
    else h->ports[port].push_back(socket);
    return;
  }
  case Kind::Accept:
    if (End *it = end(e.to, e.toSocket); it && it->state == State::Connecting) {
      it->state = State::Open;
      it->socket = e.fromSocket;
      if (h->service) h->service->opened(*this, e.toSocket);
    }
    return;
  case Kind::Refuse:
    if (End *it = end(e.to, e.toSocket); it && it->state == State::Connecting) {
      h->ends.erase(e.toSocket);
      if (h->service) h->service->closed(*this, e.toSocket);
    }
    return;
  case Kind::Data: {
    if (!h) return;
    const auto it = mine();
    if (it == h->ends.end()) return;
    const int socket = it->first;
    if (h->service) {
      Host *source = host(e.from);
      if (source) post(*h, e.to, now_ + kLeast, {.kind = Kind::Read, .to = e.from, .fromSocket = socket, .number = static_cast<unsigned>(e.bytes.size())});
      h->service->received(*this, socket, e.bytes);
      return;
    }
    it->second.inbox += e.bytes;
    if (const Host *source = host(e.from); source && !source->service) {
      std::string line = e.bytes.substr(0, std::min<std::size_t>(e.bytes.find_first_of("\r\n"), 100));
      for (char &c : line)
        if (static_cast<unsigned char>(c) < ' ') c = '.';
      if (!line.empty()) log(e.from, e.to, line);
    }
    return;
  }
  case Kind::Read:
    if (!h) return;
    if (const auto it = mine(); it != h->ends.end()) it->second.waiting -= std::min<std::size_t>(it->second.waiting, e.number);
    return;
  case Kind::Close: {
    if (!h) return;
    const auto it = mine();
    if (it == h->ends.end()) return;
    const int socket = it->first;
    if (h->service || it->second.inbox.empty()) h->ends.erase(it);
    else it->second.state = State::Closed;
    if (h->service) h->service->closed(*this, socket);
    return;
  }
  case Kind::Frame: {
    const bool good = h && h->hears;
    if (good && h->frames.size() < kMaxFrames) h->frames.push_back({macOf(e.from), e.mac, e.bytes});
    if (e.mac == kEveryone) return;
    if (Host *source = host(e.from)) post(*source, e.from, now_ + kLeast, {.kind = Kind::Delivered, .to = e.from, .mac = e.mac, .good = good});
    log(e.from, e.to, "ESP-NOW, " + std::to_string(e.bytes.size()) + " bytes", good);
    if (!good && h) note(e.from, "The other board did not take the ESP-NOW message: its program has to call WiFi.mode(WIFI_STA) and esp_now_init().");
    return;
  }
  case Kind::Delivered:
    if (!h) return;
    --h->flying;
    if (h->results.size() < kMaxFrames) h->results.emplace_back(e.mac, e.good);
    return;
  }
}

// --- Wi-Fi ---

const Router *Network::routerOf(const Host &h) const {
  if (h.link != Link::Joined || h.at != 0) return nullptr;
  const auto it = std::find_if(routers_.begin(), routers_.end(), [&](const Router &r) { return r.on && r.name == h.routerName; });
  return it == routers_.end() ? nullptr : &*it;
}

void Network::join(HostId id, std::string name, std::string password, Time now) {
  Host *h = host(id);
  if (!h) return;
  dropAll(id, *h, now);
  h->wants = true;
  h->routerName = std::move(name);
  h->password = std::move(password);
  h->link = Link::Left;
  h->at = 0;
  h->guest = 0;
  post(*h, id, now + kJoining, {.kind = Event::Kind::Join, .to = id, .number = ++h->attempt});
}

void Network::tryJoin(HostId id, Host &h, Time now) {
  const auto router = std::find_if(routers_.begin(), routers_.end(), [&](const Router &r) { return r.on && r.name == h.routerName; });
  const auto board = std::find_if(hosts_.begin(), hosts_.end(), [&](const auto &other) { return other.first != id && other.second.opened && other.second.ownName == h.routerName; });
  const std::string *password = router != routers_.end() ? &router->password : board != hosts_.end() ? &board->second.ownPassword : nullptr;
  if (password && router != routers_.end() && router->dbm <= kGone) {
    h.link = Link::NoName;
    note(id, "The signal of the Wi-Fi " + quoted(h.routerName) + " is too weak here. Move the slider of the router to the right.");
  } else if (!password) {
    h.link = Link::NoName;
    std::string names;
    for (const Router &r : routers_)
      if (r.on) names += (names.empty() ? "" : ", ") + quoted(r.name);
    for (const auto &[other, o] : hosts_)
      if (other != id && o.opened) names += (names.empty() ? "" : ", ") + quoted(o.ownName);
    note(id, "There is no Wi-Fi with the name " + quoted(h.routerName) + ". " + (names.empty() ? std::string("The circuit has no router that is switched on. Place one from the group Network.") : "There is: " + names + ". Capital letters matter."));
  } else if (*password != h.password && !password->empty()) {
    h.link = Link::WrongPassword;
    note(id, "The password for the Wi-Fi " + quoted(h.routerName) + " is wrong. Double-click the router to see it.");
  } else {
    h.link = Link::Joined;
    h.at = router != routers_.end() ? 0 : board->first;
    if (h.at != 0) {
      h.guest = kOwnNet + 2;
      while (std::any_of(hosts_.begin(), hosts_.end(), [&](const auto &o) { return &o.second != &h && o.second.at == h.at && o.second.guest == h.guest; })) ++h.guest;
    }
    if (h.wantsTime && !h.knowsTime) post(h, id, now + 60 * kMillisecond, {.kind = Event::Kind::Clock, .to = id});
    return;
  }
  post(h, id, now + kAgain, {.kind = Event::Kind::Join, .to = id, .number = h.attempt});
}

void Network::lose(HostId id, Host &h, Link link, Time now) {
  dropAll(id, h, now);
  h.link = link;
  h.at = 0;
  h.guest = 0;
}

void Network::leave(HostId id, Time now) {
  Host *h = host(id);
  if (!h) return;
  h->wants = false;
  ++h->attempt;
  lose(id, *h, Link::Left, now);
}

void Network::check(Time now) {
  for (auto &[id, h] : hosts_) {
    if (h.link != Link::Joined) continue;
    bool there = false;
    if (h.at != 0) {
      const Host *board = host(h.at);
      there = board && board->opened && board->ownName == h.routerName;
    } else {
      const Router *router = routerOf(h);
      there = router && router->dbm > kGone && (router->password.empty() || router->password == h.password);
    }
    if (there) continue;
    lose(id, h, Link::Lost, now);
    note(id, "The connection to the Wi-Fi " + quoted(h.routerName) + " is lost.");
    post(h, id, now + kAgain, {.kind = Event::Kind::Join, .to = id, .number = ++h.attempt});
  }
}

Link Network::link(HostId id) const {
  const Host *h = host(id);
  return h ? h->link : Link::Idle;
}
Address Network::address(HostId id) const {
  const Host *h = host(id);
  if (!h || (!h->service && h->link != Link::Joined)) return 0;
  return h->at != 0 ? h->guest : h->address;
}
Address Network::gateway(HostId id) const {
  const Host *h = host(id);
  return !h || h->link != Link::Joined ? 0 : (h->at != 0 ? kOwnNet : kLabNet) + 1;
}
double Network::strength(HostId id) const {
  const Host *h = host(id);
  if (!h || h->link != Link::Joined) return 0;
  const Router *router = routerOf(*h);
  return router ? router->dbm : -50;
}
std::vector<Router> Network::heard(HostId id) const {
  std::vector<Router> all;
  for (const Router &r : routers_)
    if (r.on && r.dbm > kGone) all.push_back(r);
  for (const auto &[other, h] : hosts_)
    if (other != id && h.opened) all.push_back({h.ownName, h.ownPassword});
  std::stable_sort(all.begin(), all.end(), [](const Router &a, const Router &b) { return a.dbm > b.dbm; });
  return all;
}

bool Network::open(HostId id, std::string name, std::string password, Time now) {
  Host *h = host(id);
  if (!h) return false;
  if (name.empty() || name.size() > 32 || (!password.empty() && (password.size() < 8 || password.size() > 63))) {
    note(id, "WiFi.softAP() needs a name with 1 to 32 letters, and a password with 8 to 63 letters or none.");
    return false;
  }
  if (h->opened && h->ownName == name && h->ownPassword == password) return true;
  h->opened = true;
  h->ownName = std::move(name);
  h->ownPassword = std::move(password);
  check(now);
  return true;
}
void Network::shut(HostId id, Time now) {
  if (Host *h = host(id)) h->opened = false;
  check(now);
}
int Network::guests(HostId id) const {
  return static_cast<int>(std::count_if(hosts_.begin(), hosts_.end(), [id](const auto &h) { return h.second.link == Link::Joined && h.second.at == id; }));
}
Address Network::ownAddress(HostId id) const {
  const Host *h = host(id);
  return h && h->opened ? kOwnNet + 1 : 0;
}
void Network::setLocalName(HostId id, std::string name) {
  if (Host *h = host(id)) h->localName = std::move(name);
}

HostId Network::hostAt(HostId asking, Address address) const {
  const Host *a = host(asking);
  if (!a || address == 0) return 0;
  // The computer of the user hears all access points.
  const HostId own = a->opened ? asking : a->at;
  for (const auto &[id, h] : hosts_) {
    if (inLab(*a) && inLab(h) && h.address == address) return id;
    if (address == kOwnNet + 1 && h.opened && (a->service || id == own)) return id;
    if (h.at != 0 && h.guest == address && (a->service || h.at == own)) return id;
  }
  return 0;
}

Address Network::find(HostId id, std::string_view name) {
  if (const auto address = addressOf(name)) return *address;
  const Host *asking = host(id);
  if (!asking) return 0;
  if (!inLab(*asking) && asking->at == 0 && !asking->opened) {
    note(id, "Without Wi-Fi " + quoted(name) + " cannot be reached. Wait until WiFi.status() is WL_CONNECTED.");
    return 0;
  }
  const bool local = name.size() > 6 && same(name.substr(name.size() - 6), ".local");
  std::string names;
  for (const auto &[other, h] : hosts_) {
    if (local && !h.localName.empty() && same(h.localName, name.substr(0, name.size() - 6))) {
      const Address theirs = address(other);
      return theirs != 0 ? theirs : ownAddress(other);
    }
    if (!h.service || h.servicePorts.empty() || !inLab(*asking)) continue;
    if (same(h.name, name)) return h.address;
    names += (names.empty() ? "" : ", ") + quoted(h.name);
  }
  note(id, "There is no computer with the name " + quoted(name) + " in this network, and it has no way to the real internet. " + (names.empty() ? std::string("Place an MQTT broker or a web server from the group Network.") : "There is: " + names + "."));
  return 0;
}

// --- Connections ---

int Network::connect(HostId id, Address to, int port, Time now) {
  Host *h = host(id);
  if (!h) return -1;
  if (!h->service && h->ends.size() >= kSockets) {
    note(id, "More than " + std::to_string(kSockets) + " connections are open. Close each one with stop() when it is done.");
    return -1;
  }
  const HostId target = hostAt(id, to);
  const int socket = h->nextSocket++;
  const Time at = target != 0 ? now + delay(id, target, 0) : now + kNoAnswer;
  h->ends[socket] = {.state = State::Connecting, .host = target, .last = at};
  if (target != 0) post(*h, id, at, {.kind = Event::Kind::Connect, .to = target, .fromSocket = socket, .number = static_cast<unsigned>(port)});
  else post(*h, id, at, {.kind = Event::Kind::Refuse, .to = id, .toSocket = socket});
  if (target == 0) note(id, "Nobody has the address " + shown(to) + " in this network.");
  return socket;
}

void Network::listen(HostId id, int port, Time) {
  if (Host *h = host(id)) h->ports.try_emplace(port);
}
void Network::unlisten(HostId id, int port, Time now) {
  Host *h = host(id);
  if (!h) return;
  const auto it = h->ports.find(port);
  if (it == h->ports.end()) return;
  const std::deque<int> waiting = it->second;
  h->ports.erase(it);
  for (const int socket : waiting) close(id, socket, now);
}
int Network::accept(HostId id, int port) {
  Host *h = host(id);
  if (!h) return -1;
  const auto it = h->ports.find(port);
  if (it == h->ports.end()) return -1;
  while (!it->second.empty()) {
    const int socket = it->second.front();
    it->second.pop_front();
    if (h->ends.contains(socket)) return socket;
  }
  return -1;
}
State Network::state(HostId id, int socket) const {
  const End *e = end(id, socket);
  return e ? e->state : State::Closed;
}
std::size_t Network::space(HostId id, int socket) const {
  const End *e = end(id, socket);
  return e && e->state == State::Open ? kWindow - std::min(kWindow, e->waiting) : 0;
}
std::size_t Network::send(HostId id, int socket, std::string_view bytes, Time now) {
  End *e = end(id, socket);
  if (!e || e->state != State::Open) return 0;
  Host &h = *host(id);
  if (!h.service) bytes = bytes.substr(0, space(id, socket)); // a server has more memory
  if (bytes.empty()) return 0;
  e->waiting += bytes.size();
  e->last = std::max(e->last, now + delay(id, e->host, bytes.size()));
  post(h, id, e->last, {.kind = Event::Kind::Data, .to = e->host, .fromSocket = socket, .bytes = std::string(bytes)});
  return bytes.size();
}
std::size_t Network::available(HostId id, int socket) const {
  const End *e = end(id, socket);
  return e ? e->inbox.size() : 0;
}
std::string Network::read(HostId id, int socket, std::size_t most, bool keep, Time now) {
  End *e = end(id, socket);
  if (!e) return {};
  std::string bytes = e->inbox.substr(0, most);
  if (keep || bytes.empty()) return bytes;
  e->inbox.erase(0, bytes.size());
  e->taken += bytes.size();
  if (e->state == State::Closed) {
    if (e->inbox.empty()) host(id)->ends.erase(socket);
  } else if (e->inbox.empty() || e->taken >= 536) {
    post(*host(id), id, now + kLeast, {.kind = Event::Kind::Read, .to = e->host, .fromSocket = socket, .number = static_cast<unsigned>(std::exchange(e->taken, 0))});
  }
  return bytes;
}
void Network::close(HostId id, int socket, Time now) {
  End *e = end(id, socket);
  if (!e) return;
  if (e->state != State::Closed && e->host != 0) post(*host(id), id, std::max(e->last, now + kLeast), {.kind = Event::Kind::Close, .to = e->host, .fromSocket = socket});
  host(id)->ends.erase(socket);
}
void Network::dropAll(HostId id, Host &h, Time now) {
  while (!h.ends.empty()) close(id, h.ends.begin()->first, now);
  for (auto &[port, waiting] : h.ports) waiting.clear();
}
HostId Network::peerHost(HostId id, int socket) const {
  const End *e = end(id, socket);
  return e ? e->host : 0;
}
Address Network::peer(HostId id, int socket) const {
  const HostId other = peerHost(id, socket);
  if (other == 0) return 0;
  const Host *h = host(id);
  return h && h->at == other ? ownAddress(other) : address(other) != 0 ? address(other) : ownAddress(other);
}

// --- ESP-NOW ---

void Network::hear(HostId id, bool on) {
  if (Host *h = host(id)) h->hears = on;
}
bool Network::shout(HostId id, Mac to, std::string bytes, Time now) {
  Host *h = host(id);
  if (!h || h->flying >= kMaxFlying) return false;
  ++h->flying;
  const Time at = now + kLeast + static_cast<Time>(bytes.size()) * 8000; // one million bits in a second
  bool found = false;
  for (const auto &[other, o] : hosts_) {
    if (other == id || o.service || (to != kEveryone && macOf(other) != to)) continue;
    found = true;
    post(*h, id, at, {.kind = Event::Kind::Frame, .to = other, .bytes = bytes, .mac = to});
  }
  if (to == kEveryone || !found) {
    log(id, 0, "ESP-NOW, " + std::to_string(bytes.size()) + " bytes" + (to == kEveryone ? " to all" : ""), to == kEveryone);
    post(*h, id, at + kLeast, {.kind = Event::Kind::Delivered, .to = id, .mac = to, .good = to == kEveryone});
    if (to != kEveryone) note(id, "No board has the address that esp_now_send() names. Print WiFi.macAddress() on the other board to see it.");
  }
  return true;
}
std::optional<Frame> Network::frame(HostId id) {
  Host *h = host(id);
  if (!h || h->frames.empty()) return std::nullopt;
  Frame first = std::move(h->frames.front());
  h->frames.pop_front();
  return first;
}
bool Network::frameWaits(HostId id) const {
  const Host *h = host(id);
  return h && !h->frames.empty();
}
std::optional<std::pair<Mac, bool>> Network::delivered(HostId id) {
  Host *h = host(id);
  if (!h || h->results.empty()) return std::nullopt;
  const auto first = h->results.front();
  h->results.pop_front();
  return first;
}

// --- Time server ---

void Network::askTime(HostId id, Time now) {
  Host *h = host(id);
  if (!h || h->knowsTime) return;
  h->wantsTime = true;
  if (h->link == Link::Joined) post(*h, id, now + 60 * kMillisecond, {.kind = Event::Kind::Clock, .to = id});
}
bool Network::knowsTime(HostId id) const {
  const Host *h = host(id);
  return h && h->knowsTime;
}

// --- For the user ---

std::string Network::nameOf(HostId id) const {
  const Host *h = host(id);
  return h ? h->name : id == 0 ? "Dashboard" : "?";
}
void Network::note(HostId id, std::string text) {
  if (Host *h = host(id); h && !h->service && h->told.insert(text).second) h->notes.push_back(std::move(text)), hasNotes_ = true;
}
std::vector<std::string> Network::takeNotes(HostId id) {
  Host *h = host(id);
  std::vector<std::string> all = h ? std::exchange(h->notes, {}) : std::vector<std::string>();
  hasNotes_ = std::any_of(hosts_.begin(), hosts_.end(), [](const auto &o) { return !o.second.notes.empty(); });
  return all;
}
void Network::log(HostId from, HostId to, std::string text, bool good) {
  log_.push_back({now_, nameOf(from), to == 0 ? "" : nameOf(to), std::move(text), good});
  ++logged_;
  if (log_.size() > kLog) log_.pop_front();
}

} // namespace net
