// SPDX-License-Identifier: GPL-3.0-or-later
// Asks web servers in the network of the simulator: those of the circuit and of other
// boards. https works too, but nothing is encrypted here.
#include <WiFi.h>
#include <WiFiClientSecure.h>

typedef int t_http_codes;
#define HTTP_CODE_OK 200
#define HTTP_CODE_CREATED 201
#define HTTP_CODE_ACCEPTED 202
#define HTTP_CODE_NO_CONTENT 204
#define HTTP_CODE_MOVED_PERMANENTLY 301
#define HTTP_CODE_FOUND 302
#define HTTP_CODE_NOT_MODIFIED 304
#define HTTP_CODE_BAD_REQUEST 400
#define HTTP_CODE_UNAUTHORIZED 401
#define HTTP_CODE_FORBIDDEN 403
#define HTTP_CODE_NOT_FOUND 404
#define HTTP_CODE_INTERNAL_SERVER_ERROR 500
#define HTTPC_ERROR_CONNECTION_REFUSED (-1)
#define HTTPC_ERROR_SEND_HEADER_FAILED (-2)
#define HTTPC_ERROR_SEND_PAYLOAD_FAILED (-3)
#define HTTPC_ERROR_NOT_CONNECTED (-4)
#define HTTPC_ERROR_CONNECTION_LOST (-5)
#define HTTPC_ERROR_NO_HTTP_SERVER (-7)
#define HTTPC_ERROR_READ_TIMEOUT (-11)
#define HTTPC_DISABLE_FOLLOW_REDIRECTS 0
#define HTTPC_STRICT_FOLLOW_REDIRECTS 1
#define HTTPC_FORCE_FOLLOW_REDIRECTS 2

class HTTPClient {
public:
  bool begin(const String &url) {
    client_ = &own_;
    return use_(url);
  }
  bool begin(const String &url, const char *certificate) { return begin(url); }
  bool begin(WiFiClient &client, const String &url) {
    client_ = &client;
    return use_(url);
  }
  bool begin(const String &host, uint16_t port, const String &path = "/") {
    client_ = &own_;
    return use_("http://" + host + ":" + String(port) + path);
  }
  bool begin(WiFiClient &client, const String &host, uint16_t port, const String &path = "/", bool secure = false) {
    client_ = &client;
    return use_("http://" + host + ":" + String(port) + path);
  }
  void end() {
    if (client_ != nullptr) client_->stop();
    client_ = nullptr;
    headers_ = "";
  }
  bool connected() { return client_ != nullptr && client_->connected(); }

  void addHeader(const String &name, const String &value, bool first = false, bool replace = true) { headers_ += name + ": " + value + "\r\n"; }
  void setUserAgent(const String &name) { agent_ = name; }
  void setAuthorization(const char *user, const char *password) { addHeader("Authorization", "Basic " + base64_(String(user) + ":" + password)); }
  void setTimeout(uint16_t milliseconds) { timeout_ = milliseconds; }
  void setConnectTimeout(int32_t milliseconds) { }
  void setReuse(bool on) { }
  void setFollowRedirects(int how) { follow_ = how != HTTPC_DISABLE_FOLLOW_REDIRECTS; }
  void collectHeaders(const char *names[], size_t count) { }
  String header(const char *name) { return field_(answerHeaders_, name); }
  bool hasHeader(const char *name) { return header(name).length() > 0; }
  String getLocation() { return header("Location"); }

  int GET() { return sendRequest("GET", String()); }
  int POST(const String &body) { return sendRequest("POST", body); }
  int POST(uint8_t *body, size_t size) { return sendRequest("POST", text_(body, size)); }
  int PUT(const String &body) { return sendRequest("PUT", body); }
  int PUT(uint8_t *body, size_t size) { return sendRequest("PUT", text_(body, size)); }
  int PATCH(const String &body) { return sendRequest("PATCH", body); }
  int DELETE() { return sendRequest("DELETE", String()); }
  int sendRequest(const char *how) { return sendRequest(how, String()); }
  int sendRequest(const char *how, const String &body) {
    int code = once_(how, body);
    for (int i = 0; follow_ && i < 5 && (code == 301 || code == 302 || code == 303 || code == 307); i++) {
      String to = getLocation();
      if (to.length() == 0) break;
      if (to.startsWith("/")) path_ = to;
      else if (!split_(to)) break;
      code = once_("GET", String());
    }
    return code;
  }

  int getSize() { return size_; }
  String getString() {
    String all;
    if (client_ == nullptr) return all;
    if (size_ > 0) all.reserve(size_);
    unsigned long start = millis();
    char part[129];
    while (size_ < 0 || (int)all.length() < size_) {
      int there = client_->available();
      if (there <= 0) {
        if (!client_->connected() || millis() - start > timeout_) break;
        delay(1);
        continue;
      }
      if (there > 128) there = 128;
      if (size_ >= 0 && there > size_ - (int)all.length()) there = size_ - all.length();
      client_->read((uint8_t *)part, there);
      part[there] = 0;
      all += part;
      start = millis();
    }
    client_->stop();
    return all;
  }
  WiFiClient &getStream() { return *client_; }
  WiFiClient *getStreamPtr() { return client_; }

  static String errorToString(int code) {
    switch (code) {
    case HTTPC_ERROR_CONNECTION_REFUSED: return "connection refused";
    case HTTPC_ERROR_SEND_HEADER_FAILED: return "send header failed";
    case HTTPC_ERROR_SEND_PAYLOAD_FAILED: return "send payload failed";
    case HTTPC_ERROR_NOT_CONNECTED: return "not connected";
    case HTTPC_ERROR_CONNECTION_LOST: return "connection lost";
    case HTTPC_ERROR_NO_HTTP_SERVER: return "no HTTP server";
    case HTTPC_ERROR_READ_TIMEOUT: return "read Timeout";
    }
    return String();
  }

private:
  WiFiClient own_;
  WiFiClient *client_ = nullptr;
  String host_, path_, headers_, answerHeaders_;
  String agent_ = "ESP32HTTPClient";
  uint16_t port_ = 80;
  unsigned long timeout_ = 5000;
  int size_ = -1;
  bool follow_ = false;

  static String base64_(const String &text) {
    const char *letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    String code;
    int size = text.length();
    for (int i = 0; i < size; i += 3) {
      uint32_t three = 0;
      for (int k = 0; k < 3; k++) three = three << 8 | (i + k < size ? (uint8_t)text.charAt(i + k) : 0);
      for (int k = 0; k < 4; k++) code += i + k <= size ? letters[three >> (18 - 6 * k) & 63] : '=';
    }
    return code;
  }
  static String text_(uint8_t *body, size_t size) {
    String text;
    for (size_t i = 0; i < size; i++) text += (char)body[i];
    return text;
  }
  bool use_(const String &url) {
    headers_ = "";
    size_ = -1;
    if (split_(url)) return true;
    __remark("http.begin() needs a whole address, for example http://server/data");
    client_ = nullptr;
    return false;
  }
  bool split_(const String &url) {
    int start = url.indexOf("://");
    if (start < 0) return false;
    bool secure = url.startsWith("https");
    start += 3;
    int slash = url.indexOf('/', start);
    host_ = slash < 0 ? url.substring(start) : url.substring(start, slash);
    path_ = slash < 0 ? String("/") : url.substring(slash);
    port_ = secure ? 443 : 80;
    int colon = host_.indexOf(':');
    if (colon >= 0) {
      port_ = host_.substring(colon + 1).toInt();
      host_ = host_.substring(0, colon);
    }
    return host_.length() > 0;
  }
  static String field_(const String &all, const char *name) {
    String low = all, wanted = String("\n") + name + ":";
    low.toLowerCase();
    wanted.toLowerCase();
    int at = low.indexOf(wanted);
    if (at < 0) return String();
    at += wanted.length();
    int end = all.indexOf('\n', at);
    String value = end < 0 ? all.substring(at) : all.substring(at, end);
    value.trim();
    return value;
  }
  int once_(const char *how, const String &body) {
    size_ = -1;
    answerHeaders_ = "";
    if (client_ == nullptr) return HTTPC_ERROR_NOT_CONNECTED;
    if (!client_->connect(host_.c_str(), port_)) return HTTPC_ERROR_CONNECTION_REFUSED;
    String request = String(how) + " " + path_ + " HTTP/1.1\r\nHost: " + host_ + "\r\nUser-Agent: " + agent_ + "\r\nConnection: close\r\n" + headers_;
    if (body.length() > 0 || strcmp(how, "GET") != 0) request += "Content-Length: " + String(body.length()) + "\r\n";
    request += "\r\n";
    if (client_->print(request) != request.length()) return HTTPC_ERROR_SEND_HEADER_FAILED;
    if (body.length() > 0 && client_->print(body) != body.length()) return HTTPC_ERROR_SEND_PAYLOAD_FAILED;
    unsigned long start = millis();
    while (client_->available() == 0) {
      if (!client_->connected()) return HTTPC_ERROR_CONNECTION_LOST;
      if (millis() - start > timeout_) {
        __remark("The server at " + host_ + " did not answer in time.");
        client_->stop();
        return HTTPC_ERROR_READ_TIMEOUT;
      }
      delay(1);
    }
    String first = client_->readStringUntil('\n');
    if (!first.startsWith("HTTP/1.")) {
      client_->stop();
      return HTTPC_ERROR_NO_HTTP_SERVER;
    }
    int code = first.substring(9, 12).toInt();
    answerHeaders_ = "\n";
    while (client_->__wait()) {
      String line = client_->readStringUntil('\n');
      line.trim();
      if (line.length() == 0) break;
      answerHeaders_ += line + "\n";
    }
    String size = field_(answerHeaders_, "Content-Length");
    if (size.length() > 0) size_ = size.toInt();
    return code;
  }
};
