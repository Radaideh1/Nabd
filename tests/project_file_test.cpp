// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"
#include "io/project_file.h"

#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Matchers::ContainsSubstring;
using io::Document;
using io::WireEnd;
using test::registry;

namespace {

// Something of everything, with unusual values.
Document example() {
  Document doc;
  doc.components[2] = {.type = "switch", .position = {-10, 5}, .rotation = 3, .params = {.initial = core::Logic::One}};
  doc.components[3] = {.type = "nand", .position = {0, -1000}, .rotation = 0, .params = {.inputs = 8, .delay = 7}};
  doc.components[5] = {.type = "clock", .position = {4, 4}, .rotation = 1, .params = {.halfPeriod = 123}};
  doc.components[6] = {.type = "switch", .position = {9, 9}, .rotation = 2, .params = {.initial = core::Logic::Z}};
  doc.junctions[7] = {{1, 2}};
  doc.wires[8] = {WireEnd::ofPin(2, 0), WireEnd::ofJunction(7), {{1, 1}, {-3, 1}}};
  doc.wires[10] = {WireEnd::ofJunction(7), WireEnd::ofPin(3, 6), {}};
  doc.wires[11] = {WireEnd::ofPin(5, 0), WireEnd::ofJunction(7), {}};
  doc.components[12] = {.type = "rom", .position = {30, 0}, .rotation = 0, .params = {.data = {0, 255, 18}}};
  doc.components[13] = {.type = "resistor", .position = {40, 0}, .rotation = 1, .params = {}, .label = "R1", .values = {4.7e-3}};
  doc.components[14] = {.type = "battery", .position = {50, 0}, .rotation = 0, .params = {}, .values = {1.1, 0.1}};
  doc.components[15] = {.type = "potentiometer", .position = {60, 0}, .rotation = 0, .params = {.data = {37}}, .values = {1e6}};
  doc.wires[16] = {WireEnd::ofPin(13, 1), WireEnd::ofPin(14, 0), {{41, 9}}};
  doc.components[2].label = "مدخل \"A\" \\ é";
  doc.components[17] = {.type = "esp32", .position = {90, 0}, .code = "void setup() { }\n\tvoid loop() { } // \"é\" \\", .codeFile = "programs/مثال.ino", .moreCode = {{"pins.h", "#define LED 2\n"}, {"src/motor.cpp", "\t\"é\""}}, .memory = {0, 1, 254, 255}};
  doc.nextId = 40;
  return doc;
}

std::string replaced(std::string text, const std::string &from, const std::string &to) {
  const auto at = text.find(from);
  REQUIRE(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

std::string errorOf(const std::string &text) {
  try {
    io::fromJson(text, registry());
  } catch (const io::LoadError &error) {
    return error.what();
  }
  return "no error";
}

} // namespace

TEST_CASE("saving and loading gives the identical document") {
  const Document doc = example();
  const std::string text = io::toJson(doc);
  CHECK((io::fromJson(text, registry()) == doc));
  CHECK(io::toJson(io::fromJson(text, registry())) == text);
  CHECK((io::fromJson(io::toJson({}), registry()) == Document{}));
}

// Fails when the format changes by accident. Files of version 1 must stay
// readable, so do not edit this text: add a new one for a new version.
TEST_CASE("a file of format version 1 can be read") {
  const std::string text = R"({"format": "logic-circuit", "formatVersion": 1, "nextId": 4,
    "components": [
      {"id": 1, "type": "switch", "position": [0, 0], "rotation": 0, "inputs": 2, "delay": 0, "halfPeriod": 500, "initial": "1"},
      {"id": 2, "type": "led", "position": [20, 5], "rotation": 1, "inputs": 2, "delay": 0, "halfPeriod": 500, "initial": "0"}],
    "junctions": [],
    "wires": [{"id": 3, "from": {"component": 1, "pin": 0}, "to": {"component": 2, "pin": 0}, "bends": [[20, 0]]}]})";
  Document doc;
  doc.components[1] = {.type = "switch", .position = {0, 0}, .rotation = 0, .params = {.halfPeriod = 500, .initial = core::Logic::One}};
  doc.components[2] = {.type = "led", .position = {20, 5}, .rotation = 1, .params = {.halfPeriod = 500}};
  doc.wires[3] = {WireEnd::ofPin(1, 0), WireEnd::ofPin(2, 0), {{20, 0}}};
  doc.nextId = 4;
  CHECK((io::fromJson(text, registry()) == doc));
}

TEST_CASE("a file of format version 2 can be read") {
  const std::string text = R"({"format": "logic-circuit", "formatVersion": 2, "nextId": 4,
    "components": [
      {"id": 1, "type": "resistor", "position": [0, 0], "rotation": 0, "inputs": 2, "delay": 0, "halfPeriod": 500, "initial": "0", "values": [4700], "label": "R1"},
      {"id": 2, "type": "potentiometer", "position": [20, 0], "rotation": 0, "inputs": 2, "delay": 0, "halfPeriod": 500, "initial": "0", "data": [25], "values": [1e4]}],
    "junctions": [],
    "wires": [{"id": 3, "from": {"component": 1, "pin": 1}, "to": {"component": 2, "pin": 0}, "bends": []}]})";
  Document doc;
  doc.components[1] = {.type = "resistor", .position = {0, 0}, .rotation = 0, .params = {}, .label = "R1", .values = {4700}};
  doc.components[2] = {.type = "potentiometer", .position = {20, 0}, .rotation = 0, .params = {.data = {25}}, .values = {10'000}};
  doc.wires[3] = {WireEnd::ofPin(1, 1), WireEnd::ofPin(2, 0), {}};
  doc.nextId = 4;
  CHECK((io::fromJson(text, registry()) == doc));
  CHECK_THAT(errorOf(replaced(text, "[4700]", "[0]")), ContainsSubstring("out of range"));
  CHECK_THAT(errorOf(replaced(text, "[4700]", "[1e999]")), !ContainsSubstring("no error"));
  CHECK_THAT(errorOf(replaced(text, "[4700]", "[1, 2]")), ContainsSubstring("wrong length"));
  CHECK_THAT(errorOf(replaced(text, "[4700]", "[\"1\"]")), ContainsSubstring("not a number"));
  CHECK_THAT(errorOf(replaced(text, "\"values\": [4700], ", "")), ContainsSubstring("missing"));
  CHECK_THAT(errorOf(replaced(text, "[25]", "[101]")), ContainsSubstring("slider"));
  CHECK_THAT(errorOf(replaced(text, "[25]", "[25, 25]")), ContainsSubstring("slider"));
  CHECK_THAT(errorOf(replaced(text, "\"component\": 1, \"pin\": 1", "\"component\": 1, \"pin\": 2")), ContainsSubstring("ends nowhere"));
}

TEST_CASE("invalid files are refused with a reason") {
  const std::string good = io::toJson(example());
  CHECK_THAT(errorOf(""), ContainsSubstring("damaged"));
  CHECK_THAT(errorOf("hello"), ContainsSubstring("damaged"));
  CHECK_THAT(errorOf(good.substr(0, good.size() / 2)), ContainsSubstring("damaged"));
  CHECK_THAT(errorOf(std::string("\xff\xfe\x00\x01", 4)), ContainsSubstring("damaged"));
  CHECK_THAT(errorOf(std::string(100'000, '[')), ContainsSubstring("damaged"));
  for (const char *other : {"[]", "{}", "null", "12", R"({"format": 5})", R"({"format": "other"})"})
    CHECK_THAT(errorOf(other), ContainsSubstring("not a circuit project"));

  const auto after = [&](const std::string &from, const std::string &to) { return errorOf(replaced(good, from, to)); };
  CHECK_THAT(after("\"formatVersion\": 4", "\"formatVersion\": 6"), ContainsSubstring("newer version"));
  CHECK_THAT(after("\"formatVersion\": 4", "\"formatVersion\": \"4\""), ContainsSubstring("whole number"));
  CHECK_THAT(after("\"type\": \"nand\"", "\"type\": \"magic\""), ContainsSubstring("unknown component type"));
  CHECK_THAT(after("\"inputs\": 8", "\"inputs\": 9"), ContainsSubstring("2 to 8 inputs"));
  CHECK_THAT(after("\"inputs\": 8", "\"inputs\": 4000000000"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"inputs\": 8", "\"inputs\": 2"), ContainsSubstring("ends nowhere"));
  CHECK_THAT(after("\"delay\": 7", "\"delay\": -7"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"delay\": 7", "\"delay\": 18446744073709551615"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"halfPeriod\": 123", "\"halfPeriod\": 0"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"rotation\": 3", "\"rotation\": 4"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"rotation\": 3", "\"rotation\": 1.5"), ContainsSubstring("whole number"));
  CHECK_THAT(after("-1000", "-99999999999"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"initial\": \"Z\"", "\"initial\": \"Q\""), ContainsSubstring("unknown value"));
  CHECK_THAT(after("\"id\": 3", "\"id\": 2"), ContainsSubstring("used twice"));
  CHECK_THAT(after("\"id\": 3", "\"id\": 0"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"nextId\": 40", "\"nextId\": 11"), ContainsSubstring("nextId"));
  CHECK_THAT(after("\"junction\": 7", "\"junction\": 9"), ContainsSubstring("ends nowhere"));
  CHECK_THAT(after("\"pin\": 6", "\"pin\": 9"), ContainsSubstring("ends nowhere"));
  CHECK_THAT(after("\"wires\"", "\"wire\""), ContainsSubstring("\"wires\" is missing"));
  CHECK_THAT(after("\"rotation\": 0", "\"label\": 5, \"rotation\": 0"), ContainsSubstring("not a text"));
  CHECK_THAT(after("\"rotation\": 0", "\"label\": \"a\\nb\", \"rotation\": 0"), ContainsSubstring("unusable characters"));
  CHECK_THAT(after("\"rotation\": 0", "\"label\": \"" + std::string(401, 'x') + "\", \"rotation\": 0"), ContainsSubstring("too long"));
  CHECK_THAT(after("18\n", "256\n"), ContainsSubstring("out of range"));
  CHECK_THAT(after("\"data\": [", "\"data\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,"), ContainsSubstring("32 bytes"));
  CHECK_THAT(after("\"rotation\": 0", "\"data\": 5, \"rotation\": 0"), ContainsSubstring("not a list"));
  CHECK_THAT(after("\"rotation\": 0", "\"code\": \"x\", \"rotation\": 0"), ContainsSubstring("only a board"));
  CHECK_THAT(after("\"code\": \"void", "\"code\": \"" + std::string(600'000, 'x')), ContainsSubstring("too long"));
  // The message says which entry is wrong.
  CHECK_THAT(after("\"type\": \"nand\"", "\"type\": \"magic\""), ContainsSubstring("Component 2"));
}

TEST_CASE("a program with several files is version 3, one without them version 2") {
  const std::string text = R"({"format": "logic-circuit", "formatVersion": 3, "nextId": 2,
    "components": [
      {"id": 1, "type": "esp32", "position": [0, 0], "rotation": 0, "inputs": 2, "delay": 0, "halfPeriod": 500, "initial": "0", "code": "main", "moreCode": {"a.h": "one", "b/c.cpp": "two"}}],
    "junctions": [], "wires": []})";
  Document doc;
  doc.components[1] = {.type = "esp32", .position = {0, 0}, .code = "main", .moreCode = {{"a.h", "one"}, {"b/c.cpp", "two"}}};
  doc.nextId = 2;
  CHECK((io::fromJson(text, registry()) == doc));
  CHECK_THAT(io::toJson(doc), ContainsSubstring("\"formatVersion\": 3"));
  doc.components[1].moreCode.clear();
  CHECK_THAT(io::toJson(doc), ContainsSubstring("\"formatVersion\": 2"));
  // They can be written to a folder later, so no name may lead out of it.
  for (const char *name : {"../a.h", "/a.h", "a/../b.h", "C:/a.h", "a.exe", "", "a//b.h", "a\\\\b.h", ".h", "a/", "a.h\\u0000"})
    CHECK_THAT(errorOf(replaced(text, "\"a.h\"", std::string("\"") + name + "\"")), ContainsSubstring("unusable name"));
  CHECK_THAT(errorOf(replaced(text, "\"one\"", "1")), ContainsSubstring("not a text"));
  CHECK_THAT(errorOf(replaced(text, "\"esp32\"", "\"led\"")), ContainsSubstring("only a board"));
  CHECK_THAT(errorOf(replaced(text, "{\"a.h\": \"one\", \"b/c.cpp\": \"two\"}", "[]")), ContainsSubstring("not an object"));
}

TEST_CASE("a part that keeps something is version 4", "[memory]") {
  const std::string text = R"({"format": "logic-circuit", "formatVersion": 4, "nextId": 2,
    "components": [
      {"id": 1, "type": "esp32", "position": [0, 0], "rotation": 0, "inputs": 2, "delay": 0, "halfPeriod": 500, "initial": "0", "memory": "AQL/"}],
    "junctions": [], "wires": []})";
  Document doc;
  doc.components[1] = {.type = "esp32", .position = {0, 0}, .memory = {1, 2, 255}};
  doc.nextId = 2;
  CHECK((io::fromJson(text, registry()) == doc));
  CHECK_THAT(io::toJson(doc), ContainsSubstring("\"formatVersion\": 4"));
  for (std::size_t size = 1; size < 9; ++size) { // every length of the last group
    doc.components[1].memory.assign(size, 0xFB);
    CHECK((io::fromJson(io::toJson(doc), registry()) == doc));
  }
  for (const char *wrong : {"AQL", "AQ*/", "A===", "AQ=A", "=QL/", "AR=="}) CHECK_THAT(errorOf(replaced(text, "AQL/", wrong)), ContainsSubstring("\"memory\" is damaged"));
  CHECK_THAT(errorOf(replaced(text, "\"AQL/\"", "5")), ContainsSubstring("not a text"));
  CHECK_THAT(errorOf(replaced(text, "\"esp32\"", "\"led\"")), ContainsSubstring("keeps nothing"));
  CHECK_THAT(errorOf(replaced(text, "AQL/", std::string(3'000'000, 'A'))), ContainsSubstring("too long"));
}

TEST_CASE("a circuit with parts of a network is version 5", "[wifi]") {
  const std::string text = R"({"format": "logic-circuit", "formatVersion": 5, "nextId": 2,
    "components": [
      {"id": 1, "type": "web_server", "position": [0, 0], "rotation": 0, "inputs": 2, "delay": 0, "halfPeriod": 500, "initial": "1", "texts": {"name": "سيرفر", "/data": "{\"t\": 1}\n"}}],
    "junctions": [], "wires": []})";
  Document doc;
  doc.components[1] = {.type = "web_server", .position = {0, 0}, .texts = {{"name", "سيرفر"}, {"/data", "{\"t\": 1}\n"}}};
  doc.components[1].params.initial = core::Logic::One;
  doc.nextId = 2;
  CHECK((io::fromJson(text, registry()) == doc));
  CHECK((io::fromJson(io::toJson(doc), registry()) == doc));
  CHECK_THAT(io::toJson(doc), ContainsSubstring("\"formatVersion\": 5"));
  for (const char *name : {"topic", "", "data", "/a b", "/a?b"}) CHECK_THAT(errorOf(replaced(text, "\"/data\"", std::string("\"") + name + "\"")), ContainsSubstring("unknown name"));
  CHECK_THAT(errorOf(replaced(text, "\"web_server\"", "\"router\"")), ContainsSubstring("unknown name"));
  CHECK_THAT(errorOf(replaced(text, "\"web_server\"", "\"led\"")), ContainsSubstring("no \"texts\""));
  CHECK_THAT(errorOf(replaced(text, "\"سيرفر\"", "7")), ContainsSubstring("not a text"));
  CHECK_THAT(errorOf(replaced(text, "سيرفر", "a\\nb")), ContainsSubstring("unusable characters"));
  CHECK_THAT(errorOf(replaced(text, "سيرفر", std::string(1001, 'x'))), ContainsSubstring("too long"));
  CHECK_THAT(errorOf(replaced(text, "{\\\"t\\\": 1}", std::string(70'000, 'x'))), ContainsSubstring("too long"));
}
