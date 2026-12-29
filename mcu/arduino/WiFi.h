// SPDX-License-Identifier: GPL-3.0-or-later
// The Wi-Fi of the ESP32 in the network of the simulator: the routers of the circuit
// and the access points of other boards. Nothing leaves the computer.
#include <WiFiClient.h>
#include <Ticker.h>

typedef int wl_status_t;
#define WL_NO_SHIELD 255
#define WL_IDLE_STATUS 0
#define WL_NO_SSID_AVAIL 1
#define WL_SCAN_COMPLETED 2
#define WL_CONNECTED 3
#define WL_CONNECT_FAILED 4
#define WL_CONNECTION_LOST 5
#define WL_DISCONNECTED 6

typedef int wifi_mode_t;
typedef int WiFiMode_t;
#define WIFI_OFF 0
#define WIFI_STA 1
#define WIFI_AP 2
#define WIFI_AP_STA 3
#define WIFI_MODE_NULL 0
#define WIFI_MODE_STA 1
#define WIFI_MODE_AP 2
#define WIFI_MODE_APSTA 3

typedef int wifi_auth_mode_t;
#define WIFI_AUTH_OPEN 0
#define WIFI_AUTH_WEP 1
#define WIFI_AUTH_WPA_PSK 2
#define WIFI_AUTH_WPA2_PSK 3
#define WIFI_AUTH_WPA_WPA2_PSK 4
#define WIFI_AUTH_WPA2_ENTERPRISE 5
#define WIFI_AUTH_WPA3_PSK 6
#define WIFI_AUTH_WPA2_WPA3_PSK 7

enum WiFiEvent_t {
  ARDUINO_EVENT_WIFI_READY = 0,
  ARDUINO_EVENT_WIFI_STA_START = 2,
  ARDUINO_EVENT_WIFI_STA_CONNECTED = 4,
  ARDUINO_EVENT_WIFI_STA_DISCONNECTED = 5,
  ARDUINO_EVENT_WIFI_STA_GOT_IP = 7,
  ARDUINO_EVENT_WIFI_STA_LOST_IP = 9
};
typedef WiFiEvent_t arduino_event_id_t;
struct __WiFiReason {
  int reason;
};
struct WiFiEventInfo_t {
  __WiFiReason wifi_sta_disconnected;
};

int __wifiMode = WIFI_OFF; // esp_now.h looks at it

class WiFiClass {
public:
  bool mode(int mode) {
    __wifiMode = mode;
    if (!(mode & WIFI_STA)) __net(__NET_LEAVE);
    if (!(mode & WIFI_AP)) __net(__NET_SHUT);
    return true;
  }
  int getMode() { return __wifiMode; }

  int begin(const char *name, const char *password = nullptr, int32_t channel = 0, const uint8_t *bssid = nullptr, bool connect = true) {
    if (name == nullptr || name[0] == 0) return WL_CONNECT_FAILED;
    __wifiMode |= WIFI_STA;
    name_ = name;
    password_ = password == nullptr ? "" : password;
    __netText(__NET_JOIN, name_, password_);
    return status();
  }
  int begin(const String &name, const String &password) { return begin(name.c_str(), password.c_str()); }
  int begin() { return begin(name_.c_str(), password_.c_str()); }
  bool reconnect() {
    if (name_.length() == 0) return false;
    __netText(__NET_JOIN, name_, password_);
    return true;
  }
  bool disconnect(bool off = false, bool erase = false) {
    __net(__NET_LEAVE);
    if (off) mode(__wifiMode & ~WIFI_STA);
    return true;
  }
  int status() { return (int)__net(__NET_STATUS); }
  bool isConnected() { return status() == WL_CONNECTED; }
  uint8_t waitForConnectResult(unsigned long timeout = 60000) {
    unsigned long start = millis();
    while (status() == WL_DISCONNECTED && millis() - start < timeout) delay(100);
    return status();
  }
  void setAutoReconnect(bool on) { }
  bool getAutoReconnect() { return true; }
  void persistent(bool on) { }
  bool setSleep(int how) { return true; }
  bool setTxPower(int power) { return true; }
  bool config(IPAddress address, IPAddress gateway, IPAddress subnet, IPAddress dns1 = INADDR_NONE, IPAddress dns2 = INADDR_NONE) {
    __remark("WiFi.config() does nothing in the simulator: the router chooses the address.");
    return true;
  }

  IPAddress localIP() { return IPAddress((uint32_t)__net(__NET_ADDRESS)); }
  IPAddress gatewayIP() { return IPAddress((uint32_t)__net(__NET_GATEWAY)); }
  IPAddress dnsIP(int number = 0) { return gatewayIP(); }
  IPAddress subnetMask() { return isConnected() ? IPAddress(255, 255, 255, 0) : IPAddress(); }
  String SSID() { return isConnected() ? name_ : String(); }
  String psk() { return password_; }
  int RSSI() { return (int)__net(__NET_STRENGTH); }
  int32_t channel() { return 1; }
  String macAddress() { return text__(__net(__NET_MAC)); }
  uint8_t *macAddress(uint8_t *to) {
    long long mac = __net(__NET_MAC);
    for (int i = 0; i < 6; i++) to[i] = mac >> (40 - 8 * i);
    return to;
  }
  bool setHostname(const char *name) {
    host_ = name;
    return true;
  }
  const char *getHostname() { return host_.c_str(); }
  int hostByName(const char *name, IPAddress &to) {
    to = IPAddress((uint32_t)__netText(__NET_FIND, name, ""));
    return to.__all() != 0;
  }

  // An access point of its own.
  bool softAP(const char *name, const char *password = nullptr, int channel = 1, int hidden = 0, int guests = 4) {
    __wifiMode |= WIFI_AP;
    apName_ = name;
    return __netText(__NET_OPEN, name, password == nullptr ? "" : password) != 0;
  }
  bool softAP(const String &name, const String &password) { return softAP(name.c_str(), password.c_str()); }
  bool softAPConfig(IPAddress address, IPAddress gateway, IPAddress subnet) {
    if (address != IPAddress(192, 168, 4, 1)) __remark("WiFi.softAPConfig() does nothing in the simulator: the access point always has the address 192.168.4.1.");
    return true;
  }
  IPAddress softAPIP() { return IPAddress((uint32_t)__net(__NET_OWN_ADDRESS)); }
  String softAPSSID() { return apName_; }
  String softAPmacAddress() { return text__(__net(__NET_MAC) + 1); }
  uint8_t softAPgetStationNum() { return __net(__NET_GUESTS); }
  bool softAPdisconnect(bool off = false) {
    __net(__NET_SHUT);
    if (off) __wifiMode &= ~WIFI_AP;
    return true;
  }

  int16_t scanNetworks(bool later = false, bool hidden = false) {
    __wifiMode |= WIFI_STA;
    if (!later) delay(2100); // 13 channels, one after the other
    return __net(__NET_SCAN);
  }
  int16_t scanComplete() { return __net(__NET_SCAN); }
  void scanDelete() { }
  String SSID(uint8_t i) { return __netString(__NET_SCAN_NAME, i); }
  int32_t RSSI(uint8_t i) { return __net(__NET_SCAN_STRENGTH, i); }
  int32_t channel(uint8_t i) { return 1; }
  int encryptionType(uint8_t i) { return __net(__NET_SCAN_SECRET, i) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN; }

  int onEvent(std::function<void(WiFiEvent_t, WiFiEventInfo_t)> call, int event = -1);
  int onEvent(std::function<void(WiFiEvent_t)> call, int event = -1) { return onEvent([call](WiFiEvent_t e, WiFiEventInfo_t info) { call(e); }, event); }
  void __look() {
    bool now = isConnected();
    if (now == was_) return;
    was_ = now;
    if (now) tell__(ARDUINO_EVENT_WIFI_STA_CONNECTED), tell__(ARDUINO_EVENT_WIFI_STA_GOT_IP);
    else tell__(ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }

private:
  void tell__(WiFiEvent_t e) {
    WiFiEventInfo_t info;
    info.wifi_sta_disconnected.reason = 200;
    for (int i = 0; i < calls_; i++)
      if (events_[i] < 0 || events_[i] == e) call_[i](e, info);
  }
  static String text__(long long mac) {
    char text[18];
    snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X", (int)(mac >> 40 & 255), (int)(mac >> 32 & 255), (int)(mac >> 24 & 255), (int)(mac >> 16 & 255), (int)(mac >> 8 & 255), (int)(mac & 255));
    return String(text);
  }
  String name_, password_, apName_, host_ = "esp32";
  std::function<void(WiFiEvent_t, WiFiEventInfo_t)> call_[8];
  int events_[8];
  int calls_ = 0;
  bool was_ = false;
};
WiFiClass WiFi;

void __wifiLooks(void *) { WiFi.__look(); }
int WiFiClass::onEvent(std::function<void(WiFiEvent_t, WiFiEventInfo_t)> call, int event) {
  if (calls_ >= 8) return -1;
  if (calls_ == 0) __alarm(-1, __wifiLooks, nullptr, 10000000, true);
  call_[calls_] = call;
  events_[calls_] = event;
  return calls_++;
}
