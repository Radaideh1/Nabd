// SPDX-License-Identifier: GPL-3.0-or-later
// CAN with an MCP2515 over SPI, with a crystal of 8 MHz.
#include <SPI.h>

#define CAN_EFF_FLAG 0x80000000UL
#define CAN_SFF_MASK 0x000007FFUL
#define CAN_EFF_MASK 0x1FFFFFFFUL
#define MCP_8MHZ 8

enum CAN_SPEED { CAN_125KBPS, CAN_250KBPS, CAN_500KBPS };

struct can_frame {
  uint32_t can_id;
  uint8_t can_dlc;
  uint8_t data[8];
};

class MCP2515 {
public:
  enum ERROR { ERROR_OK, ERROR_FAIL, ERROR_ALLTXBUSY, ERROR_FAILINIT, ERROR_FAILTX, ERROR_NOMSG };

  MCP2515(int cs) : cs_(cs) { }

  ERROR reset() {
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    SPI.begin();
    select();
    SPI.transfer(0xC0);
    release();
    delay(10);
    return readRegister(0x0E) == 0x80 ? ERROR_OK : ERROR_FAILINIT;
  }
  ERROR setBitrate(CAN_SPEED speed, int crystal = MCP_8MHZ) {
    writeRegister(0x2A, speed == CAN_125KBPS ? 0x01 : 0x00);
    writeRegister(0x29, speed == CAN_500KBPS ? 0x90 : 0xB1);
    writeRegister(0x28, speed == CAN_500KBPS ? 0x82 : 0x85);
    return ERROR_OK;
  }
  ERROR setNormalMode() { writeRegister(0x0F, 0x00); return ERROR_OK; }
  ERROR setLoopbackMode() { writeRegister(0x0F, 0x40); return ERROR_OK; }
  ERROR setConfigMode() { writeRegister(0x0F, 0x80); return ERROR_OK; }

  ERROR sendMessage(const can_frame *frame) {
    if (frame->can_dlc > 8) return ERROR_FAILTX;
    if (readRegister(0x30) & 0x08) return ERROR_ALLTXBUSY;
    uint32_t id = frame->can_id;
    select();
    SPI.transfer(0x02);
    SPI.transfer(0x31);
    if (id & CAN_EFF_FLAG) {
      SPI.transfer(id >> 21);
      SPI.transfer(((id >> 13) & 0xE0) | 0x08 | ((id >> 16) & 3));
      SPI.transfer(id >> 8);
      SPI.transfer(id);
    } else {
      SPI.transfer(id >> 3);
      SPI.transfer((id << 5) & 0xE0);
      SPI.transfer(0);
      SPI.transfer(0);
    }
    SPI.transfer(frame->can_dlc);
    for (int i = 0; i < 8; i++) SPI.transfer(i < frame->can_dlc ? frame->data[i] : 0);
    release();
    writeRegister(0x2C, readRegister(0x2C) & 0xFB);
    writeRegister(0x30, 0x08);
    return ERROR_OK;
  }
  ERROR readMessage(can_frame *frame) {
    int flags = readRegister(0x2C);
    if ((flags & 3) == 0) return ERROR_NOMSG;
    int bit = (flags & 1) ? 1 : 2;
    uint8_t data[13];
    select();
    SPI.transfer(0x03);
    SPI.transfer(bit == 1 ? 0x61 : 0x71);
    for (int i = 0; i < 13; i++) data[i] = SPI.transfer(0);
    release();
    uint32_t id = ((uint32_t)data[0] << 3) | (data[1] >> 5);
    if (data[1] & 0x08) {
      id = (id << 2) | (data[1] & 3);
      id = (id << 8) | data[2];
      id = (id << 8) | data[3];
      id |= CAN_EFF_FLAG;
    }
    frame->can_id = id;
    frame->can_dlc = data[4] & 15;
    for (int i = 0; i < 8; i++) frame->data[i] = data[5 + i];
    select();
    SPI.transfer(0x05);
    SPI.transfer(0x2C);
    SPI.transfer(bit);
    SPI.transfer(0);
    release();
    return ERROR_OK;
  }
  bool checkReceive() { return (readRegister(0x2C) & 3) != 0; }
  bool checkError() { return (readRegister(0x30) & 0x10) != 0; }

private:
  void select() {
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
  }
  void release() {
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
  }
  int readRegister(int address) {
    select();
    SPI.transfer(0x03);
    SPI.transfer(address);
    int value = SPI.transfer(0);
    release();
    return value;
  }
  void writeRegister(int address, int value) {
    select();
    SPI.transfer(0x02);
    SPI.transfer(address);
    SPI.transfer(value);
    release();
  }
  int cs_;
};
