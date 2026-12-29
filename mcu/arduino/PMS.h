// SPDX-License-Identifier: GPL-3.0-or-later
// Dust from a PMS5003 or one of its family, over a serial port with 9600 baud.
#include <HardwareSerial.h>

class PMS {
public:
  static const uint16_t SINGLE_RESPONSE_TIME = 1000;
  static const uint16_t TOTAL_RESPONSE_TIME = 10000;
  static const uint16_t STEADY_RESPONSE_TIME = 30000;
  static const uint16_t BAUD_RATE = 9600;

  struct DATA {
    uint16_t PM_SP_UG_1_0, PM_SP_UG_2_5, PM_SP_UG_10_0; // in the air of a factory
    uint16_t PM_AE_UG_1_0, PM_AE_UG_2_5, PM_AE_UG_10_0; // in usual air
  };

  PMS(Stream &port) { port_ = &port; }
  void sleep() { send(0xE4, 0); }
  void wakeUp() { send(0xE4, 1); }
  void activeMode() { send(0xE1, 1); }
  void passiveMode() { send(0xE1, 0); }
  void requestRead() { send(0xE2, 0); }

  bool read(DATA &data) {
    while (port_->available()) {
      byte next = port_->read();
      if (count_ == 0 && next != 0x42) continue;
      if (count_ == 1 && next != 0x4D) {
        count_ = 0;
        continue;
      }
      frame_[count_++] = next;
      if (count_ == 4 && both(2) != 28) count_ = 0; // an answer to a command
      if (count_ < 32) continue;
      count_ = 0;
      int sum = 0;
      for (int i = 0; i < 30; i++) sum += frame_[i];
      if (sum != both(30)) continue;
      data.PM_SP_UG_1_0 = both(4);
      data.PM_SP_UG_2_5 = both(6);
      data.PM_SP_UG_10_0 = both(8);
      data.PM_AE_UG_1_0 = both(10);
      data.PM_AE_UG_2_5 = both(12);
      data.PM_AE_UG_10_0 = both(14);
      return true;
    }
    return false;
  }
  bool readUntil(DATA &data, uint16_t timeout = 1000) {
    unsigned long start = millis();
    do {
      if (read(data)) return true;
      delay(1);
    } while (millis() - start < timeout);
    return false;
  }

private:
  int both(int at) { return frame_[at] << 8 | frame_[at + 1]; }
  void send(byte command, byte value) {
    byte message[7] = {0x42, 0x4D, command, 0, value, 0, 0};
    int sum = 0x42 + 0x4D + command + value;
    message[5] = sum >> 8;
    message[6] = sum;
    for (int i = 0; i < 7; i++) port_->write(message[i]);
  }
  Stream *port_;
  byte frame_[32];
  int count_ = 0;
};
