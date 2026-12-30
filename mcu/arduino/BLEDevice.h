// SPDX-License-Identifier: GPL-3.0-or-later
// Bluetooth Low Energy: a board offers values, and another board or the phone of
// the simulator connects to it.
#include <__net.h>

class BLEUUID {
public:
  BLEUUID() { }
  BLEUUID(const String &text) { value = text; }
  BLEUUID(const char *text) { value = text; }
  String toString() const { return value; }
  String value;
};

class BLECharacteristic;
class BLEServer;

class BLECharacteristicCallbacks {
public:
  virtual void onWrite(BLECharacteristic *characteristic) { }
  virtual void onRead(BLECharacteristic *characteristic) { }
};
class BLEServerCallbacks {
public:
  virtual void onConnect(BLEServer *server) { }
  virtual void onDisconnect(BLEServer *server) { }
};
class BLE2902 { };

class BLECharacteristic {
public:
  static const uint32_t PROPERTY_READ = 2;
  static const uint32_t PROPERTY_WRITE_NR = 4;
  static const uint32_t PROPERTY_WRITE = 8;
  static const uint32_t PROPERTY_NOTIFY = 16;
  static const uint32_t PROPERTY_INDICATE = 32;

  BLECharacteristic(int number, const String &uuid) : number_(number), uuid_(uuid) { }
  void setValue(const String &value) { __netSend(1048576 + number_, value.c_str(), value.length()); }
  void setValue(const char *value) { __netSend(1048576 + number_, value, strlen(value)); }
  void setValue(int value) { setValue(String(value)); }
  void setValue(float value) { setValue(String(value)); }
  void setValue(uint8_t *data, size_t size) { __netSend(1048576 + number_, (const char *)data, size); }
  String getValue() { return __netString(__NET_BLE_OWN, number_); }
  void notify() { __net(__NET_BLE_NOTIFY, number_); }
  void indicate() { notify(); }
  void addDescriptor(BLE2902 *descriptor) { }
  void setCallbacks(BLECharacteristicCallbacks *callbacks) { callbacks_ = callbacks; }
  BLEUUID getUUID() { return BLEUUID(uuid_); }
  int number_;
  String uuid_;
  BLECharacteristicCallbacks *callbacks_ = nullptr;
};

BLECharacteristic *__bleValues[32];
int __bleCount = 0;

class BLEService {
public:
  BLEService(const String &uuid) : uuid_(uuid) { }
  BLECharacteristic *createCharacteristic(const String &uuid, uint32_t properties = 2) {
    int number = __netText(__NET_BLE_ADD, uuid_.c_str(), uuid.c_str());
    if (number < 0) {
      __fail("A board offers at most 32 values over Bluetooth.");
      return nullptr;
    }
    __net(__NET_BLE_PROPERTIES, number, properties);
    BLECharacteristic *made = new BLECharacteristic(number, uuid);
    __bleValues[number] = made;
    __bleCount = number + 1;
    return made;
  }
  void start() { }
  String uuid_;
};

class BLEServer {
public:
  BLEService *createService(const String &uuid) { return new BLEService(uuid); }
  void setCallbacks(BLEServerCallbacks *callbacks) { callbacks_ = callbacks; }
  void startAdvertising() { __net(__NET_BLE_ADVERTISE, 1); }
  int getConnectedCount() { return __net(__NET_BLE_CONNECTED) ? 1 : 0; }
  BLEServerCallbacks *callbacks_ = nullptr;
};

class BLEAdvertising {
public:
  void addServiceUUID(const String &uuid) { }
  void setScanResponse(bool on) { }
  void setMinPreferred(int value) { }
  void setMaxPreferred(int value) { }
  void start() { __net(__NET_BLE_ADVERTISE, 1); }
  void stop() { __net(__NET_BLE_ADVERTISE, 0); }
};

class BLEAddress {
public:
  BLEAddress() { }
  BLEAddress(long long id) : id_(id) { }
  String toString() {
    char text[20];
    snprintf(text, sizeof(text), "24:6f:28:%02x:%02x:%02x", (int)(id_ >> 16) & 255, (int)(id_ >> 8) & 255, (int)id_ & 255);
    return String(text);
  }
  long long id_ = 0;
};

class BLEAdvertisedDevice {
public:
  BLEAdvertisedDevice() { }
  BLEAdvertisedDevice(long long id) : id_(id) { }
  String getName() { return __netString(__NET_BLE_NAME, id_); }
  bool haveName() { return getName().length() > 0; }
  BLEAddress getAddress() { return BLEAddress(id_); }
  bool haveServiceUUID() { return __netString(__NET_BLE_SERVICES, id_).length() > 0; }
  bool isAdvertisingService(BLEUUID uuid) { return __netString(__NET_BLE_SERVICES, id_).indexOf(uuid.value + ";") >= 0; }
  String toString() { return getName(); }
  long long id_ = 0;
};

class BLEScanResults {
public:
  int getCount() { return __net(__NET_BLE_SCAN); }
  BLEAdvertisedDevice getDevice(int i) { return BLEAdvertisedDevice(__net(__NET_BLE_FOUND, i)); }
};

class BLEScan {
public:
  void setActiveScan(bool on) { }
  void setInterval(int value) { }
  void setWindow(int value) { }
  BLEScanResults start(int seconds, bool keep = false) {
    delay(1000 * seconds);
    return BLEScanResults();
  }
  void clearResults() { }
};

class BLERemoteCharacteristic;
BLERemoteCharacteristic *__bleRemote[32];

class BLERemoteCharacteristic {
public:
  BLERemoteCharacteristic(int number, const String &uuid) : number_(number), uuid_(uuid) { }
  String readValue() { return __netString(__NET_BLE_PEER, number_); }
  void writeValue(const String &value, bool response = false) { __netSend(2097152 + number_, value.c_str(), value.length()); }
  bool canRead() { return true; }
  bool canWrite() { return true; }
  bool canNotify() { return true; }
  void registerForNotify(void (*function)(BLERemoteCharacteristic *, uint8_t *, size_t, bool)) { notified_ = function; }
  BLEUUID getUUID() { return BLEUUID(uuid_); }
  int number_;
  String uuid_;
  void (*notified_)(BLERemoteCharacteristic *, uint8_t *, size_t, bool) = nullptr;
};

class BLERemoteService {
public:
  BLERemoteService(const String &uuid) : uuid_(uuid) { }
  BLERemoteCharacteristic *getCharacteristic(BLEUUID uuid) {
    int number = __netText(__NET_BLE_FIND, uuid_.c_str(), uuid.value.c_str());
    if (number < 0) return nullptr;
    if (!__bleRemote[number]) __bleRemote[number] = new BLERemoteCharacteristic(number, uuid.value);
    return __bleRemote[number];
  }
  String uuid_;
};

class BLEClient {
public:
  bool connect(BLEAdvertisedDevice *device) { return __net(__NET_BLE_CONNECT, device->id_); }
  bool connect(BLEAddress address) { return __net(__NET_BLE_CONNECT, address.id_); }
  void disconnect() { __net(__NET_BLE_DISCONNECT); }
  bool isConnected() { return __net(__NET_BLE_CONNECTED); }
  BLERemoteService *getService(BLEUUID uuid) {
    if (!isConnected()) return nullptr;
    return new BLERemoteService(uuid.value);
  }
};

BLEServer *__bleServer = nullptr;
bool __bleOn = false;

void __bleLooks(void *) {
  int event;
  while ((event = __net(__NET_BLE_EVENT)) & 255) {
    int kind = event & 255, number = event >> 8;
    if (kind == 1 && __bleServer && __bleServer->callbacks_) __bleServer->callbacks_->onConnect(__bleServer);
    if (kind == 2 && __bleServer && __bleServer->callbacks_) __bleServer->callbacks_->onDisconnect(__bleServer);
    if (kind == 3 && number < __bleCount && __bleValues[number]->callbacks_) __bleValues[number]->callbacks_->onWrite(__bleValues[number]);
    if (kind == 4 && __bleRemote[number] && __bleRemote[number]->notified_) {
      String text = __netString(__NET_BLE_BYTES, 0);
      uint8_t data[512];
      for (int i = 0; i < text.length(); i++) data[i] = text[i];
      __bleRemote[number]->notified_(__bleRemote[number], data, text.length(), true);
    }
  }
}

class BLEDevice {
public:
  static void init(const String &name) {
    __netText(__NET_BLE_BEGIN, name.c_str(), "");
    if (!__bleOn) __alarm(-2, __bleLooks, nullptr, 5000, true);
    __bleOn = true;
  }
  static BLEServer *createServer() {
    if (!__bleServer) __bleServer = new BLEServer();
    return __bleServer;
  }
  static BLEClient *createClient() { return new BLEClient(); }
  static BLEScan *getScan() { return new BLEScan(); }
  static BLEAdvertising *getAdvertising() { return new BLEAdvertising(); }
  static void startAdvertising() { __net(__NET_BLE_ADVERTISE, 1); }
};
