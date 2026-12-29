// SPDX-License-Identifier: GPL-3.0-or-later
// A connection to another computer in the network of the simulator. A copy of a
// client is the same connection.
#include <IPAddress.h>
#include <__net.h>
#include <__text.h>

class WiFiClient : public Print {
public:
  WiFiClient() { }
  WiFiClient(int socket) : socket_(socket) { } // for WiFiServer

  // These wait until the connection is there, or cannot be made.
  virtual int connect(IPAddress address, uint16_t port, int32_t timeout = 3000) {
    stop();
    if (address.__all() == 0) return 0;
    socket_ = __net(__NET_CONNECT, address.__all(), port);
    unsigned long start = millis();
    while (__net(__NET_STATE, socket_) == 1) {
      if (millis() - start >= (unsigned long)timeout) {
        __remark("client.connect() got no answer from " + address.toString() + ".");
        stop();
        return 0;
      }
      delay(1);
    }
    if (__net(__NET_STATE, socket_) == 2) return 1;
    socket_ = -1;
    return 0;
  }
  virtual int connect(const char *host, uint16_t port, int32_t timeout = 3000) { return connect(IPAddress((uint32_t)__netText(__NET_FIND, host, "")), port, timeout); }
  int connect(const String &host, uint16_t port, int32_t timeout = 3000) { return connect(host.c_str(), port, timeout); }

  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t *values, size_t count) override {
    size_t done = 0;
    unsigned long last = millis();
    while (done < count && socket_ >= 0) {
      size_t now = __netSend(socket_, values + done, count - done);
      done += now;
      if (now > 0) last = millis();
      else if (__net(__NET_STATE, socket_) != 2) break;
      else if (millis() - last > 10000) {
        __remark("The other side did not read for 10 seconds, so the connection was ended.");
        stop();
        break;
      }
      if (done < count) delay(1);
    }
    return done;
  }
  size_t write(const char *text) { return write((const uint8_t *)text, strlen(text)); }
  size_t write(const char *text, size_t count) { return write((const uint8_t *)text, count); }

  int available() { return socket_ < 0 ? 0 : (int)__net(__NET_AVAILABLE, socket_); }
  int read() {
    uint8_t value;
    return socket_ >= 0 && __netRead(socket_, &value, 1, false) == 1 ? value : -1;
  }
  int read(uint8_t *to, size_t count) {
    int got = socket_ < 0 ? 0 : __netRead(socket_, to, count, false);
    return got > 0 ? got : -1;
  }
  int peek() {
    uint8_t value;
    return socket_ >= 0 && __netRead(socket_, &value, 1, true) == 1 ? value : -1;
  }
  void flush() { }
  void clear() {
    while (read() >= 0) { }
  }
  void stop() {
    if (socket_ >= 0) __net(__NET_CLOSE, socket_);
    socket_ = -1;
  }
  uint8_t connected() { return socket_ >= 0 && (__net(__NET_STATE, socket_) == 2 || available() > 0); }
  operator bool() { return connected(); }
  IPAddress remoteIP() { return IPAddress((uint32_t)__net(__NET_PEER, socket_)); }
  void setNoDelay(bool on) { }
  int fd() const { return socket_; }

  // These wait for more, but not longer than the timeout.
  void setTimeout(unsigned long milliseconds) { timeout_ = milliseconds; }
  void setConnectionTimeout(unsigned long milliseconds) { }
  bool __wait() {
    unsigned long start = millis();
    while (available() == 0) {
      if (!connected() || millis() - start >= timeout_) return false;
      delay(1);
    }
    return true;
  }
  size_t readBytes(uint8_t *to, size_t count) {
    size_t done = 0;
    while (done < count && __wait()) done += __netRead(socket_, to + done, count - done, false);
    return done;
  }
  size_t readBytes(char *to, size_t count) { return readBytes((uint8_t *)to, count); }
  String readString() {
    String text;
    while (__wait()) text += (char)read();
    return text;
  }
  String readStringUntil(char end) {
    String text;
    while (__wait()) {
      char next = read();
      if (next == end) break;
      text += next;
    }
    return text;
  }
  bool find(const char *text) {
    size_t length = strlen(text), done = 0;
    while (done < length && __wait()) {
      char next = read();
      if (next == text[done]) done++;
      else done = next == text[0] ? 1 : 0;
    }
    return done == length;
  }

protected:
  int socket_ = -1;
  unsigned long timeout_ = 1000;
};
typedef WiFiClient Client;
typedef WiFiClient NetworkClient;

class WiFiServer {
public:
  WiFiServer(uint16_t port = 80, uint8_t backlog = 4) : port_(port) { }
  void begin(uint16_t port = 0) {
    if (port > 0) port_ = port;
    __net(__NET_LISTEN, port_);
  }
  void setNoDelay(bool on) { }
  WiFiClient accept() { return WiFiClient((int)__net(__NET_ACCEPT, port_)); }
  WiFiClient available() { return accept(); }
  void end() { __net(__NET_UNLISTEN, port_); }
  void stop() { end(); }
  void close() { end(); }

private:
  uint16_t port_;
};
typedef WiFiServer NetworkServer;
