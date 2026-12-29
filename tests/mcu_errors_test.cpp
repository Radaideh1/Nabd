// SPDX-License-Identifier: GPL-3.0-or-later
#include "sketch.h"

#include <catch2/catch_template_test_macros.hpp>
#include <random>

namespace {

// The first error as "line: text".
std::string errorOf(const std::string &source) {
  const mcu::Compiled result = mcu::compile(source, mcu::esp32());
  if (result.errors.empty()) return result.program ? "" : "nothing";
  CHECK_FALSE(result.program);
  return std::to_string(result.errors[0].line) + ": " + result.errors[0].text;
}
std::string inSetup(const std::string &body, const std::string &before = "") { return errorOf(before + "void setup() {\n" + body + "\n}\nvoid loop() { }"); }
std::string whileRunning(const std::string &body, const std::string &before = "") {
  Sketch s(before + "void setup() {\n" + body + "\n}\nvoid loop() { }");
  s.until(100 * Sketch::kMillisecond);
  if (!s.machine.error()) return "";
  CHECK(s.machine.run(Sketch::kSecond) == mcu::Machine::Stop::Ended);
  return std::to_string(s.machine.error()->line) + ": " + s.machine.error()->text;
}

} // namespace

TEST_CASE("mistakes in a program are explained with their line", "[mcu]") {
  CHECK(errorOf("") == "0: The program has no function setup(). It needs: void setup() { }");
  CHECK(errorOf("void setup() { }") == "0: The program has no function loop(). It needs: void loop() { }");
  CHECK(inSetup("pinMode(2, OUTPUT)\ndelay(5);") == "2: A semicolon ; is missing at the end of this line.");
  CHECK(inSetup("pinmode(2, OUTPUT);") == "2: pinmode is unknown here. Do you mean pinMode?");
  CHECK(inSetup("digitalWrite(ledPin, HIGH);").starts_with("2: ledPin is unknown here."));
  CHECK(inSetup("delay();") == "2: delay() needs 1 value, but none is given.");
  CHECK(inSetup("digitalWrite(2);") == "2: digitalWrite() needs 2 values, but 1 is given.");
  CHECK(inSetup("int x = 5;\nint x = 6;") == "3: The name x is used twice here.");
  CHECK(inSetup("if (x = 5) { }", "int x;\n") == "3: One = stores a value. To compare, write ==");
  CHECK(inSetup("x == 5;", "int x;\n") == "3: Two == compare. To store a value, write one =");
  CHECK(inSetup("x = 5;", "const int x = 1;\n") == "3: x is const and cannot be changed.");
  CHECK(inSetup("LOW = 5;") == "2: LOW is a fixed number and cannot be changed.");
  CHECK(inSetup("int x = \"text\";") == "2: The variable needs a number, but this is a text.");
  CHECK(inSetup("String s = \"a\" + \"b\";").starts_with("2: Two texts in quotes cannot be added."));
  CHECK(inSetup("Serial.println(\"x\" + x);", "int x;\n").starts_with("3: A text and a number cannot be added."));
  CHECK(inSetup("while (true); {\n}") == "2: The semicolon after while(...) ends it here. Remove it.");
  CHECK(inSetup("break;") == "2: break is only possible inside of a loop or a switch.");
  CHECK(inSetup("return 5;") == "2: This function is void, so return cannot have a value.");
  CHECK(inSetup("int a[3] = {1, 2, 3, 4};").starts_with("2: These are 4 values, but the array has only 3 places."));
  CHECK(errorOf("int f() { }\nvoid setup() { }\nvoid loop() { }") == "1: The function f can end without return, but it has to give a value.");
  CHECK(errorOf("void setup() {\nif (true) {\n}\nvoid loop() {\n}") == "4: The function loop is inside of another one. A } is missing before it.");
  CHECK(errorOf("void setup() { }\n}\nvoid loop() { }") == "2: There is one } too many, or a { is missing before.");
  CHECK(errorOf("digitalWrite(2, HIGH);\nvoid setup() { }\nvoid loop() { }").starts_with("1: digitalWrite cannot stand here."));
  CHECK(errorOf("#include <BluetoothSerial.h>\nvoid setup() { }\nvoid loop() { }").starts_with("1: "));
  CHECK(inSetup("Wire.begin();") == "2: Wire needs its library. Write at the top: #include <Wire.h>");
  CHECK(inSetup("Serial.prinln(5);") == "2: Serial has no function prinln in the simulator.");
  CHECK(inSetup("Serial.print(\"open);").starts_with("2: "));
  CHECK(inSetup("int x = 09;").starts_with("2: "));
  CHECK(inSetup("attachInterrupt(4, setup(), RISING);") == "2: attachInterrupt() needs only the name of the function, without ( ).");
}

TEST_CASE("mistakes while a program runs stop it with their line", "[mcu]") {
  CHECK(whileRunning("int a[3];\nfor (int i = 0; i <= 3; i++)\na[i] = i;") == "4: The index 3 is outside of the array. It has 3 places: 0 to 2.");
  CHECK(whileRunning("int zero = 0;\nzero = 5 / zero;") == "3: This divides by zero.");
  CHECK(whileRunning("int *p = 0;\n*p = 5;") == "3: This pointer points to nothing.");
  CHECK(whileRunning("f(1);", "int f(int x) { return f(x + 1) + 1; }\n").starts_with("1: The memory for calls is full."));
  CHECK(whileRunning("char *p = (char *)\"abc\";\np[0] = 'x';").starts_with("3: A text in quotes cannot be changed."));
  CHECK(whileRunning("String s = \"x\";\nwhile (true) s += s;").starts_with("3: A String can have at most 4095 characters"));
  CHECK(whileRunning("int a[2]; int *p = a; p[100000000] = 1;").starts_with("2: This place is outside of the memory."));
  CHECK(whileRunning("pinMode(2, OUTPUT); int x = 1; digitalWrite(2, HIGH);") == "");
}

// Four tests that run side by side, each with every fourth of the same 9000 texts.
TEMPLATE_TEST_CASE_SIG("no text makes the translation hang or crash", "[mcu]", ((int Share), Share), 0, 1, 2, 3) {
  const std::string sources[] = {
      "#define N 5\nstruct P { int x; String s; };\nP all[N] = {{1, \"a\"}};\nint sum(int *a, int n = 3) { int s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }\nvoid setup() { Serial.begin(9600); int v[] = {1, 2, 3}; Serial.println(sum(v) ? \"yes\" : \"no\"); }\nvoid loop() { static byte b = 0; switch (b++) { case 1: delay(1); break; default: tone(4, 440, 5); } all[1].s += String(b); }",
      "enum class M { A, B = 4 };\nM m = M::B;\nfloat f(float x) { return x * x - 1.5e-3f; }\nvoid setup() { do { m = M::A; } while (m == M::B); char t[8]; sprintf(t, \"%d\", 5); Serial.printf(\"%s %f\", t, f(2)); }\nvoid loop() { analogWrite(5, analogRead(34) / 16); if (digitalRead(4) == LOW && millis() > 5) ESP.restart(); }",
      "class A { public: enum E { X, Y }; A(int n = 2) : n_(n) { made++; } void add(int k) { n_ += k; } void add(float k) { n_ -= k; } int get() const { return this->n_; } static int made; private: int n_ = 1; String s_ = \"a\"; };\nint A::made = 0;\ntypedef struct { A a; A b[2]; } Two;\nTwo two;\nA list[2] = {1, A(3)};\nvoid setup() { A a(4), *p = &a; p->add(1); a.add(1.5f); A::E e = A::Y; Serial.print(a.get() + two.b[1].get() + e); }\nvoid loop() { static A s = list[1]; s.add(2); delay(3); }",
  };
  const std::string pieces[] = {"(", ")", "{", "}", "[", "]", ";", ",", "*", "&", "=", "==", "+", "-", "?", ":", "::", ".", "->", "\"", "'", "int ", "String ", "struct ", "0", "1e", "#define X X\n", "#if ", "\n", "x", "return ", "case ", "/*", "//", "\\", "<", ">>=", "%", "auto ", "const ", "sizeof", "class ", "this", "~", "public: ", "static ", "A", "typedef ", "void "};
  for (const std::string &source : sources) CHECK(errorOf(source) == "");
  std::mt19937 random(11);
  int good = 0;
  for (int n = 0; n < 9000; ++n) {
    std::string text = sources[n % 3];
    for (unsigned k = random() % 3 + 1; k > 0; --k) {
      const std::size_t at = random() % text.size();
      switch (random() % 8) {
      case 0: text.erase(at, random() % 5 + 1); break;
      case 1: text.insert(at, pieces[random() % std::size(pieces)]); break;
      case 2: text[at] = static_cast<char>(random() % 256); break;
      case 3: text.insert(at, text.substr(random() % text.size(), random() % 40)); break;
      default: // still a program, but one with other numbers and signs
        if (const std::size_t digit = text.find_first_of("0123456789", at); digit != std::string::npos && random() % 2) text[digit] = static_cast<char>('0' + random() % 10);
        else if (const std::size_t sign = text.find_first_of("+-*/%<>&|", at); sign != std::string::npos) text[sign] = "+-*/%<>&|"[random() % 9];
      }
    }
    if (n % 4 != Share) continue;
    const mcu::Compiled result = mcu::compile(text, mcu::esp32());
    CHECK((result.program != nullptr) != !result.errors.empty());
    if (!result.program) continue;
    ++good;
    mcu::Machine machine(result.program, mcu::esp32());
    for (int i = 0; i < 200; ++i) {
      const auto stop = machine.run(Sketch::kSecond, 5000);
      if (stop == mcu::Machine::Stop::Voltage) machine.answer(1);
      else if (stop == mcu::Machine::Stop::Time || stop == mcu::Machine::Stop::Ended) break;
      machine.setLevel(4, i % 2 != 0);
    }
  }
  CHECK(good > 50);
}

TEST_CASE("deep and long texts do not make the translation hang or crash", "[mcu]") {
  for (const char *deep : {"(", "{", "[", "-", "f(", "if (1) ", "x = ", "1 ? 1 : ", "1 + (", "{ {", "#if 1\n", "!"}) {
    std::string text = "int x; int f(int a) { return a; }\nvoid loop() { }\nvoid setup() { ";
    for (int i = 0; i < 20000; ++i) text += deep;
    INFO(deep);
    CHECK_FALSE(errorOf(text).empty());
  }
  // Close to the limits, and everything at once: long sums in brackets in blocks.
  for (const int blocks : {10, 40, 95, 120})
    for (const int brackets : {5, 30, 48, 60}) {
      std::string text = "int x;\nvoid loop() { }\nvoid setup() { ";
      for (int i = 0; i < blocks; ++i) text += "if (x) ";
      text += "x = ";
      for (int i = 0; i < brackets; ++i) text += "(";
      text += "1";
      for (int i = 0; i < brackets; ++i) text += " + 1 - 1 * 1)";
      const mcu::Compiled result = mcu::compile(text + "; }", mcu::esp32());
      CAPTURE(blocks, brackets);
      CHECK((result.program != nullptr) == (blocks + 2 * brackets < 97)); // brackets count twice
    }
  std::string sum = "int x; void loop() { }\nvoid setup() { x = 1";
  for (int i = 0; i < 20000; ++i) sum += " + 1";
  CHECK_FALSE(errorOf(sum + "; }").empty());
  CHECK_FALSE(errorOf("#define A B B B B B B B B\n#define B C C C C C C C C\n#define C D D D D D D D D\n#define D E E E E E E E E\n#define E F F F F F F F F\n#define F G G G G G G G G\n#define G H H H H H H H H\nint x = A;").empty());
}
