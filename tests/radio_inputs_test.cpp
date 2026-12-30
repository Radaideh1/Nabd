// SPDX-License-Identifier: GPL-3.0-or-later
// A reader for RFID cards, a receiver for satellites and one for a remote control.
#include "station.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;

TEST_CASE("an MFRC522 reads a card once, and writes a block of it", "[rfid]") {
  test::Station s;
  // VCC GND RST SCK MISO MOSI SDA
  const std::size_t reader = s.add("mfrc522", {1, 0, 10, 11, 12, 13, 14});
  s.program("#include <SPI.h>\n#include <MFRC522.h>\nMFRC522 r(5, 22);", "SPI.begin(); r.PCD_Init();",
            "if (!r.PICC_IsNewCardPresent() || !r.PICC_ReadCardSerial()) { delay(20); return; }\n"
            "Serial.println();\n"
            "for (int i = 0; i < r.uid.size; i++) { Serial.print(r.uid.uidByte[i]); Serial.print(' '); }\n"
            "MFRC522::MIFARE_Key key; for (int i = 0; i < 6; i++) key.keyByte[i] = 0xFF;\n"
            "byte data[18]; byte size = 18;\n"
            "int state = r.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, 4, &key, &r.uid);\n"
            "if (state == MFRC522::STATUS_OK && r.MIFARE_Read(4, data, &size) == MFRC522::STATUS_OK) Serial.print(data[0]); else Serial.print(-1);\n"
            "data[0]++; r.MIFARE_Write(4, data, 16); r.PICC_HaltA(); r.PCD_StopCrypto1(); Serial.println();",
            {{22, 10}, {18, 11}, {19, 12}, {23, 13}, {5, 14}});
  s.run(0.3);
  CHECK(s.output(s.esp) == ""); // no card
  s.feel(reader, 0, 1);
  const std::vector<double> first = s.numbers();
  REQUIRE(first.size() == 5);
  CHECK(first[4] == 0);
  s.run(0.5);
  CHECK(s.output(s.esp) == ""); // it stays halted while it lies there
  s.feel(reader, 0, 0);
  s.run(0.2);
  s.feel(reader, 0, 1);
  const std::vector<double> again = s.numbers();
  REQUIRE(again.size() == 5);
  CHECK(again[0] == first[0]);
  CHECK(again[4] == 1); // what was written stays on the card
}

TEST_CASE("a GPS receiver tells the position that was chosen", "[gnss]") {
  test::Station s;
  const std::size_t gps = s.add("neo6m", {1, 0, 10, 11}, {31.9539, -35.9106, 800});
  s.program("#include <TinyGPSPlus.h>\nTinyGPSPlus gps;", "Serial2.begin(9600, SERIAL_8N1, 16, 17);",
            "while (Serial2.available()) if (gps.encode(Serial2.read()) && gps.location.isUpdated()) {\n"
            "Serial.print(gps.location.lat(), 4); Serial.print(' '); Serial.print(gps.location.lng(), 4); Serial.print(' ');\n"
            "Serial.print(gps.altitude.meters()); Serial.print(' '); Serial.print(gps.satellites.value()); Serial.print(' '); Serial.println(gps.date.year()); }",
            {{16, 11}, {17, 10}});
  s.feel(gps, 0, 0); // no satellites
  s.run(2.5);
  CHECK(s.output(s.esp) == "");
  s.feel(gps, 0, 8);
  const std::vector<double> at = s.numbers();
  REQUIRE(at.size() == 5);
  CHECK(at[0] == Approx(31.9539).margin(0.0002));
  CHECK(at[1] == Approx(-35.9106).margin(0.0002));
  CHECK(at[2] == Approx(800).margin(0.1));
  CHECK(at[3] == 8);
  CHECK(at[4] == 2027);
}

TEST_CASE("a key of the remote arrives as its code", "[infrared]") {
  test::Station s;
  const std::size_t ir = s.add("irreceiver", {1, 0, 10});
  s.program("#include <IRremote.hpp>", "IrReceiver.begin(4);",
            "if (IrReceiver.decode()) { Serial.println(); Serial.print(IrReceiver.decodedIRData.address); Serial.print(' '); Serial.println(IrReceiver.decodedIRData.command); IrReceiver.resume(); }",
            {{4, 10}});
  s.run(0.2);
  CHECK(s.output(s.esp) == "");
  s.feel(ir, 0, 2); // the second key, "1"
  CHECK(s.numbers() == std::vector<double>{0, 12});
  s.feel(ir, 0, 0);
  s.run(0.2);
  s.feel(ir, 0, 12); // "+"
  CHECK(s.numbers() == std::vector<double>{0, 21});
}
