// SPDX-License-Identifier: GPL-3.0-or-later
// Asks devices that speak Modbus RTU over a serial port, usually RS-485.
#include <HardwareSerial.h>

class ModbusMaster {
public:
  static const uint8_t ku8MBSuccess = 0x00;
  static const uint8_t ku8MBIllegalFunction = 0x01;
  static const uint8_t ku8MBIllegalDataAddress = 0x02;
  static const uint8_t ku8MBResponseTimedOut = 0xE2;
  static const uint8_t ku8MBInvalidCRC = 0xE3;

  void begin(uint8_t slave, Stream &port) {
    slave_ = slave;
    port_ = &port;
  }
  void preTransmission(void (*function)()) { before_ = function; }
  void postTransmission(void (*function)()) { after_ = function; }

  uint8_t readHoldingRegisters(uint16_t address, uint16_t quantity) { return ask(3, address, quantity); }
  uint8_t readInputRegisters(uint16_t address, uint8_t quantity) { return ask(4, address, quantity); }
  uint8_t writeSingleRegister(uint16_t address, uint16_t value) { return ask(6, address, value); }
  uint16_t getResponseBuffer(uint8_t index) { return index < 64 ? values_[index] : 0xFFFF; }
  void clearResponseBuffer() {
    for (int i = 0; i < 64; i++) values_[i] = 0;
  }

private:
  uint16_t check(const uint8_t *data, int count) {
    uint16_t crc = 0xFFFF;
    for (int i = 0; i < count; i++) {
      crc ^= data[i];
      for (int bit = 0; bit < 8; bit++) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
    }
    return crc;
  }
  uint8_t ask(uint8_t function, uint16_t address, uint16_t value) {
    uint8_t data[133];
    data[0] = slave_;
    data[1] = function;
    data[2] = address >> 8;
    data[3] = address & 0xFF;
    data[4] = value >> 8;
    data[5] = value & 0xFF;
    uint16_t crc = check(data, 6);
    data[6] = crc & 0xFF;
    data[7] = crc >> 8;
    while (port_->available()) port_->read();
    if (before_) before_();
    port_->write(data, 8);
    port_->flush();
    if (after_) after_();

    int have = 0, need = 5;
    unsigned long begun = millis();
    while (have < need) {
      if (millis() - begun > 1000) return ku8MBResponseTimedOut;
      if (!port_->available()) {
        delay(1);
        continue;
      }
      int value = port_->read();
      if (have == 0 && value != slave_) continue;
      data[have++] = value;
      if (have == 3) need = (data[1] & 0x80) ? 5 : data[1] == 6 ? 8 : 5 + data[2];
      if (need > 133) return ku8MBInvalidCRC;
    }
    if (check(data, need - 2) != (data[need - 2] | (data[need - 1] << 8))) return ku8MBInvalidCRC;
    if (data[1] & 0x80) return data[2];
    if (function != 6)
      for (int i = 0; i < data[2] / 2 && i < 64; i++) values_[i] = (data[3 + 2 * i] << 8) | data[4 + 2 * i];
    return ku8MBSuccess;
  }

  uint8_t slave_ = 1;
  Stream *port_ = nullptr;
  void (*before_)() = nullptr;
  void (*after_)() = nullptr;
  uint16_t values_[64];
};
