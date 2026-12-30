// SPDX-License-Identifier: GPL-3.0-or-later
// LoRa with the names of RadioLib, for SX1276 (SX1278, RFM95) and SX1262.
#include <SPI.h>
#include <LoRa.h>

#define RADIOLIB_ERR_NONE 0
#define RADIOLIB_ERR_UNKNOWN -1
#define RADIOLIB_ERR_CHIP_NOT_FOUND -2
#define RADIOLIB_ERR_PACKET_TOO_LONG -4
#define RADIOLIB_ERR_RX_TIMEOUT -6
#define RADIOLIB_NC -1

// The pins of a radio: NSS, DIO0 or DIO1, RST, and BUSY of the SX1262.
class Module {
public:
  Module(int cs, int irq, int rst, int busy = -1) : _cs(cs), _irq(irq), _rst(rst), _busy(busy) { }
  int _cs, _irq, _rst, _busy;
};

class SX1276 {
public:
  SX1276(Module *module) : irq_(module->_irq) { chip_.setPins(module->_cs, module->_rst, module->_irq); }

  int begin(float freq = 434.0, float bw = 125.0, int sf = 9, int cr = 7, int syncWord = 0x12, int power = 10, int preambleLength = 8) {
    if (!chip_.begin(freq * 1000000)) return RADIOLIB_ERR_CHIP_NOT_FOUND;
    chip_.setSignalBandwidth(bw * 1000);
    chip_.setSpreadingFactor(sf);
    chip_.setCodingRate4(cr);
    chip_.setSyncWord(syncWord);
    chip_.setTxPower(power);
    chip_.setPreambleLength(preambleLength);
    symbol_ = (1 << sf) / bw;
    return RADIOLIB_ERR_NONE;
  }
  int startTransmit(const String &text) {
    if (text.length() > 255) return RADIOLIB_ERR_PACKET_TOO_LONG;
    chip_.beginPacket();
    chip_.print(text);
    chip_.endPacket(true);
    return RADIOLIB_ERR_NONE;
  }
  int transmit(const String &text) {
    if (text.length() > 255) return RADIOLIB_ERR_PACKET_TOO_LONG;
    chip_.beginPacket();
    chip_.print(text);
    chip_.endPacket();
    return RADIOLIB_ERR_NONE;
  }
  int startReceive() {
    chip_.receive();
    return RADIOLIB_ERR_NONE;
  }
  int receive(String &text) {
    unsigned long begun = millis();
    while (millis() - begun < 100 * symbol_ + 1000) {
      if (chip_.parsePacket()) {
        text = chip_.readString();
        return RADIOLIB_ERR_NONE;
      }
      delay(1);
    }
    return RADIOLIB_ERR_RX_TIMEOUT;
  }
  int readData(String &text) {
    if (!chip_.parsePacket()) return RADIOLIB_ERR_RX_TIMEOUT;
    text = chip_.readString();
    return RADIOLIB_ERR_NONE;
  }
  float getRSSI() { return chip_.packetRssi(); }
  float getSNR() { return chip_.packetSnr(); }
  int setFrequency(float freq) { chip_.setFrequency(freq * 1000000); return RADIOLIB_ERR_NONE; }
  int setSpreadingFactor(int sf) { chip_.setSpreadingFactor(sf); return RADIOLIB_ERR_NONE; }
  int setBandwidth(float bw) { chip_.setSignalBandwidth(bw * 1000); return RADIOLIB_ERR_NONE; }
  int setSyncWord(int value) { chip_.setSyncWord(value); return RADIOLIB_ERR_NONE; }
  int setOutputPower(int power) { chip_.setTxPower(power); return RADIOLIB_ERR_NONE; }
  void setPacketReceivedAction(void (*function)()) {
    pinMode(irq_, INPUT);
    attachInterrupt(digitalPinToInterrupt(irq_), function, RISING);
  }
  void setDio0Action(void (*function)(), int direction = RISING) { setPacketReceivedAction(function); }
  int standby() { chip_.idle(); return RADIOLIB_ERR_NONE; }
  int sleep() { chip_.sleep(); return RADIOLIB_ERR_NONE; }

private:
  LoRaClass chip_;
  int irq_;
  float symbol_ = 4; // milliseconds
};
typedef SX1276 SX1278;
typedef SX1276 RFM95;

class SX1262 {
public:
  SX1262(Module *module) : cs_(module->_cs), irq_(module->_irq), rst_(module->_rst), busy_(module->_busy) { }

  int begin(float freq = 434.0, float bw = 125.0, int sf = 9, int cr = 7, int syncWord = 0x12, int power = 10, int preambleLength = 8) {
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    pinMode(irq_, INPUT);
    if (busy_ >= 0) pinMode(busy_, INPUT);
    if (rst_ >= 0) {
      pinMode(rst_, OUTPUT);
      digitalWrite(rst_, LOW);
      delay(2);
      digitalWrite(rst_, HIGH);
      delay(5);
    }
    SPI.begin();
    uint8_t ask[4] = {0x12, 0, 0, 0};
    exchange(ask, 4);
    if (ask[1] == 0x00 || ask[1] == 0xFF) return RADIOLIB_ERR_CHIP_NOT_FOUND;
    standby();
    command(0x8A, 1); // packets of LoRa
    sf_ = sf;
    bw_ = bw;
    cr_ = cr;
    preamble_ = preambleLength;
    setFrequency(freq);
    modulation();
    setSyncWord(syncWord);
    setOutputPower(power);
    uint8_t wire[9] = {0x08, 0x02, 0x03, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00};
    exchange(wire, 9);
    return RADIOLIB_ERR_NONE;
  }
  int startTransmit(const String &text) {
    int size = text.length();
    if (size > 255) return RADIOLIB_ERR_PACKET_TOO_LONG;
    standby();
    select();
    SPI.transfer(0x0E);
    SPI.transfer(0);
    for (int i = 0; i < size; i++) SPI.transfer(text[i]);
    release();
    packet(size);
    clear();
    command(0x83, 0, 0, 0);
    return RADIOLIB_ERR_NONE;
  }
  int transmit(const String &text) {
    int state = startTransmit(text);
    if (state != RADIOLIB_ERR_NONE) return state;
    while ((flags() & 0x01) == 0) delay(1);
    clear();
    return RADIOLIB_ERR_NONE;
  }
  int startReceive() {
    standby();
    packet(255);
    clear();
    command(0x82, 0xFF, 0xFF, 0xFF);
    return RADIOLIB_ERR_NONE;
  }
  int receive(String &text) {
    startReceive();
    unsigned long begun = millis();
    unsigned long most = 100 * (1 << sf_) / bw_ + 1000;
    while ((flags() & 0x02) == 0) {
      if (millis() - begun > most) {
        standby();
        return RADIOLIB_ERR_RX_TIMEOUT;
      }
      delay(1);
    }
    return readData(text);
  }
  int readData(String &text) {
    uint8_t status[4] = {0x13, 0, 0, 0};
    exchange(status, 4);
    uint8_t quality[4] = {0x14, 0, 0, 0};
    exchange(quality, 4);
    rssi_ = -quality[2] / 2.0;
    snr_ = ((int8_t)quality[3]) / 4.0;
    text = "";
    select();
    SPI.transfer(0x1E);
    SPI.transfer(status[3]);
    SPI.transfer(0);
    for (int i = 0; i < status[2]; i++) text += (char)SPI.transfer(0);
    release();
    clear();
    return RADIOLIB_ERR_NONE;
  }
  float getRSSI() { return rssi_; }
  float getSNR() { return snr_; }

  int setFrequency(float freq) {
    uint32_t steps = (uint32_t)(freq * 1048576.0);
    select();
    SPI.transfer(0x86);
    SPI.transfer(steps >> 24);
    SPI.transfer(steps >> 16);
    SPI.transfer(steps >> 8);
    SPI.transfer(steps);
    release();
    return RADIOLIB_ERR_NONE;
  }
  int setSpreadingFactor(int sf) { sf_ = sf; modulation(); return RADIOLIB_ERR_NONE; }
  int setBandwidth(float bw) { bw_ = bw; modulation(); return RADIOLIB_ERR_NONE; }
  int setCodingRate(int cr) { cr_ = cr; modulation(); return RADIOLIB_ERR_NONE; }
  int setSyncWord(int value) {
    uint8_t data[5] = {0x0D, 0x07, 0x40, (value & 0xF0) | 0x04, ((value & 0x0F) << 4) | 0x04};
    exchange(data, 5);
    return RADIOLIB_ERR_NONE;
  }
  int setOutputPower(int power) { command(0x8E, power, 0x04); return RADIOLIB_ERR_NONE; }
  void setPacketReceivedAction(void (*function)()) { attachInterrupt(digitalPinToInterrupt(irq_), function, RISING); }
  void setDio1Action(void (*function)()) { setPacketReceivedAction(function); }
  int standby() { command(0x80, 0); return RADIOLIB_ERR_NONE; }

private:
  void select() {
    SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
  }
  void release() {
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
  }
  void exchange(uint8_t *data, int count) {
    select();
    for (int i = 0; i < count; i++) data[i] = SPI.transfer(data[i]);
    release();
  }
  void command(int what, int a = -1, int b = -1, int c = -1) {
    select();
    SPI.transfer(what);
    if (a >= 0) SPI.transfer(a);
    if (b >= 0) SPI.transfer(b);
    if (c >= 0) SPI.transfer(c);
    release();
  }
  int flags() {
    uint8_t data[4] = {0x12, 0, 0, 0};
    exchange(data, 4);
    return (data[2] << 8) | data[3];
  }
  void clear() { command(0x02, 0xFF, 0xFF); }
  void packet(int size) {
    uint8_t data[7] = {0x8C, preamble_ >> 8, preamble_ & 0xFF, 0, size, 0, 0};
    exchange(data, 7);
  }
  void modulation() {
    const float widths[10] = {7.8, 10.4, 15.6, 20.8, 31.25, 41.7, 62.5, 125.0, 250.0, 500.0};
    const uint8_t codes[10] = {0x00, 0x08, 0x01, 0x09, 0x02, 0x0A, 0x03, 0x04, 0x05, 0x06};
    int i = 0;
    while (i < 9 && bw_ > widths[i] + 0.01) i++;
    uint8_t data[5] = {0x8B, sf_, codes[i], cr_ - 4, (1 << sf_) / bw_ > 16 ? 1 : 0};
    exchange(data, 5);
  }

  int cs_, irq_, rst_, busy_;
  int sf_ = 9, cr_ = 7, preamble_ = 8;
  float bw_ = 125.0, rssi_ = 0, snr_ = 0;
};
