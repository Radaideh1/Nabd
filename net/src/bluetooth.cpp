// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/bluetooth.h"

namespace net {

Bluetooth::Value *Bluetooth::value(Id id, int index) {
  const auto it = servers_.find(id);
  return it == servers_.end() || index < 0 || static_cast<std::size_t>(index) >= it->second.values.size() ? nullptr : &it->second.values[static_cast<std::size_t>(index)];
}
int Bluetooth::add(Id id, std::string service, std::string uuid) {
  Server &s = servers_[id];
  if (s.values.size() >= kValues) return -1;
  s.values.push_back({std::move(service), std::move(uuid)});
  return static_cast<int>(s.values.size()) - 1;
}
void Bluetooth::setProperties(Id id, int index, int properties) {
  if (Value *v = value(id, index)) v->properties = properties;
}
void Bluetooth::advertise(Id id, bool on) { servers_[id].advertising = on; }
void Bluetooth::set(Id id, int index, std::string bytes) {
  if (Value *v = value(id, index)) v->bytes = bytes.substr(0, kBytes);
}
void Bluetooth::notify(Id id, int index, Time now) {
  if (const Value *v = value(id, index); v && peer(id) != 0) tell(peer(id), Event::Kind::Notified, now, index, v->bytes);
}
std::vector<Bluetooth::Id> Bluetooth::advertising() const {
  std::vector<Id> all;
  for (const auto &[id, s] : servers_)
    if (s.advertising && peer(id) == 0) all.push_back(id); // a connected one is silent
  return all;
}
const Bluetooth::Server *Bluetooth::server(Id id) const {
  const auto it = servers_.find(id);
  return it == servers_.end() ? nullptr : &it->second;
}
Bluetooth::Id Bluetooth::peer(Id one) const {
  const auto it = links_.find(one);
  return it == links_.end() ? 0 : it->second;
}
bool Bluetooth::connect(Id central, Id peripheral, Time now) {
  const Server *s = server(peripheral);
  if (central == peripheral || !s || !s->advertising || peer(peripheral) != 0 || peer(central) != 0) return false;
  links_[central] = peripheral;
  links_[peripheral] = central;
  tell(peripheral, Event::Kind::Connected, now);
  return true;
}
void Bluetooth::disconnect(Id one, Time now) {
  const Id other = peer(one);
  if (other == 0) return;
  links_.erase(one);
  links_.erase(other);
  tell(other, Event::Kind::Disconnected, now);
  tell(one, Event::Kind::Disconnected, now);
}
bool Bluetooth::write(Id central, int index, std::string bytes, Time now) {
  const Id to = peer(central);
  Value *v = value(to, index);
  if (!v || (v->properties & (kWrite | kWriteQuick)) == 0) return false;
  v->bytes = bytes.substr(0, kBytes);
  tell(to, Event::Kind::Written, now, index, v->bytes);
  return true;
}
void Bluetooth::tell(Id to, Event::Kind kind, Time now, int index, std::string bytes) {
  if (to == kPhone) return; // it looks at the values itself
  std::deque<Event> &queue = events_[to];
  if (queue.size() >= kWaiting) queue.pop_front();
  queue.push_back({kind, index, std::move(bytes), now + kInterval});
}
Bluetooth::Event Bluetooth::take(Id one, Time now) {
  const auto it = events_.find(one);
  if (it == events_.end() || it->second.empty() || it->second.front().at > now) return {};
  Event first = std::move(it->second.front());
  it->second.pop_front();
  return first;
}
void Bluetooth::reset(Id id, Time now) {
  disconnect(id, now);
  servers_.erase(id);
  events_.erase(id);
}

} // namespace net
