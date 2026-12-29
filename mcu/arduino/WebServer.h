// SPDX-License-Identifier: GPL-3.0-or-later
// A web server on a board. Its pages open in the browser of the Network window, and
// other boards can ask it with HTTPClient.
#include <WiFi.h>
#include <functional>
#include <vector>

typedef int HTTPMethod;
#define HTTP_ANY 0
#define HTTP_GET 1
#define HTTP_HEAD 2
#define HTTP_POST 3
#define HTTP_PUT 4
#define HTTP_PATCH 5
#define HTTP_DELETE 6
#define HTTP_OPTIONS 7
#define CONTENT_LENGTH_UNKNOWN 0xFFFFFFFF
#define CONTENT_LENGTH_NOT_SET 0xFFFFFFFE

typedef std::function<void()> __WebHandler;

struct __WebPage {
  String path;
  int method;
  __WebHandler handler;
};
struct __WebPair {
  String name, value;
};

class WebServer {
public:
  WebServer(int port = 80) : server_(port) { }
  WebServer(IPAddress address, int port = 80) : server_(port) { }
  void begin() {
    if (WiFi.status() != WL_CONNECTED && WiFi.softAPIP().__all() == 0) __remark("server.begin() was called before the board was in a network. Nobody can reach the server until then.");
    server_.begin();
  }
  void begin(uint16_t port) { server_.begin(port); }
  void stop() { server_.stop(); }
  void close() { server_.stop(); }

  void on(const String &path, __WebHandler handler) { on(path, HTTP_ANY, handler); }
  void on(const String &path, int method, __WebHandler handler) {
    __WebPage page;
    page.path = path;
    page.method = method;
    page.handler = handler;
    pages_.push_back(page);
  }
  void onNotFound(__WebHandler handler) {
    notFound_ = handler;
    hasNotFound_ = true;
  }
  void enableCORS(bool on = true) { }
  void enableDelay(bool on) { }
  void collectHeaders(const char *names[], size_t count) { }

  void handleClient() {
    client_ = server_.accept();
    if (!client_) {
      delay(1); // as the real one does, so that others get their turn
      return;
    }
    if (read_()) {
      answered_ = false;
      extra_ = "";
      length_ = CONTENT_LENGTH_NOT_SET;
      bool found = false;
      for (size_t i = 0; i < pages_.size() && !found; i++) {
        if (pages_[i].path != uri_ || (pages_[i].method != HTTP_ANY && pages_[i].method != method_)) continue;
        found = true;
        __WebHandler handler = pages_[i].handler;
        handler();
      }
      if (!found && hasNotFound_) notFound_();
      else if (!found) send(404, "text/plain", "Not found: " + uri_);
      if (!answered_) __remark("The function for the page " + uri_ + " ended without server.send().");
    }
    client_.stop();
  }

  String uri() { return uri_; }
  int method() { return method_; }
  WiFiClient &client() { return client_; }
  int args() { return args_.size(); }
  String arg(const String &name) {
    for (size_t i = 0; i < args_.size(); i++)
      if (args_[i].name == name) return args_[i].value;
    return String();
  }
  String arg(int number) { return number >= 0 && number < (int)args_.size() ? args_[number].value : String(); }
  String argName(int number) { return number >= 0 && number < (int)args_.size() ? args_[number].name : String(); }
  bool hasArg(const String &name) {
    for (size_t i = 0; i < args_.size(); i++)
      if (args_[i].name == name) return true;
    return false;
  }
  String header(const String &name) {
    for (size_t i = 0; i < headers_.size(); i++)
      if (headers_[i].name.equalsIgnoreCase(name)) return headers_[i].value;
    return String();
  }
  bool hasHeader(const String &name) { return header(name).length() > 0; }
  String hostHeader() { return header("Host"); }

  void sendHeader(const String &name, const String &value, bool first = false) { extra_ += name + ": " + value + "\r\n"; }
  void setContentLength(size_t length) { length_ = length; }
  void send(int code) { send(code, "text/plain", ""); }
  void send(int code, const char *type, const String &content) {
    if (answered_) {
      __remark("server.send() was called twice for the page " + uri_ + ". Only the first one counts.");
      return;
    }
    answered_ = true;
    String head = "HTTP/1.1 " + String(code) + " " + reason_(code) + "\r\nContent-Type: " + (type != nullptr && type[0] != 0 ? type : "text/html") + "\r\n";
    if (length_ == CONTENT_LENGTH_NOT_SET) head += "Content-Length: " + String(content.length()) + "\r\n";
    else if (length_ != CONTENT_LENGTH_UNKNOWN) head += "Content-Length: " + String((unsigned int)length_) + "\r\n";
    client_.print(head + extra_ + "Connection: close\r\n\r\n");
    if (method_ != HTTP_HEAD) client_.print(content);
  }
  void send(int code, const String &type, const String &content) { send(code, type.c_str(), content); }
  void send_P(int code, const char *type, const char *content) { send(code, type, String(content)); }
  void sendContent(const String &content) { client_.print(content); }
  void sendContent_P(const char *content) { client_.print(content); }
  bool authenticate(const char *user, const char *password) {
    __remark("The browser of the simulator cannot log in, so server.authenticate() lets everybody in.");
    return true;
  }
  void requestAuthentication() { send(401); }

  static String urlDecode(const String &text) {
    String plain;
    for (unsigned int i = 0; i < text.length(); i++) {
      char c = text.charAt(i);
      if (c == '+') c = ' ';
      else if (c == '%' && i + 2 < text.length()) {
        c = (char)strtol(text.substring(i + 1, i + 3).c_str(), nullptr, 16);
        i += 2;
      }
      plain += c;
    }
    return plain;
  }

private:
  WiFiServer server_;
  WiFiClient client_;
  std::vector<__WebPage> pages_;
  std::vector<__WebPair> args_, headers_;
  __WebHandler notFound_;
  bool hasNotFound_ = false, answered_ = false;
  String uri_, extra_;
  int method_ = HTTP_GET;
  size_t length_ = CONTENT_LENGTH_NOT_SET;

  static const char *reason_(int code) {
    switch (code) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 303: return "See Other";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 500: return "Internal Server Error";
    }
    return "Other";
  }
  void takeArgs_(const String &text) {
    int at = 0, size = text.length();
    while (at < size) {
      int end = text.indexOf('&', at);
      if (end < 0) end = size;
      String part = text.substring(at, end);
      int equals = part.indexOf('=');
      __WebPair pair;
      pair.name = urlDecode(equals < 0 ? part : part.substring(0, equals));
      if (equals >= 0) pair.value = urlDecode(part.substring(equals + 1));
      if (part.length() > 0) args_.push_back(pair);
      at = end + 1;
    }
  }
  // False if it is no request, or does not come in time.
  bool read_() {
    String first = client_.readStringUntil('\n');
    int a = first.indexOf(' '), b = first.indexOf(' ', a + 1);
    if (a <= 0 || b < 0) return false;
    String how = first.substring(0, a), path = first.substring(a + 1, b);
    method_ = how == "GET" ? HTTP_GET : how == "POST" ? HTTP_POST : how == "PUT" ? HTTP_PUT : how == "DELETE" ? HTTP_DELETE : how == "HEAD" ? HTTP_HEAD : how == "PATCH" ? HTTP_PATCH : how == "OPTIONS" ? HTTP_OPTIONS : HTTP_ANY;
    args_.clear();
    headers_.clear();
    int question = path.indexOf('?');
    uri_ = urlDecode(question < 0 ? path : path.substring(0, question));
    if (question >= 0) takeArgs_(path.substring(question + 1));
    while (client_.__wait()) {
      String line = client_.readStringUntil('\n');
      line.trim();
      if (line.length() == 0) break;
      int colon = line.indexOf(':');
      if (colon < 0) continue;
      __WebPair pair;
      pair.name = line.substring(0, colon);
      pair.value = line.substring(colon + 1);
      pair.value.trim();
      headers_.push_back(pair);
    }
    int size = header("Content-Length").toInt();
    if (size <= 0) return true;
    String body;
    while ((int)body.length() < size && client_.__wait()) body += (char)client_.read();
    if (header("Content-Type").startsWith("application/x-www-form-urlencoded")) takeArgs_(body);
    __WebPair plain;
    plain.name = "plain";
    plain.value = body;
    args_.push_back(plain);
    return true;
  }
};
