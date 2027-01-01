// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/mqtt.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace net {
namespace {

constexpr std::size_t kLongest = 256 * 1024; // of a packet

// Reads the parts of a packet. After its end everything is empty and `good` is false.
struct Reader {
  std::string_view rest;
  bool good = true;
  unsigned byte() {
    if (rest.empty()) return good = false, 0;
    const auto b = static_cast<unsigned char>(rest.front());
    rest.remove_prefix(1);
    return b;
  }
  unsigned word() {
    const unsigned high = byte();
    return high << 8 | byte();
  }
  std::string text() {
    const std::size_t size = word();
    if (size > rest.size()) return good = false, std::string();
    const std::string s(rest.substr(0, size));
    rest.remove_prefix(size);
    return s;
  }
};

std::string word(std::size_t v) { return {static_cast<char>(v >> 8 & 255), static_cast<char>(v & 255)}; }
std::string text(std::string_view s) { return word(s.size()) + std::string(s); }
std::string packet(int head, const std::string &body) {
  std::string all(1, static_cast<char>(head));
  std::size_t size = body.size();
  do {
    all += static_cast<char>(size % 128 | (size >= 128 ? 128 : 0));
    size /= 128;
  } while (size > 0);
  return all + body;
}

std::string forLog(std::string_view s) {
  std::string shown;
  for (const char c : s.substr(0, 80)) shown += static_cast<unsigned char>(c) < ' ' ? '.' : c;
  return "\"" + shown + (s.size() > 80 ? "...\"" : "\"");
}

} // namespace

bool matches(std::string_view filter, std::string_view topic) {
  if (topic.starts_with('$') && !filter.starts_with('$')) return false;
  for (;;) {
    if (filter == "#") return true;
    const std::size_t f = filter.find('/'), t = topic.find('/');
    const std::string_view part = filter.substr(0, f);
    if (part != "+" && part != topic.substr(0, t)) return false;
    if (t == std::string_view::npos) return f == std::string_view::npos || filter.substr(f + 1) == "#";
    if (f == std::string_view::npos) return false;
    filter.remove_prefix(f + 1);
    topic.remove_prefix(t + 1);
  }
}

void Broker::start(Network &, HostId self) { self_ = self; }
void Broker::stop() {
  clients_.clear();
  retained_.clear();
  waiting_.clear();
  looksAt_ = kNever;
}
void Broker::opened(Network &, int socket) { clients_[socket]; }

void Broker::received(Network &n, int socket, std::string_view bytes) {
  const auto it = clients_.find(socket);
  if (it == clients_.end()) return;
  it->second.buffer += bytes;
  it->second.heard = n.now();
  for (;;) {
    const auto client = clients_.find(socket);
    if (client == clients_.end()) return;
    std::string &buffer = client->second.buffer;
    if (!client->second.connected && !buffer.empty() && buffer[0] != 0x10) return end(n, socket, false); // not MQTT
    std::size_t size = 0, at = 1;
    for (int shift = 0;; shift += 7, ++at) {
      if (at >= buffer.size() && at <= 4) return; // more has to come
      if (at > 4) return end(n, socket, true);
      size |= static_cast<std::size_t>(buffer[at] & 127) << shift;
      if (!(buffer[at] & 128)) break;
    }
    ++at;
    if (size > kLongest) return end(n, socket, true);
    if (buffer.size() < at + size) return;
    const auto head = static_cast<unsigned char>(buffer[0]);
    const std::string body = buffer.substr(at, size);
    buffer.erase(0, at + size);
    if (!packet(n, socket, head, body)) return end(n, socket, head >> 4 != 14);
  }
}

bool Broker::connect(Network &n, int socket, std::string_view body) {
  Client &c = clients_.at(socket);
  const HostId from = n.peerHost(self_, socket);
  Reader r{body};
  const std::string protocol = r.text();
  const unsigned level = r.byte(), flags = r.byte(), seconds = r.word();
  std::string id = r.text();
  if (flags & 4) {
    c.hasWill = true;
    c.willStays = (flags & 32) != 0;
    c.willTopic = r.text();
    c.will = r.text();
  }
  const std::string user = flags & 128 ? r.text() : "", password = flags & 64 ? r.text() : "";
  const auto refuse = [&](char why) {
    c.hasWill = false;
    n.send(self_, socket, std::string{0x20, 2, 0, why}, n.now());
    return false;
  };
  if (!r.good || (protocol != "MQTT" && protocol != "MQIsdp")) return c.hasWill = false;
  if (level != 4 && level != 3) return refuse(1);
  if (!user_.empty() && (user != user_ || password != password_)) {
    n.note(from, "The MQTT broker refused the connection: user or password are wrong. Double-click the broker to see them.");
    n.log(from, self_, "CONNECT " + forLog(id), false);
    return refuse(5);
  }
  if (id.empty()) id = "client-" + std::to_string(socket);
  for (auto it = clients_.begin(); it != clients_.end(); ++it) {
    if (it->first == socket || !it->second.connected || it->second.id != id) continue;
    n.note(n.peerHost(self_, it->first), "The MQTT broker ended this connection, because another client came with the same id " + forLog(id) + ". Each board needs an id of its own in connect().");
    end(n, it->first, true);
    break;
  }
  c.id = id;
  c.connected = true;
  c.patience = static_cast<Time>(seconds) * kSecond * 3 / 2;
  if (c.patience > 0) look(n, n.now() + c.patience);
  n.log(from, self_, "CONNECT " + forLog(id));
  n.send(self_, socket, std::string{0x20, 2, 0, 0}, n.now());
  return true;
}

bool Broker::packet(Network &n, int socket, unsigned char head, std::string_view body) {
  Client &c = clients_.at(socket);
  if (c.connected == (head >> 4 == 1)) return false; // CONNECT comes first, and once
  const HostId from = n.peerHost(self_, socket);
  const auto answer = [&](int kind, const std::string &what) { n.send(self_, socket, net::packet(kind, what), n.now()); };
  Reader r{body};
  switch (head >> 4) {
  case 1: return connect(n, socket, body);
  case 3: { // PUBLISH
    const int qos = head >> 1 & 3;
    const std::string topic = r.text();
    const unsigned number = qos > 0 ? r.word() : 0;
    if (!r.good || topic.empty() || qos == 3 || topic.find_first_of("+#") != std::string::npos) return false;
    const std::string message(r.rest);
    if (qos > 0) answer(qos == 1 ? 0x40 : 0x50, word(number));
    spread(n, from, topic, message, head & 1);
    return true;
  }
  case 4: case 5: case 7: return true; // nothing gets lost on the way
  case 6: // PUBREL
    answer(0x70, word(r.word()));
    return r.good;
  case 8: { // SUBSCRIBE
    const unsigned number = r.word();
    std::string codes;
    std::vector<std::pair<std::string, int>> fresh;
    while (r.good && !r.rest.empty()) {
      const std::string filter = r.text();
      const int qos = static_cast<int>(std::min(r.byte(), 1u));
      if (!r.good || filter.empty()) return false;
      codes += static_cast<char>(qos);
      fresh.emplace_back(filter, qos);
      n.log(from, self_, "SUBSCRIBE " + filter);
    }
    if (!r.good || fresh.empty()) return false;
    answer(0x90, word(number) + codes);
    for (const auto &[filter, qos] : fresh) {
      c.filters[filter] = qos;
      for (const auto &[topic, message] : retained_)
        if (matches(filter, topic)) send(n, socket, topic, message, 0, true);
    }
    return true;
  }
  case 10: { // UNSUBSCRIBE
    const unsigned number = r.word();
    while (r.good && !r.rest.empty()) c.filters.erase(r.text());
    if (r.good) answer(0xB0, word(number));
    return r.good;
  }
  case 12: answer(0xD0, ""); return true; // PINGREQ
  default: return false; // also DISCONNECT
  }
}

void Broker::send(Network &n, int socket, const std::string &topic, const std::string &message, int qos, bool retained) {
  if (n.space(self_, socket) == 0) {
    n.note(n.peerHost(self_, socket), "MQTT messages were lost, because the program did not take them. Call loop() of the client again and again, and avoid long delays.");
    return;
  }
  std::string body = text(topic);
  if (qos > 0) {
    if (++number_ == 0) ++number_;
    body += word(number_);
  }
  n.send(self_, socket, net::packet(0x30 | qos << 1 | (retained ? 1 : 0), body + message), n.now());
}

void Broker::spread(Network &n, HostId from, const std::string &topic, const std::string &message, bool retain) {
  n.log(from, self_, "PUBLISH " + topic + " " + forLog(message) + (retain ? ", retained" : ""));
  if (retain && message.empty()) retained_.erase(topic);
  else if (retain && (retained_.size() < 10'000 || retained_.contains(topic))) retained_[topic] = message;
  for (const auto &[socket, c] : clients_) {
    int qos = -1;
    for (const auto &[filter, its] : c.filters)
      if (matches(filter, topic)) qos = std::max(qos, its);
    if (qos >= 0) send(n, socket, topic, message, qos, false);
  }
  if (listener_) listener_(topic, message, n.now());
}

void Broker::publish(Network &n, std::string topic, std::string message, bool retain, Time now) {
  waiting_.push_back({std::move(topic), std::move(message), retain});
  n.wake(self_, now + kLeast);
}

void Broker::end(Network &n, int socket, bool withWill) {
  const auto it = clients_.find(socket);
  if (it == clients_.end()) return;
  const Client c = std::move(it->second);
  const HostId from = n.peerHost(self_, socket);
  clients_.erase(it);
  n.close(self_, socket, n.now());
  if (withWill && c.connected && c.hasWill) spread(n, from, c.willTopic, c.will, c.willStays);
}

void Broker::closed(Network &n, int socket) { end(n, socket, true); }

void Broker::look(Network &n, Time at) {
  if (at >= looksAt_) return;
  looksAt_ = at;
  n.wake(self_, at);
}

void Broker::woke(Network &n) {
  while (!waiting_.empty()) {
    const Waiting w = std::move(waiting_.front());
    waiting_.pop_front();
    spread(n, 0, w.topic, w.message, w.retain);
  }
  if (n.now() < looksAt_) return;
  looksAt_ = kNever;
  std::vector<int> late;
  for (const auto &[socket, c] : clients_) {
    if (!c.connected || c.patience == 0) continue;
    if (n.now() >= c.heard + c.patience) late.push_back(socket);
    else look(n, c.heard + c.patience);
  }
  for (const int socket : late) {
    n.note(n.peerHost(self_, socket), "The MQTT broker heard nothing for too long and ended the connection. Call loop() of the client again and again, and avoid long delays.");
    end(n, socket, true);
  }
}

// --- Dashboard ---

std::optional<double> numberIn(std::string_view text) {
  while (!text.empty() && static_cast<unsigned char>(text.front()) <= ' ') text.remove_prefix(1);
  while (!text.empty() && static_cast<unsigned char>(text.back()) <= ' ') text.remove_suffix(1);
  std::string low;
  for (const char c : text) low += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
  if (low == "on" || low == "true") return 1;
  if (low == "off" || low == "false") return 0;
  double value = 0;
  const auto [end, error] = std::from_chars(low.data(), low.data() + low.size(), value);
  if (low.empty() || error != std::errc() || end != low.data() + low.size() || !std::isfinite(value)) return std::nullopt;
  return value;
}

void show(Widget &w, const std::string &message, Time at) {
  w.text = message;
  w.at = at;
  w.value = numberIn(message);
  if (!w.value) return;
  if (w.history.size() >= kHistory) w.history.erase(w.history.begin());
  w.history.emplace_back(at, *w.value);
}

} // namespace net
