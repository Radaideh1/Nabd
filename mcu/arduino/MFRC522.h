// SPDX-License-Identifier: GPL-3.0-or-later
// RFID cards of MIFARE Classic with an MFRC522, over SPI.
#include <SPI.h>

struct __CardUid {
  byte size = 0;
  byte uidByte[10];
  byte sak = 0;
};
struct __CardKey {
  byte keyByte[6];
};

class MFRC522 {
public:
  typedef __CardUid Uid;
  typedef __CardKey MIFARE_Key;
  enum StatusCode { STATUS_OK, STATUS_ERROR, STATUS_COLLISION, STATUS_TIMEOUT };
  enum PICC_Command { PICC_CMD_MF_AUTH_KEY_A = 0x60, PICC_CMD_MF_AUTH_KEY_B = 0x61 };

  Uid uid;

  MFRC522(int ss = 5, int rst = -1) : ss_(ss), rst_(rst) { }

  void PCD_Init() {
    pinMode(ss_, OUTPUT);
    digitalWrite(ss_, HIGH);
    if (rst_ >= 0) {
      pinMode(rst_, OUTPUT);
      digitalWrite(rst_, LOW);
      delay(1);
      digitalWrite(rst_, HIGH);
      delay(1);
    }
    SPI.begin();
    writeRegister(0x01, 0x0F);
    writeRegister(0x14, 0x03);
  }
  void PCD_DumpVersionToSerial() {
    Serial.print("MFRC522 version 0x");
    Serial.println(readRegister(0x37), HEX);
  }

  bool PICC_IsNewCardPresent() {
    byte ask[1] = {0x26};
    byte answer[2];
    byte size = 2;
    return talk(ask, 1, answer, &size) == STATUS_OK;
  }
  bool PICC_ReadCardSerial() {
    byte ask[2] = {0x93, 0x20};
    byte answer[5];
    byte size = 5;
    if (talk(ask, 2, answer, &size) != STATUS_OK) return false;
    byte choose[7] = {0x93, 0x70, answer[0], answer[1], answer[2], answer[3], answer[4]};
    byte sak[1];
    byte one = 1;
    if (talk(choose, 7, sak, &one) != STATUS_OK) return false;
    uid.size = 4;
    for (int i = 0; i < 4; i++) uid.uidByte[i] = answer[i];
    uid.sak = sak[0];
    return true;
  }
  StatusCode PCD_Authenticate(byte command, byte block, MIFARE_Key *key, Uid *card) {
    writeRegister(0x04, 0x7F);
    writeRegister(0x0A, 0x80);
    writeRegister(0x09, command);
    writeRegister(0x09, block);
    for (int i = 0; i < 6; i++) writeRegister(0x09, key->keyByte[i]);
    for (int i = 0; i < 4; i++) writeRegister(0x09, card->uidByte[i]);
    writeRegister(0x01, 0x0E);
    return (readRegister(0x04) & 0x10) ? STATUS_OK : STATUS_TIMEOUT;
  }
  StatusCode MIFARE_Read(byte block, byte *buffer, byte *size) {
    if (*size < 16) return STATUS_ERROR;
    byte ask[2] = {0x30, block};
    return talk(ask, 2, buffer, size);
  }
  StatusCode MIFARE_Write(byte block, byte *buffer, byte size) {
    if (size < 16) return STATUS_ERROR;
    byte ask[2] = {0xA0, block};
    byte answer[1];
    byte one = 1;
    StatusCode state = talk(ask, 2, answer, &one);
    if (state != STATUS_OK) return state;
    one = 1;
    return talk(buffer, 16, answer, &one);
  }
  void PICC_HaltA() {
    byte ask[2] = {0x50, 0x00};
    byte none[1];
    byte zero = 0;
    talk(ask, 2, none, &zero);
  }
  void PCD_StopCrypto1() { writeRegister(0x08, readRegister(0x08) & 0xF7); }
  const char *GetStatusCodeName(StatusCode code) { return code == STATUS_OK ? "Success." : code == STATUS_TIMEOUT ? "Timeout in communication." : "Error in communication."; }

private:
  StatusCode talk(byte *out, int count, byte *in, byte *size) {
    writeRegister(0x01, 0x00);
    writeRegister(0x04, 0x7F);
    writeRegister(0x0A, 0x80);
    for (int i = 0; i < count; i++) writeRegister(0x09, out[i]);
    writeRegister(0x01, 0x0C);
    writeRegister(0x0D, 0x80);
    if ((readRegister(0x04) & 0x20) == 0) return STATUS_TIMEOUT;
    int have = readRegister(0x0A);
    if (have > *size) have = *size;
    for (int i = 0; i < have; i++) in[i] = readRegister(0x09);
    *size = have;
    return STATUS_OK;
  }
  int readRegister(int address) { return transferRegister(0x80 | (address << 1), 0); }
  void writeRegister(int address, int value) { transferRegister(address << 1, value); }
  int transferRegister(int first, int value) {
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(ss_, LOW);
    SPI.transfer(first);
    int got = SPI.transfer(value);
    digitalWrite(ss_, HIGH);
    SPI.endTransaction();
    return got;
  }
  int ss_, rst_;
};
