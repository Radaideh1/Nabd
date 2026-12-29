// SPDX-License-Identifier: GPL-3.0-or-later
// Programs that are more than one file.
#include "sketch.h"

namespace {

std::string mistake(const std::string &source, const mcu::Files &files) {
  const mcu::Compiled result = mcu::compile(source, mcu::esp32(), files);
  if (result.errors.empty()) return "";
  const mcu::Message &m = result.errors[0];
  return m.file + ":" + std::to_string(m.line) + ": " + m.text;
}

std::string output(const std::string &source, const mcu::Files &files) {
  const mcu::Compiled result = mcu::compile(source, mcu::esp32(), files);
  if (!result.errors.empty()) return mistake(source, files);
  mcu::Machine machine(result.program, mcu::esp32());
  machine.run(5 * Sketch::kSecond);
  if (machine.error()) return machine.error()->file + ":" + std::to_string(machine.error()->line) + ": " + machine.error()->text;
  return machine.takeOutput();
}

const std::string kCounterH = "#pragma once\n#include \"numbers.h\"\nclass Counter {\n  int n = kStart;\npublic:\n  void add();\n  int get() const { return n; }\n};\nextern Counter shared;\nint twice(int x);\n";
const std::string kCounterCpp = "#include \"counter.h\"\nCounter shared;\nvoid Counter::add() { n += STEP; }\nint twice(int x) { return 2 * x; }\n";
const std::string kNumbers = "#ifndef NUMBERS_H\n#define NUMBERS_H\n#define STEP 5\nconst int kStart = 10;\n#endif\n";
const std::string kMain = "#include \"counter.h\"\n#include \"numbers.h\"\nvoid setup() {\n  Serial.begin(115200);\n  shared.add();\n  Serial.print(twice(shared.get()));\n}\nvoid loop() { }\n";

} // namespace

TEST_CASE("a program can have several files", "[mcu][files]") {
  CHECK(output(kMain, {{"counter.h", kCounterH}, {"counter.cpp", kCounterCpp}, {"numbers.h", kNumbers}}) == "30");
  // From a folder below: from there first, then from that of the program.
  CHECK(output("#include \"src/counter.h\"\n" + kMain.substr(kMain.find("void")), {{"src/counter.h", kCounterH}, {"src/counter.cpp", kCounterCpp}, {"src/numbers.h", kNumbers}}) == "30");
  CHECK(output("#include \"src/counter.h\"\n" + kMain.substr(kMain.find("void")), {{"src/counter.h", kCounterH}, {"src/counter.cpp", kCounterCpp}, {"numbers.h", kNumbers}}) == "30");
  // More tabs of the Arduino IDE.
  CHECK(output("void setup() { Serial.begin(115200); show(); }\nvoid loop() { }", {{"other.ino", "void show() { Serial.print(\"tab\"); }"}}) == "tab");
  // A file of the program comes before a library with the same name.
  CHECK(output("#include \"DHT.h\"\nvoid setup() { Serial.begin(115200); Serial.print(mine()); }\nvoid loop() { }", {{"DHT.h", "int mine() { return 7; }"}}) == "7");
}

TEST_CASE("a mistake names its file", "[mcu][files]") {
  mcu::Files files{{"counter.h", kCounterH}, {"counter.cpp", kCounterCpp}, {"numbers.h", kNumbers}};
  files["counter.cpp"] = "#include \"counter.h\"\nCounter shared;\n\nvoid Counter::add() { m += 1; }\nint twice(int x) { return 2 * x; }\n";
  CHECK(mistake(kMain, files).starts_with("counter.cpp:4: m is unknown here."));
  files["counter.cpp"] = "int twice(int x) {\n  return \"a;\n}";
  CHECK(mistake(kMain, files).starts_with("counter.cpp:2: "));
  files["counter.cpp"] = "Counter shared;\nvoid Counter::add() { }\nint twice(int x) {\n  int a[2];\n  return a[x];\n}\n";
  CHECK(output(kMain, files).starts_with("counter.cpp:5: "));
  CHECK(mistake("#include \"pins.h\"\nvoid setup() { }\nvoid loop() { }", {}) == ":1: The file pins.h was not found. It must be in the folder of the program.");
  CHECK(mistake("void setup() { }\nvoid loop() { }\nint f() { return 1; }", {{"b.ino", "\nint f() { return 2; }"}}) == "b.ino:2: The function f is written twice, first on line 3 of another file.");
  CHECK(mistake("void setup() { }\nvoid loop() { }\nextern int gone;", {}).starts_with(":3: The variable gone is announced"));
}

TEST_CASE("the names after include", "[mcu][files]") {
  CHECK(mcu::includedFiles("#include <Wire.h>\n#include \"a.h\"\n  #  include   \"b/c.h\" // x\n// #include \"d.h\"\nconst char *t = \"#include\";") == std::vector<std::string>{"a.h", "b/c.h"});
  CHECK(mcu::includedFiles("#include \"a.h\n#include\n#include \"\"\n#").empty());
}
