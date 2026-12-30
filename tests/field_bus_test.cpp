// SPDX-License-Identifier: GPL-3.0-or-later
// Modbus over RS-485, and CAN.
#include "station.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("a board asks a sensor over RS-485 with Modbus", "[modbus]") {
  test::Station s;
  // MAX485: VCC GND DI DE RE RO A B. The sensor: VCC GND A B.
  s.add("max485", {1, 0, 10, 11, 11, 12, 13, 14});
  const std::size_t sensor = s.add("modbussensor", {20, 0, 13, 14}, {7}); // it needs 5 V
  s.program("#include <ModbusMaster.h>\nModbusMaster node;\nvoid before() { digitalWrite(4, HIGH); }\nvoid after() { digitalWrite(4, LOW); }",
            "pinMode(4, OUTPUT); Serial2.begin(9600, SERIAL_8N1, 16, 17); node.begin(7, Serial2); node.preTransmission(before); node.postTransmission(after);",
            "uint8_t state = node.readHoldingRegisters(0, 2); Serial.println();\n"
            "Serial.print(state); Serial.print(' '); Serial.print(node.getResponseBuffer(0) / 10.0); Serial.print(' '); Serial.print(node.getResponseBuffer(1) / 10.0);\n"
            "Serial.print(' '); Serial.println(node.readHoldingRegisters(9, 1)); delay(200);",
            {{17, 10}, {4, 11}, {16, 12}, {-4, 20}});
  s.feel(sensor, 0, 23.5);
  s.feel(sensor, 1, 61);
  CHECK(s.numbers() == std::vector<double>{0, 23.5, 61, 2});
}

TEST_CASE("two boards send frames over CAN", "[can]") {
  test::Bench b;
  // VCC GND SCK MISO MOSI CS INT CANH CANL
  b.part("mcp2515", {1, 0, 10, 11, 12, 13, io::Circuit::kOpen, 30, 31});
  b.part("mcp2515", {1, 0, 20, 21, 22, 23, io::Circuit::kOpen, 30, 31});
  const std::string start = "#include <mcp2515.h>\nMCP2515 can(5);\nvoid setup() { Serial.begin(2000000); Serial.println(can.reset()); can.setBitrate(CAN_500KBPS); can.setNormalMode();\n";
  const io::ItemId a = b.board(start + "delay(20); can_frame f; f.can_id = 0x123; f.can_dlc = 2; f.data[0] = 42; f.data[1] = 7; can.sendMessage(&f); delay(10); Serial.println(can.checkError()); }\nvoid loop() {}",
                               {{-1, 0}, {-2, 1}, {18, 10}, {19, 11}, {23, 12}, {5, 13}});
  const io::ItemId c = b.board(start + "}\nvoid loop() { can_frame f; if (can.readMessage(&f) == MCP2515::ERROR_OK) { Serial.print(f.can_id, HEX); Serial.print(' '); Serial.print(f.data[0]); Serial.print(' '); Serial.println(f.data[1]); } delay(2); }",
                               {{-1, 0}, {-2, 1}, {18, 20}, {19, 21}, {23, 22}, {5, 23}});
  b.start();
  b.run(0.2);
  for (const io::ItemId id : {a, c})
    if (const auto &error = b.boards.machine(id)->error()) FAIL("line " << error->line << ": " << error->text);
  CHECK(b.output(a) == "0\r\n0\r\n");
  CHECK(b.output(c) == "0\r\n123 42 7\r\n");
}

TEST_CASE("a board gets an address over a cable with a W5500", "[ethernet]") {
  test::Station s;
  s.add("w5500", {1, 0, 10, 11, 12, 13});
  s.part("router", {}, {}, 1.0); // switched on
  s.program("#include <Ethernet.h>\nbyte mac[] = {2, 0, 0, 0, 0, 1};", "Ethernet.init(5);",
            "int ok = Ethernet.begin(mac); Serial.println(); Serial.print(ok); Serial.print(' '); Serial.println(Ethernet.linkStatus()); delay(100);",
            {{18, 10}, {19, 11}, {23, 12}, {5, 13}});
  CHECK(s.numbers() == std::vector<double>{1, 1});
}

TEST_CASE("the CAN controller of the ESP32 talks with an MCP2515", "[can]") {
  test::Bench b;
  // SN65HVD230: VCC GND CTX CRX CANH CANL
  b.part("sn65hvd230", {1, 0, 10, 11, 30, 31});
  b.part("mcp2515", {2, 0, 20, 21, 22, 23, io::Circuit::kOpen, 30, 31});
  const io::ItemId a = b.board(
      "#include <driver/twai.h>\n"
      "void setup() { Serial.begin(2000000);\n"
      "twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(GPIO_NUM_5, GPIO_NUM_4, TWAI_MODE_NORMAL);\n"
      "twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS(); twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();\n"
      "twai_driver_install(&g, &t, &f); twai_start(); delay(50);\n"
      "twai_message_t m; m.identifier = 0x123; m.data_length_code = 2; m.data[0] = 42; m.data[1] = 7;\n"
      "Serial.println(twai_transmit(&m, pdMS_TO_TICKS(100))); }\n"
      "void loop() { twai_message_t m; if (twai_receive(&m, 10) == ESP_OK) { Serial.print(m.identifier, HEX); Serial.print(' '); Serial.println(m.data[0]); } }",
      {{-1, 0}, {-2, 1}, {5, 10}, {4, 11}});
  const io::ItemId c = b.board(
      "#include <mcp2515.h>\nMCP2515 can(5);\n"
      "void setup() { Serial.begin(2000000); can.reset(); can.setBitrate(CAN_500KBPS); can.setNormalMode(); }\n"
      "void loop() { can_frame f; if (can.readMessage(&f) == MCP2515::ERROR_OK) { Serial.print(f.can_id, HEX); Serial.print(' '); Serial.println(f.data[0]);\n"
      "f.can_id = 0x45; f.data[0]++; can.sendMessage(&f); } delay(2); }",
      {{-1, 0}, {-2, 2}, {18, 20}, {19, 21}, {23, 22}, {5, 23}});
  b.start();
  b.run(0.4);
  for (const io::ItemId id : {a, c})
    if (const auto &error = b.boards.machine(id)->error()) FAIL("line " << error->line << ": " << error->text);
  CHECK(b.output(c) == "123 42\r\n");
  CHECK(b.output(a) == "0\r\n45 43\r\n");
}
