// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/web.h"

#include <algorithm>
#include <charconv>

namespace net {
namespace {

constexpr std::size_t kLongestHead = 64 * 1024, kLongestBody = 1024 * 1024;

std::string lowered(std::string_view text) {
  std::string low;
  for (const char c : text) low += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
  return low;
}
std::string_view trimmed(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}
std::string field(const Http &h, const char *name) {
  const auto it = h.fields.find(name);
  return it == h.fields.end() ? std::string() : it->second;
}
const char *kindOf(std::string_view body) {
  const std::size_t first = body.find_first_not_of(" \t\r\n");
  const char c = first == std::string_view::npos ? ' ' : body[first];
  return c == '{' || c == '[' ? "application/json" : c == '<' ? "text/html; charset=utf-8" : "text/plain; charset=utf-8";
}

} // namespace

Read take(std::string &buffer, bool isAnswer, bool atEnd, Http &into) {
  // The lines should end with \r\n, but as real browsers do, \n alone is taken too.
  std::size_t head = buffer.find('\n'), start = head;
  while (head != std::string::npos) {
    const std::size_t next = head + 1;
    if (buffer.compare(next, 1, "\n") == 0) start = next + 1;
    else if (buffer.compare(next, 2, "\r\n") == 0) start = next + 2;
    else {
      head = buffer.find('\n', next);
      continue;
    }
    break;
  }
  if (head == std::string::npos) return buffer.size() > kLongestHead || atEnd ? Read::Broken : Read::More;
  Http h;
  std::string_view rest(buffer.data(), head);
  const auto line = [&rest] {
    const std::size_t end = std::min(rest.find('\n'), rest.size());
    std::string_view one = rest.substr(0, end);
    if (one.ends_with('\r')) one.remove_suffix(1);
    rest.remove_prefix(std::min(end + 1, rest.size()));
    return one;
  };
  const std::string_view first = line();
  const std::size_t a = first.find(' '), b = a == std::string_view::npos ? a : first.find(' ', a + 1);
  if (a == std::string_view::npos || (b == std::string_view::npos && !isAnswer)) return Read::Broken;
  h.first[0] = first.substr(0, a);
  h.first[1] = first.substr(a + 1, b == std::string_view::npos ? b : b - a - 1);
  if (b != std::string_view::npos) h.first[2] = first.substr(b + 1);
  if (!(isAnswer ? h.first[0] : h.first[2]).starts_with("HTTP/")) return Read::Broken;
  while (!rest.empty()) {
    const std::string_view one = line();
    const std::size_t colon = one.find(':');
    if (colon != std::string_view::npos) h.fields[lowered(one.substr(0, colon))] = trimmed(one.substr(colon + 1));
  }
  const std::size_t there = buffer.size() - start;
  std::size_t size = 0;
  if (const std::string length = field(h, "content-length"); !length.empty()) {
    const auto [end, error] = std::from_chars(length.data(), length.data() + length.size(), size);
    if (error != std::errc() || end != length.data() + length.size() || size > kLongestBody) return Read::Broken;
    if (there < size) return atEnd ? Read::Broken : Read::More;
  } else if (isAnswer && h.first[1] != "204" && h.first[1] != "304") {
    if (there > kLongestBody) return Read::Broken;
    if (!atEnd) return Read::More;
    size = there;
  }
  h.body = buffer.substr(start, size);
  buffer.erase(0, start + size);
  into = std::move(h);
  return Read::Done;
}

// --- Server ---

void WebServer::start(Network &, HostId self) {
  self_ = self;
  posted_.clear();
  buffers_.clear();
}
void WebServer::opened(Network &, int socket) { buffers_[socket]; }
void WebServer::closed(Network &, int socket) { buffers_.erase(socket); }

void WebServer::received(Network &n, int socket, std::string_view bytes) {
  const auto it = buffers_.find(socket);
  if (it == buffers_.end()) return;
  it->second += bytes;
  const auto answer = [&](const char *status, std::string_view body, bool withBody = true) {
    n.send(self_, socket, "HTTP/1.1 " + std::string(status) + "\r\nContent-Type: " + kindOf(body) + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + std::string(withBody ? body : ""), n.now());
  };
  for (Http request;;) {
    const Read read = it->second.empty() ? Read::More : take(it->second, false, false, request);
    if (read == Read::More) return;
    if (read == Read::Broken) {
      answer("400 Bad Request", "This is not a request of HTTP.");
      buffers_.erase(it);
      return n.close(self_, socket, n.now());
    }
    const std::string &how = request.first[0], path = request.first[1].substr(0, request.first[1].find('?'));
    bool good = true;
    if (how == "GET" || how == "HEAD") {
      const auto posted = posted_.find(path), page = pages_.find(path);
      good = posted != posted_.end() || page != pages_.end();
      if (good) answer("200 OK", posted != posted_.end() ? posted->second : page->second, how == "GET");
      else answer("404 Not Found", "There is no page " + path + " here.", how == "GET");
    } else if (how == "POST" || how == "PUT" || how == "PATCH") {
      good = posted_.contains(path) || posted_.size() < 1000;
      if (good) posted_[path] = request.body;
      answer(good ? "200 OK" : "507 Insufficient Storage", good ? "OK" : "Full");
    } else if (how == "DELETE") {
      posted_.erase(path);
      answer("200 OK", "OK");
    } else {
      good = false;
      answer("405 Method Not Allowed", "GET, POST, PUT and DELETE are known here.");
    }
    n.log(n.peerHost(self_, socket), self_, how + " " + request.first[1] + (request.body.empty() ? "" : "  " + request.body.substr(0, std::min<std::size_t>(request.body.find_first_of("\r\n"), 80))), good);
    const std::string wish = lowered(field(request, "connection"));
    if (wish == "close" || (request.first[2] == "HTTP/1.0" && wish != "keep-alive")) {
      buffers_.erase(it);
      return n.close(self_, socket, n.now());
    }
  }
}

// --- Browser ---

void Browser::start(Network &, HostId self) { self_ = self; }
void Browser::stop() {
  socket_ = -1;
  if (page_.is == Is::Loading) fail("The simulation began anew.");
}

void Browser::fail(std::string error) {
  page_.is = Is::Failed;
  page_.error = std::move(error);
  page_.body.clear();
  page_.status = 0;
}

void Browser::open(Network &n, std::string address, Time now, std::optional<std::string> form) {
  redirects_ = 0;
  form_ = std::move(form);
  address = std::string(trimmed(address));
  if (address.starts_with("http://")) address.erase(0, 7);
  else if (address.starts_with("https://")) address.erase(0, 8);
  const std::size_t slash = std::min(address.find('/'), address.size());
  host_ = address.substr(0, slash);
  path_ = slash < address.size() ? address.substr(slash) : "/";
  path_ = path_.substr(0, path_.find('#'));
  request(n, now);
}

void Browser::request(Network &n, Time now) {
  if (socket_ >= 0) n.close(self_, socket_, now);
  socket_ = -1;
  buffer_.clear();
  page_ = {.is = Is::Loading, .address = "http://" + host_ + path_};
  std::string name = host_;
  int port = 80;
  if (const std::size_t colon = name.find(':'); colon != std::string::npos) {
    const std::string number = name.substr(colon + 1);
    if (std::from_chars(number.data(), number.data() + number.size(), port).ec != std::errc() || port < 1 || port > 65535) return fail("The port is a number from 1 to 65535.");
    name.erase(colon);
  }
  const Address address = n.find(self_, name);
  if (address == 0) return fail("There is no computer with the name " + name + " in this circuit. A board prints its address with Serial.println(WiFi.localIP()).");
  socket_ = n.connect(self_, address, port, now);
  patience_ = now + 8 * kSecond;
  n.wake(self_, patience_);
}

void Browser::opened(Network &n, int socket) {
  if (socket != socket_) return;
  std::string text = (form_ ? "POST " : "GET ") + path_ + " HTTP/1.1\r\nHost: " + host_ + "\r\nUser-Agent: NabdCircuit\r\nAccept: text/html\r\nConnection: close\r\n";
  if (form_) text += "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: " + std::to_string(form_->size()) + "\r\n";
  n.log(self_, n.peerHost(self_, socket), (form_ ? "POST " : "GET ") + path_ + (form_ && !form_->empty() ? "  " + *form_ : ""));
  n.send(self_, socket, text + "\r\n" + form_.value_or(""), n.now());
}

void Browser::received(Network &n, int socket, std::string_view bytes) {
  if (socket != socket_) return;
  buffer_ += bytes;
  Http answer;
  const Read read = take(buffer_, true, false, answer);
  if (read == Read::Broken) fail("The answer is not HTTP. It has to begin with HTTP/1.1 200 OK and an empty line before the page.");
  else if (read == Read::Done) finish(n, answer);
}

void Browser::closed(Network &n, int socket) {
  if (socket != socket_) return;
  Http answer;
  if (page_.is == Is::Loading) {
    if (buffer_.empty()) fail("Nothing answers at " + host_ + ". Is there a server in the program of the board, and is it connected?");
    else if (take(buffer_, true, true, answer) == Read::Done) return finish(n, answer);
    else fail("The answer is not complete. It has to begin with HTTP/1.1 200 OK and an empty line before the page.");
  }
  socket_ = -1;
}

void Browser::woke(Network &n) {
  if (page_.is != Is::Loading || n.now() < patience_) return;
  if (socket_ >= 0) n.close(self_, socket_, n.now());
  socket_ = -1;
  fail("No answer from " + host_ + " after 8 seconds. Does the program call server.handleClient() in loop()?");
}

void Browser::finish(Network &n, const Http &answer) {
  if (socket_ >= 0) n.close(self_, socket_, n.now());
  socket_ = -1;
  int status = 0;
  std::from_chars(answer.first[1].data(), answer.first[1].data() + answer.first[1].size(), status);
  const std::string to = field(answer, "location");
  if (status >= 300 && status < 400 && !to.empty()) {
    if (++redirects_ > 5) return fail("The page sends the browser around in circles.");
    form_.reset();
    if (to.starts_with("http://")) {
      const std::size_t slash = std::min(to.find('/', 7), to.size());
      host_ = to.substr(7, slash - 7);
      path_ = slash < to.size() ? to.substr(slash) : "/";
    } else {
      path_ = to.starts_with('/') ? to : "/" + to;
    }
    return request(n, n.now());
  }
  page_.is = Is::Done;
  page_.status = status;
  page_.body = answer.body;
  page_.type = field(answer, "content-type");
  if (page_.type.empty()) page_.type = kindOf(answer.body);
}

} // namespace net
