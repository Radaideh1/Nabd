// SPDX-License-Identifier: GPL-3.0-or-later
// Bluetooth Low Energy between two programs, and with the phone of the simulator.
#include "station.h"

#include <catch2/catch_test_macros.hpp>

namespace {

const std::string kServer = R"(#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
BLECharacteristic *value;
class Heard : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) { Serial.print("got "); Serial.println(c->getValue()); c->setValue("done"); c->notify(); }
};
class Watch : public BLEServerCallbacks {
  void onConnect(BLEServer *s) { Serial.println("hello"); }
  void onDisconnect(BLEServer *s) { Serial.println("bye"); }
};
void setup() {
  Serial.begin(2000000);
  BLEDevice::init("lamp");
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new Watch());
  BLEService *service = server->createService("1234");
  value = service->createCharacteristic("abcd", BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_NOTIFY);
  value->setCallbacks(new Heard());
  value->addDescriptor(new BLE2902());
  value->setValue("off");
  service->start();
  BLEDevice::getAdvertising()->addServiceUUID("1234");
  BLEDevice::startAdvertising();
}
void loop() {})";

const std::string kClient = R"(#include <BLEDevice.h>
void told(BLERemoteCharacteristic *c, uint8_t *data, size_t size, bool notify) {
  Serial.print("told ");
  for (int i = 0; i < size; i++) Serial.print((char)data[i]);
  Serial.println();
}
void setup() {
  Serial.begin(2000000);
  BLEDevice::init("remote");
  BLEScanResults found = BLEDevice::getScan()->start(1);
  for (int i = 0; i < found.getCount(); i++) {
    BLEAdvertisedDevice device = found.getDevice(i);
    if (device.getName() != "lamp") continue;
    BLEClient *client = BLEDevice::createClient();
    client->connect(&device);
    BLERemoteCharacteristic *c = client->getService("1234")->getCharacteristic("abcd");
    Serial.println(c->readValue());
    c->registerForNotify(told);
    delay(100);
    c->writeValue("on");
  }
}
void loop() {})";

} // namespace

TEST_CASE("one board offers a value, another reads, writes and is told", "[ble]") {
  test::Bench b;
  const io::ItemId server = b.board(kServer, {{-1, 0}, {-2, 1}});
  const io::ItemId client = b.board(kClient, {{-1, 0}, {-2, 1}});
  b.start();
  b.run(1.5);
  for (const io::ItemId id : {server, client})
    if (const auto &error = b.boards.machine(id)->error()) FAIL("line " << error->line << ": " << error->text);
  CHECK(b.output(client) == "off\r\ntold done\r\n");
  CHECK(b.output(server) == "hello\r\ngot on\r\n");
}

TEST_CASE("the phone connects, writes and reads", "[ble]") {
  test::Bench b;
  const io::ItemId server = b.board(kServer, {{-1, 0}, {-2, 1}});
  b.start();
  b.run(0.2);
  net::Bluetooth &ble = b.boards.wireless().network().bluetooth();
  REQUIRE(ble.advertising().size() == 1);
  const auto id = ble.advertising()[0];
  CHECK(ble.server(id)->name == "lamp");
  const auto now = [&] { return static_cast<net::Bluetooth::Time>(b.analog.time() * 1e9); };
  REQUIRE(ble.connect(net::Bluetooth::kPhone, id, now()));
  CHECK(ble.advertising().empty());
  CHECK(ble.write(net::Bluetooth::kPhone, 0, "on", now()));
  b.run(0.2);
  CHECK(ble.server(id)->values[0].bytes == "done");
  ble.disconnect(net::Bluetooth::kPhone, now());
  b.run(0.2);
  CHECK(b.output(server) == "hello\r\ngot on\r\nbye\r\n");
}
