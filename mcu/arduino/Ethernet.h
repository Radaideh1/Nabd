// SPDX-License-Identifier: GPL-3.0-or-later
// A network over a cable, with a W5500 on SPI. In the simulator the cable goes to
// the router of the circuit; clients and servers work as those of WiFi.h.
#include <SPI.h>
#include <WiFi.h>

typedef WiFiClient EthernetClient;
typedef WiFiServer EthernetServer;

#define EthernetNoHardware 0
#define EthernetW5500 3
#define LinkON 1
#define LinkOFF 2

class EthernetClass {
public:
  void init(int cs) { cs_ = cs; }
  // With a MAC address only: the address comes from the router (DHCP).
  int begin(uint8_t *mac, unsigned long timeout = 10000) {
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    SPI.begin();
    found_ = readRegister(0x39) == 0x04;
    if (!found_) return 0;
    if (!__net(__NET_CABLE)) return 0;
    unsigned long begun = millis();
    while (__net(__NET_STATUS) != 3) {
      if (millis() - begun > timeout) return 0;
      delay(10);
    }
    return 1;
  }
  int hardwareStatus() { return found_ ? EthernetW5500 : EthernetNoHardware; }
  int linkStatus() { return __net(__NET_STATUS) == 3 ? LinkON : LinkOFF; }
  IPAddress localIP() { return WiFi.localIP(); }
  IPAddress gatewayIP() { return WiFi.gatewayIP(); }
  int maintain() { return 0; }

private:
  int readRegister(int address) {
    SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    SPI.transfer(address >> 8);
    SPI.transfer(address & 0xFF);
    SPI.transfer(0);
    int value = SPI.transfer(0);
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
    return value;
  }
  int cs_ = 5;
  bool found_ = false;
};

EthernetClass Ethernet;
