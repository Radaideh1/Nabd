// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "net/network.h"

namespace net {

// A request or an answer of HTTP/1.1.
struct Http {
  std::string first[3] = {};  // "GET", "/data", "HTTP/1.1" or "HTTP/1.1", "200", "OK"
  std::map<std::string, std::string> fields = {}; // names in small letters
  std::string body = {};
};
// Takes one from the start of the buffer when all of it is there. An answer without a
// length goes on until the end of the connection.
enum class Read : std::uint8_t { Done, More, Broken };
Read take(std::string &buffer, bool isAnswer, bool atEnd, Http &into);

// Gives pages, and keeps what is sent to it with POST or PUT under its path.
class WebServer : public Service {
public:
  static constexpr int kPort = 80;
  using Pages = std::map<std::string, std::string>; // "/data": what is there
  void setPages(Pages pages) { pages_ = std::move(pages); }
  const Pages &posted() const { return posted_; }

  void start(Network &n, HostId self) override;
  void opened(Network &n, int socket) override;
  void received(Network &n, int socket, std::string_view bytes) override;
  void closed(Network &n, int socket) override;

private:
  Pages pages_, posted_;
  std::map<int, std::string> buffers_;
};

// The browser on the computer of the user.
class Browser : public Service {
public:
  enum class Is : std::uint8_t { Empty, Loading, Done, Failed };
  struct Page {
    Is is = Is::Empty;
    std::string address = {}; // with http://
    int status = 0;
    std::string type = {}, body = {};
    std::string error = {};
    bool operator==(const Page &) const = default;
  };
  // With a form: what it sends with POST.
  void open(Network &n, std::string address, Time now, std::optional<std::string> form = {});
  const Page &page() const { return page_; }

  void start(Network &n, HostId self) override;
  void stop() override;
  void opened(Network &n, int socket) override;
  void received(Network &n, int socket, std::string_view bytes) override;
  void closed(Network &n, int socket) override;
  void woke(Network &n) override;

private:
  void fail(std::string error);
  void finish(Network &n, const Http &answer);
  void request(Network &n, Time now);

  Page page_;
  std::optional<std::string> form_;
  std::string host_, path_, buffer_;
  int socket_ = -1, redirects_ = 0;
  Time patience_ = 0; // until then
};

} // namespace net
