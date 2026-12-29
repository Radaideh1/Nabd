// SPDX-License-Identifier: GPL-3.0-or-later
// Carbon dioxide from an MH-Z19 or MH-Z19B, over a serial port with 9600 baud.
#include <HardwareSerial.h>

#define RESULT_NULL 0
#define RESULT_OK 1
#define RESULT_TIMEOUT 2
#define RESULT_MATCH 3
#define RESULT_CRC 4
#define RESULT_FILTER 5

class MHZ19 {
public:
  MHZ19() { }
  byte errorCode = 0;

  void begin(Stream &port) {
    port_ = &port;
    ask(0xA0, 0, 0);
  }
  int getCO2(bool isunLimited = true, bool force = true) {
    if (force) ask(isunLimited ? 0x85 : 0x86, 0, 0);
    if (errorCode != RESULT_OK) return 0;
    int at = answer_[1] == 0x85 ? 4 : 2;
    return answer_[at] << 8 | answer_[at + 1];
  }
  float getTemperature(bool force = true) {
    if (!ask(0x85, 0, 0)) return -273.15;
    return (int16_t)(answer_[2] << 8 | answer_[3]) / 100.0;
  }
  byte getAccuracy(bool force = true) { return ask(0x86, 0, 0) ? answer_[5] : 0; }
  void getVersion(char *to) {
    ask(0xA0, 0, 0);
    for (int i = 0; i < 4; i++) to[i] = errorCode == RESULT_OK ? answer_[2 + i] : 0;
  }
  int getRange() { return ask(0x9B, 0, 0) ? answer_[4] << 8 | answer_[5] : 0; }
  bool getABC() { return ask(0x7D, 0, 0) && answer_[7] == 1; }
  void setRange(int range = 2000) {
    send(0x99, 0, range);
    receive(0x99);
  }
  void autoCalibration(bool on = true, byte period = 24) { ask(0x79, on ? 0xA0 : 0, 0); }
  void calibrate() { send(0x87, 0, 0); }
  void calibrateZero() { calibrate(); }
  void recoveryReset() { send(0x78, 0, 0); }
  void printCommunication(bool decimal = true, bool all = true) { }

private:
  bool ask(byte command, byte first, int last) {
    send(command, first, last);
    return receive(command);
  }
  void send(byte command, byte first, int last) {
    while (port_->available()) port_->read(); // what is left of an answer that came too late
    byte message[9] = {0xFF, 0x01, command, first, 0, 0, (byte)(last >> 8), (byte)last, 0};
    message[8] = sum(message);
    for (int i = 0; i < 9; i++) port_->write(message[i]);
    port_->flush();
  }
  bool receive(byte command) {
    unsigned long start = millis();
    while (port_->available() < 9) {
      if (millis() - start >= 500) return fail(RESULT_TIMEOUT);
      delay(1);
    }
    for (int i = 0; i < 9; i++) answer_[i] = port_->read();
    if (answer_[0] != 0xFF || answer_[1] != command) return fail(RESULT_MATCH);
    if (answer_[8] != sum(answer_)) return fail(RESULT_CRC);
    errorCode = RESULT_OK;
    return true;
  }
  bool fail(byte why) {
    errorCode = why;
    return false;
  }
  byte sum(byte *message) {
    byte all = 0;
    for (int i = 1; i < 8; i++) all += message[i];
    return 255 - all + 1;
  }
  Stream *port_;
  byte answer_[9];
};
