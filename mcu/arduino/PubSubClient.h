// SPDX-License-Identifier: GPL-3.0-or-later
// MQTT 3.1.1 for the broker of the circuit, with the functions of the usual library of
// this name.
#include <WiFi.h>
#include <functional>

#define MQTT_CONNECTION_TIMEOUT -4
#define MQTT_CONNECTION_LOST -3
#define MQTT_CONNECT_FAILED -2
#define MQTT_DISCONNECTED -1
#define MQTT_CONNECTED 0
#define MQTT_CONNECT_BAD_PROTOCOL 1
#define MQTT_CONNECT_BAD_CLIENT_ID 2
#define MQTT_CONNECT_UNAVAILABLE 3
#define MQTT_CONNECT_BAD_CREDENTIALS 4
#define MQTT_CONNECT_UNAUTHORIZED 5
#define MQTT_MAX_PACKET_SIZE 256
#define MQTT_CALLBACK_SIGNATURE std::function<void(char *, uint8_t *, unsigned int)> callback

typedef std::function<void(char *, uint8_t *, unsigned int)> __MqttCallback;

class PubSubClient : public Print {
public:
  PubSubClient() { }
  PubSubClient(WiFiClient &client) : client_(&client) { }
  PubSubClient(const char *host, uint16_t port, WiFiClient &client) : client_(&client), host_(host), port_(port) { }
  PubSubClient(const char *host, uint16_t port, __MqttCallback callback, WiFiClient &client) : client_(&client), host_(host), port_(port), callback_(callback), hasCallback_(true) { }

  PubSubClient &setClient(WiFiClient &client) {
    client_ = &client;
    return *this;
  }
  PubSubClient &setServer(const char *host, uint16_t port) {
    host_ = host;
    port_ = port;
    return *this;
  }
  PubSubClient &setServer(IPAddress address, uint16_t port) {
    host_ = address.toString();
    port_ = port;
    return *this;
  }
  PubSubClient &setCallback(__MqttCallback callback) {
    callback_ = callback;
    hasCallback_ = true;
    return *this;
  }
  PubSubClient &setKeepAlive(uint16_t seconds) {
    keepAlive_ = seconds;
    return *this;
  }
  PubSubClient &setSocketTimeout(uint16_t seconds) {
    patience_ = seconds;
    return *this;
  }
  bool setBufferSize(uint16_t size) {
    if (size == 0 || size > 32768) return false;
    delete[] buffer_;
    buffer_ = nullptr;
    size_ = size;
    return true;
  }
  uint16_t getBufferSize() { return size_; }

  bool connect(const char *id) { return connect(id, nullptr, nullptr, nullptr, 0, false, nullptr, true); }
  bool connect(const char *id, const char *user, const char *password) { return connect(id, user, password, nullptr, 0, false, nullptr, true); }
  bool connect(const char *id, const char *topic, uint8_t qos, bool retain, const char *message) { return connect(id, nullptr, nullptr, topic, qos, retain, message, true); }
  bool connect(const char *id, const char *user, const char *password, const char *topic, uint8_t qos, bool retain, const char *message) { return connect(id, user, password, topic, qos, retain, message, true); }
  bool connect(const char *id, const char *user, const char *password, const char *topic, uint8_t qos, bool retain, const char *message, bool clean) {
    if (connected()) return true;
    if (client_ == nullptr || host_.length() == 0) {
      __remark("PubSubClient needs setServer(\"broker\", 1883) before connect().");
      state_ = MQTT_CONNECT_FAILED;
      return false;
    }
    if (!client_->connect(host_.c_str(), port_)) {
      state_ = MQTT_CONNECT_FAILED;
      return false;
    }
    start_();
    text_("MQTT");
    byte_(4);
    byte_((clean ? 2 : 0) | (topic != nullptr ? 4 | (qos & 1) << 3 | (retain ? 32 : 0) : 0) | (user != nullptr ? 128 : 0) | (user != nullptr && password != nullptr ? 64 : 0));
    byte_(keepAlive_ >> 8);
    byte_(keepAlive_);
    text_(id);
    if (topic != nullptr) {
      text_(topic);
      text_(message);
    }
    if (user != nullptr) {
      text_(user);
      if (password != nullptr) text_(password);
    }
    if (!finish_(0x10)) {
      drop_(MQTT_CONNECT_FAILED);
      return false;
    }
    unsigned long began = millis();
    while (client_->available() < 4) {
      if (!client_->connected()) {
        drop_(MQTT_CONNECT_FAILED);
        return false;
      }
      if (millis() - began > patience_ * 1000UL) {
        drop_(MQTT_CONNECTION_TIMEOUT);
        return false;
      }
      delay(1);
    }
    uint8_t answer[4];
    client_->read(answer, 4);
    if (answer[0] != 0x20 || answer[3] != 0) {
      drop_(answer[0] == 0x20 ? answer[3] : MQTT_CONNECT_FAILED);
      return false;
    }
    state_ = MQTT_CONNECTED;
    heard_ = sent_ = millis();
    asked_ = false;
    return true;
  }
  void disconnect() {
    if (client_ == nullptr || state_ != MQTT_CONNECTED) return;
    uint8_t bye[2] = {0xE0, 0};
    client_->write(bye, 2);
    drop_(MQTT_DISCONNECTED);
  }
  bool connected() {
    if (client_ == nullptr || state_ != MQTT_CONNECTED) return false;
    if (client_->connected()) return true;
    drop_(MQTT_CONNECTION_LOST);
    return false;
  }
  int state() { return state_; }

  bool publish(const char *topic, const char *message) { return publish(topic, (const uint8_t *)message, message == nullptr ? 0 : strlen(message), false); }
  bool publish(const char *topic, const char *message, bool retained) { return publish(topic, (const uint8_t *)message, message == nullptr ? 0 : strlen(message), retained); }
  bool publish(const char *topic, const uint8_t *message, unsigned int length) { return publish(topic, message, length, false); }
  bool publish(const char *topic, const uint8_t *message, unsigned int length, bool retained) {
    if (!connected()) return false;
    if (7 + strlen(topic) + length > size_) {
      __remark("This MQTT message is longer than the buffer of " + String(size_) + " bytes, so publish() gave false. Call setBufferSize() in setup().");
      return false;
    }
    start_();
    text_(topic);
    for (unsigned int i = 0; i < length; i++) byte_(message[i]);
    return finish_(retained ? 0x31 : 0x30);
  }
  bool publish_P(const char *topic, const char *message, bool retained) { return publish(topic, message, retained); }
  // A message in parts.
  bool beginPublish(const char *topic, unsigned int length, bool retained) {
    if (!connected()) return false;
    uint8_t head[5];
    unsigned int rest = 2 + strlen(topic) + length;
    int n = 0;
    head[n++] = retained ? 0x31 : 0x30;
    do {
      head[n++] = rest % 128 | (rest >= 128 ? 128 : 0);
      rest /= 128;
    } while (rest > 0);
    client_->write(head, n);
    uint8_t size[2] = {(uint8_t)(strlen(topic) >> 8), (uint8_t)strlen(topic)};
    client_->write(size, 2);
    client_->write((const uint8_t *)topic, strlen(topic));
    sent_ = millis();
    return true;
  }
  size_t write(uint8_t value) override { return client_->write(value); }
  size_t write(const uint8_t *values, size_t count) override { return client_->write(values, count); }
  int endPublish() { return 1; }

  bool subscribe(const char *topic) { return subscribe(topic, 0); }
  bool subscribe(const char *topic, uint8_t qos) {
    if (!connected() || qos > 1) return false;
    if (!hasCallback_) __remark("The program subscribes to MQTT messages, but has no function for them. Call setCallback() before.");
    start_();
    number_();
    text_(topic);
    byte_(qos);
    return finish_(0x82);
  }
  bool unsubscribe(const char *topic) {
    if (!connected()) return false;
    start_();
    number_();
    text_(topic);
    return finish_(0xA2);
  }

  bool loop() {
    if (!connected()) return false;
    if (keepAlive_ > 0 && (millis() - heard_ > keepAlive_ * 1000UL || millis() - sent_ > keepAlive_ * 1000UL)) {
      if (asked_) {
        drop_(MQTT_CONNECTION_TIMEOUT);
        return false;
      }
      uint8_t ping[2] = {0xC0, 0};
      client_->write(ping, 2);
      heard_ = sent_ = millis();
      asked_ = true;
    }
    if (client_->available() > 0) take_();
    return state_ == MQTT_CONNECTED;
  }

private:
  WiFiClient *client_ = nullptr;
  String host_;
  uint16_t port_ = 1883, size_ = MQTT_MAX_PACKET_SIZE, keepAlive_ = 15, patience_ = 15, next_ = 0;
  __MqttCallback callback_;
  bool hasCallback_ = false, asked_ = false, fits_ = true;
  int state_ = MQTT_DISCONNECTED;
  uint8_t *buffer_ = nullptr;
  unsigned int used_ = 0;
  unsigned long heard_ = 0, sent_ = 0;

  void drop_(int state) {
    client_->stop();
    state_ = state;
  }
  // A packet begins after 5 bytes, which are for its head.
  void start_() {
    if (buffer_ == nullptr) buffer_ = new uint8_t[size_ + 1];
    used_ = 5;
    fits_ = true;
  }
  void byte_(int value) {
    if (used_ < size_) buffer_[used_++] = value;
    else fits_ = false;
  }
  void text_(const char *text) {
    unsigned int length = text == nullptr ? 0 : strlen(text);
    byte_(length >> 8);
    byte_(length);
    for (unsigned int i = 0; i < length; i++) byte_(text[i]);
  }
  void number_() {
    if (++next_ == 0) next_ = 1;
    byte_(next_ >> 8);
    byte_(next_);
  }
  bool finish_(uint8_t kind) {
    if (!fits_) return false;
    unsigned int length = used_ - 5;
    int start = length < 128 ? 3 : length < 16384 ? 2 : 1;
    buffer_[start] = kind;
    for (int i = start + 1; i < 5; i++) {
      buffer_[i] = length % 128 | (i < 4 ? 128 : 0);
      length /= 128;
    }
    sent_ = millis();
    return client_->write(buffer_ + start, used_ - start) == used_ - start;
  }
  // One packet of the broker.
  void take_() {
    uint8_t kind = client_->read();
    unsigned int length = 0;
    for (int shift = 0; shift < 28; shift += 7) {
      if (!client_->__wait()) return drop_(MQTT_CONNECTION_LOST);
      uint8_t part = client_->read();
      length |= (part & 127) << shift;
      if (!(part & 128)) break;
    }
    if (buffer_ == nullptr) start_();
    unsigned int kept = length < size_ ? length : size_;
    if (client_->readBytes(buffer_, kept) != kept) return drop_(MQTT_CONNECTION_LOST);
    for (unsigned int i = kept; i < length; i++)
      if (client_->__wait()) client_->read();
    heard_ = millis();
    if ((kind & 0xF0) == 0xD0) asked_ = false;
    if ((kind & 0xF0) != 0x30) return;
    if (length + 5 > size_) {
      __remark("An MQTT message of " + String(length) + " bytes came, but the buffer has only " + String(size_) + ". It was left out. Call setBufferSize() in setup().");
      return;
    }
    unsigned int topic = buffer_[0] << 8 | buffer_[1], start = topic + 2;
    if (start > length) return;
    if (kind & 6) { // QoS 1: say that it came
      uint8_t got[4] = {0x40, 2, buffer_[start], buffer_[start + 1]};
      client_->write(got, 4);
      sent_ = millis();
      start += 2;
    }
    // The topic moves forward by one, to have room for the 0 at its end.
    for (unsigned int i = 0; i < topic; i++) buffer_[i + 1] = buffer_[i + 2];
    buffer_[topic + 1] = 0;
    buffer_[length] = 0; // helps programs that forget the length
    if (hasCallback_) callback_((char *)buffer_ + 1, buffer_ + start, length - start);
  }
};
