// SPDX-License-Identifier: GPL-3.0-or-later
// What stays without power: Preferences and EEPROM of a board, clocks, memory chips and SD cards.
#include "io/project_file.h"
#include "mcu/flash.h"
#include "sketch.h"
#include "station.h"

#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Matchers::ContainsSubstring;
using test::Station;

namespace {

// What a program sends that starts with the flash memory `flash`, which it changes.
std::string runWith(mcu::Flash &flash, const std::string &body, const std::string &before) {
  Sketch s(before + "\nvoid setup() {\nSerial.begin(2000000);\n" + body + "\n}\nvoid loop() { delay(1000); }");
  s.machine.flash() = flash;
  s.until(2 * Sketch::kSecond);
  if (s.machine.error()) return s.machine.error()->text;
  flash = s.machine.flash();
  std::string text = s.machine.takeOutput();
  std::erase(text, '\r');
  for (const mcu::Message &note : s.machine.notes()) text += "[" + note.text + "]";
  return text;
}
const std::string kPreferences = "#include <Preferences.h>\nPreferences p;", kEeprom = "#include <EEPROM.h>";

} // namespace

TEST_CASE("Preferences keep every kind of value for the next start", "[mcu][memory]") {
  mcu::Flash flash;
  CHECK(runWith(flash, R"(Serial.println(p.begin("app")); Serial.println(p.getInt("n", -7)); Serial.println(p.isKey("n"));
    Serial.println(p.putInt("n", -5)); p.putUInt("u", 4000000000u); p.putChar("c", -3); p.putUChar("b", 250); p.putShort("s", -300); p.putUShort("us", 65000);
    p.putLong64("l", -5000000000LL); p.putULong64("ul", 5000000000ULL); p.putFloat("f", 2.5f); p.putDouble("d", 3.25); p.putBool("t", true);
    Serial.println(p.putString("text", "caf\xC3\xA9")); int all[3] = {1, 2, 3}; Serial.println(p.putBytes("all", all, sizeof(all))); p.end();)", kPreferences) ==
        "1\n-7\n0\n4\n5\n12\n");
  CHECK(runWith(flash, R"(p.begin("app", true); Serial.println(p.getInt("n")); Serial.println(p.getUInt("u")); Serial.println(p.getChar("c")); Serial.println(p.getUChar("b"));
    Serial.println(p.getShort("s")); Serial.println(p.getUShort("us")); Serial.println(p.getLong64("l")); Serial.println(p.getULong64("ul")); Serial.println(p.getFloat("f"));
    Serial.println(p.getDouble("d")); Serial.println(p.getBool("t")); Serial.println(p.getString("text", "none")); int all[3]; Serial.println(p.getBytes("all", all, sizeof(all)));
    Serial.println(all[2]); Serial.println(p.getBytesLength("all")); char small[16]; Serial.println(p.getString("text", small, 16)); Serial.println(small); Serial.println(p.isKey("n"));
    Serial.println(p.getType("text") == PT_STR);)", kPreferences) ==
        "-5\n4000000000\n-3\n250\n-300\n65000\n-5000000000\n5000000000\n2.50\n3.25\n1\ncaf\xC3\xA9\n12\n3\n12\n6\ncaf\xC3\xA9\n1\n1\n");
}

TEST_CASE("Preferences: names, reading only, removing", "[mcu][memory]") {
  mcu::Flash flash;
  // To read only, the name must be there already.
  CHECK(runWith(flash, "Serial.println(p.begin(\"new\", true));", kPreferences) == "0\n");
  CHECK(runWith(flash, "p.begin(\"one\"); p.putInt(\"a\", 1); p.putInt(\"b\", 2); p.end(); p.begin(\"two\"); p.putInt(\"a\", 3); p.end();", kPreferences).empty());
  CHECK(runWith(flash, "p.begin(\"one\", true); Serial.println(p.putInt(\"a\", 9)); Serial.println(p.getInt(\"a\")); Serial.println(p.remove(\"a\")); Serial.println(p.clear());", kPreferences) == "0\n1\n0\n0\n");
  CHECK(runWith(flash, "p.begin(\"one\"); Serial.println(p.remove(\"a\")); Serial.println(p.remove(\"a\")); Serial.println(p.getInt(\"a\", 8)); Serial.println(p.getInt(\"b\")); p.clear(); Serial.println(p.isKey(\"b\")); p.end(); p.begin(\"two\"); Serial.println(p.getInt(\"a\"));", kPreferences) == "1\n0\n8\n2\n0\n3\n");
  CHECK_THAT(runWith(flash, "p.begin(\"one\"); Serial.println(p.putInt(\"temperatureLimit\", 1));", kPreferences), ContainsSubstring("0\n[The name \"temperatureLimit\" is too long. Preferences take up to 15 letters.]"));
  CHECK_THAT(runWith(flash, "Serial.println(p.begin(\"mySettingsForAll\"));", kPreferences), ContainsSubstring("0\n[The name"));
  CHECK_THAT(runWith(flash, "Serial.println(p.putInt(\"a\", 1)); Serial.println(p.getInt(\"a\", 4));", kPreferences), ContainsSubstring("0\n4\n[begin() of Preferences is missing before this."));
  // An ESP32 keeps the kind too.
  CHECK_THAT(runWith(flash, "p.begin(\"two\"); Serial.println(p.getUInt(\"a\", 7));", kPreferences), ContainsSubstring("7\n[\"a\" was saved as another kind of value"));
}

TEST_CASE("the flash memory for Preferences can be full", "[mcu][memory]") {
  mcu::Flash flash;
  CHECK_THAT(runWith(flash, "p.begin(\"app\"); size_t before = p.freeEntries(); int n = 0; char key[8]; for (; n < 2000; n++) { sprintf(key, \"k%d\", n); if (p.putInt(key, n) == 0) break; } Serial.println(n == before); Serial.println(p.freeEntries()); Serial.println(p.putInt(\"k0\", 5)); Serial.println(p.getInt(\"k0\"));", kPreferences),
             ContainsSubstring("1\n0\n4\n5\n[The flash memory for Preferences and EEPROM is full."));
}

TEST_CASE("EEPROM keeps what commit() writes", "[mcu][memory]") {
  mcu::Flash flash;
  CHECK(runWith(flash, "Serial.println(EEPROM.begin(64)); Serial.println(EEPROM.read(0)); Serial.println(EEPROM.length()); EEPROM.write(0, 5); EEPROM.put(4, 2.5f); EEPROM.writeString(10, \"abc\"); Serial.println(EEPROM.commit()); EEPROM.write(0, 6); Serial.println(EEPROM.read(0));", kEeprom) == "1\n255\n64\n1\n6\n");
  CHECK(runWith(flash, "EEPROM.begin(64); Serial.println(EEPROM.read(0)); float f; EEPROM.get(4, f); Serial.println(f); Serial.println(EEPROM.readFloat(4)); Serial.println(EEPROM.readString(10)); EEPROM.end();", kEeprom) == "5\n2.50\n2.50\nabc\n");
  CHECK(runWith(flash, "EEPROM.begin(128); Serial.println(EEPROM.read(0)); Set s = {7, 1.5f}; EEPROM.put(100, s); Set t; EEPROM.get(100, t); Serial.println(t.a); Serial.println(t.b); Serial.println(EEPROM.readInt(100));", kEeprom + "\nstruct Set { int a; float b; };") == "5\n7\n1.50\n7\n");
  CHECK_THAT(runWith(flash, "EEPROM.write(0, 1); Serial.println(EEPROM.commit());", kEeprom), ContainsSubstring("0\n[EEPROM.begin(size) is missing in setup()."));
  CHECK_THAT(runWith(flash, "EEPROM.begin(8); EEPROM.write(8, 1); Serial.println(EEPROM.read(8));", kEeprom), ContainsSubstring("0\n[EEPROM has no place 8. EEPROM.begin(8) gives the places 0 to 7."));
}

TEST_CASE("ESP.restart() keeps the flash memory", "[mcu][memory]") {
  CHECK(outputOf("p.begin(\"app\"); int n = p.getInt(\"n\"); Serial.println(n); p.putInt(\"n\", n + 1); if (n < 2) ESP.restart();", kPreferences) == "0\n1\n2\n");
}

TEST_CASE("the flash memory as bytes, also damaged ones", "[mcu][memory]") {
  mcu::Flash flash;
  CHECK(flash.bytes().empty());
  runWith(flash, "p.begin(\"app\"); p.putString(\"s\", \"text\"); p.putInt(\"n\", 4); p.end(); p.begin(\"empty\");", kPreferences);
  const std::vector<std::uint8_t> bytes = flash.bytes();
  CHECK((mcu::Flash::from(bytes) == flash));
  for (std::size_t size = 0; size < bytes.size(); ++size) mcu::Flash::from(std::span(bytes).first(size)); // never crashes
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    std::vector<std::uint8_t> other = bytes;
    other[i] = 255;
    mcu::Flash::from(other);
  }
  CHECK((mcu::Flash::from(std::vector<std::uint8_t>(500, 255)) == mcu::Flash{}));
}

TEST_CASE("a board in a circuit keeps its values over a reset, a new program and a new circuit", "[memory][boards]") {
  const std::string before = "#include <Preferences.h>\nPreferences p;", setup = "p.begin(\"app\"); int n = p.getInt(\"n\"); p.putInt(\"n\", n + 1); Serial.println(n);";
  Station s;
  s.program(before, setup, "delay(100);");
  s.run(0.01);
  CHECK(s.output(s.esp) == "0\r\n");
  s.boards.restart(0);
  s.run(0.01);
  CHECK(s.output(s.esp) == "1\r\n");
  s.programs[s.esp] = Sketch::translated(before + "void setup() { Serial.begin(2000000); " + setup + " } void loop() { delay(50); }", mcu::esp32());
  s.boards.set(s.circuit, s.programs, 0);
  s.run(0.01);
  CHECK(s.output(s.esp) == "2\r\n");
  const std::vector<std::uint8_t> kept = s.boards.memory(s.esp);
  CHECK(!kept.empty());

  Station other;
  other.boards.setMemory(1000, kept); // before the circuit, as after opening a project
  other.program(before, setup, "delay(100);");
  other.run(0.01);
  CHECK(other.output(other.esp) == "3\r\n");
  other.boards.setMemory(other.esp, {}); // erased
  other.boards.restart(0);
  other.run(0.01);
  CHECK(other.output(other.esp) == "0\r\n");
}
