// SPDX-License-Identifier: GPL-3.0-or-later
#include "sketch.h"

#include <cmath>
#include <random>
#include <sstream>

namespace {
std::string printedValue(const std::string &expression, const std::string &before = "") { return outputOf("Serial.print(" + expression + ");", before); }
} // namespace

TEST_CASE("numbers follow the rules of C++ for an ESP32", "[mcu]") {
  const std::pair<const char *, const char *> cases[] = {
      {"7 / 2", "3"}, {"-7 / 2", "-3"}, {"-7 % 3", "-1"}, {"7.0 / 2", "3.50"}, {"7 / 2.0f", "3.50"},
      {"2 + 3 * 4", "14"}, {"(2 + 3) * 4", "20"}, {"10 - 4 - 3", "3"}, {"1 << 4 | 3", "19"}, {"~0", "-1"}, {"5 & 3 ^ 1", "0"},
      {"2147483647 + 1", "-2147483648"}, {"4294967295U + 1", "0"}, {"0xFFFFFFFF", "4294967295"}, {"0b1010", "10"}, {"B1010", "10"}, {"010", "8"},
      {"(uint8_t)300", "44"}, {"(int8_t)200", "-56"}, {"uint8_t(-1)", "255"}, {"(int)3.99", "3"}, {"int(-3.99)", "-3"}, {"(uint16_t)-1", "65535"},
      {"1000000LL * 1000000", "1000000000000"}, {"1000000 * 1000000", "-727379968"}, {"(unsigned long)-1", "4294967295"},
      {"-1 < 1U", "0"}, {"3 > 2 && 2 > 1", "1"}, {"3 == 3.0", "1"}, {"!5", "0"}, {"!0", "1"}, {"true + true", "2"},
      {"5 > 3 ? 10 : 20", "10"}, {"5 < 3 ? 10 : 2.5", "2.50"}, {"0.1f + 0.2f", "0.30"}, {"1e3", "1000.00"}, {".5", "0.50"}, {"1.0 / 3, 5", "0.33333"},
      {"255, HEX", "FF"}, {"-1, HEX", "FFFFFFFF"}, {"10, BIN", "1010"}, {"64, OCT", "100"}, {"-255", "-255"}, {"3.14159, 0", "3"}, {"-2.5", "-2.50"},
      {"'A'", "A"}, {"'A' + 1", "66"}, {"(char)('A' + 1)", "B"}, {"(byte)65", "65"}, {"'\\x41'", "A"},
      {"sizeof(int)", "4"}, {"sizeof(long)", "4"}, {"sizeof(double)", "8"}, {"sizeof(\"abc\")", "4"}, {"1.0 / 0", "inf"}, {"0.0 / 0", "nan"}, {"1e10", "ovf"},
      {"1u - 2", "4294967295"}, {"-5 >> 1", "-3"}, {"0x80000000 >> 31", "1"}, {"5 / 2 * 2.0", "4.00"}, {"-2147483648 / -1", "2147483648"},
      {"(int)1e20", "2147483647"}, {"18446744073709551615ULL", "18446744073709551615"}, {"18446744073709551615ULL / 10", "1844674407370955161"}, {"-1LL > 0ULL", "1"},
  };
  for (const auto &[expression, expected] : cases) {
    INFO(expression);
    CHECK(printedValue(expression) == expected);
  }
}

TEST_CASE("random calculations give the same as in C++", "[mcu]") {
  std::mt19937 random(7);
  std::ostringstream body;
  std::ostringstream expected;
  const std::int32_t values[] = {0, 1, -1, 2, 7, -13, 255, 256, 65535, -32768, 100000, 2147483647, -2147483647 - 1};
  const auto wrapped = [](std::int64_t v) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(v))); };
  for (int n = 0; n < 400; ++n) {
    const std::int64_t a = values[random() % 13], b = values[random() % 13];
    body << "a = " << (a == INT32_MIN ? "INT32_MIN" : std::to_string(a)) << "; b = " << (b == INT32_MIN ? "INT32_MIN" : std::to_string(b)) << "; ";
    std::int64_t r = 0;
    switch (random() % 9) {
    case 0: body << "p(a + b);", r = a + b; break;
    case 1: body << "p(a - b);", r = a - b; break;
    case 2: body << "p(a * b);", r = a * b; break;
    case 3: body << "p(b ? a / b : 5);", r = b ? a / b : 5; break;
    case 4: body << "p(b ? a % b : 5);", r = b ? a % b : 5; break;
    case 5: body << "p(a & b);", r = a & b; break;
    case 6: body << "p((a | b) ^ 85);", r = (a | b) ^ 85; break;
    case 7: body << "p(a < b);", r = a < b; break;
    case 8: body << "p((unsigned)a > (unsigned)b);", r = static_cast<std::uint32_t>(a) > static_cast<std::uint32_t>(b); break;
    }
    body << '\n';
    expected << wrapped(r) << '\n';
  }
  CHECK(outputOf(body.str(), "int a, b;\nvoid p(int x) { Serial.println(x); }") == expected.str());
}

TEST_CASE("variables keep the size of their type", "[mcu]") {
  CHECK(outputOf("byte b = 250; b += 10; Serial.println(b); b--; b = b - 5; Serial.println(b);") == "4\n254\n");
  CHECK(outputOf("int16_t i = 32767; i++; Serial.println(i);") == "-32768\n");
  CHECK(outputOf("unsigned long t = 0; t -= 1; Serial.println(t);") == "4294967295\n");
  CHECK(outputOf("float f = 0.1; double d = 0.1; Serial.println(f == d); Serial.println(f, 10);") == "0\n0.1000000015\n");
  CHECK(outputOf("int i = 5; i *= 1.5; Serial.println(i); i /= 2; Serial.println(i); i <<= 3; i |= 1; i %= 10; Serial.println(i);") == "7\n3\n5\n");
  CHECK(outputOf("int i = 5; int a = i++; int b = ++i; Serial.print(a); Serial.print(b); Serial.print(i--); Serial.print(i);") == "5776");
  CHECK(outputOf("bool b = 7; Serial.println(b); int x; Serial.println(x); int y = 3, z = y * 2, w; w = z; Serial.println(w);") == "1\n0\n6\n");
  CHECK(outputOf("int a, b; a = b = 4; Serial.println(a + b); auto c = 2.5; Serial.println(c); const int k = 3; int f[k] = {1}; Serial.println(f[0] + f[2] + k);") == "8\n2.50\n4\n");
}

TEST_CASE("loops, choices and functions work", "[mcu]") {
  CHECK(outputOf("for (int i = 0; i < 5; i++) { if (i == 1) continue; if (i == 4) break; Serial.print(i); }") == "023");
  CHECK(outputOf("int i = 3; while (i > 0) Serial.print(i--); do { Serial.print(i++); } while (i < 2);") == "32101");
  CHECK(outputOf("for (int i = 0, j = 10; i < j; i++, j -= 2) Serial.print(j); for (;;) { Serial.print('x'); break; }") == "10864x");
  const std::string choose = "for (int i = 0; i < 5; i++) { switch (i) { case 0: Serial.print('a'); break; case 1: case 2: Serial.print('b'); case 3: Serial.print('c'); break; default: Serial.print('d'); } }";
  CHECK(outputOf(choose) == "abcbccd");
  CHECK(outputOf("switch (5) { case 1: Serial.print(1); } Serial.print(2);") == "2");
  CHECK(outputOf("Serial.print(factorial(10)); Serial.print(' '); Serial.print(add(3)); Serial.print(add(3, 4));", "long factorial(int n) { return n <= 1 ? 1 : n * factorial(n - 1); }\nint add(int a, int b = 100) { return a + b; }") == "3628800 1037");
  CHECK(outputOf("Serial.print(isOdd(7)); Serial.print(isOdd(4));", "bool isOdd(int n);\nbool isEven(int n) { if (n == 0) return true; else return isOdd(n - 1); }\nbool isOdd(int n) { if (n == 0) return false; return isEven(n - 1); }") == "10");
  CHECK(outputOf("int a = 1, b = 2; exchange(a, b); Serial.print(a); Serial.print(b); zero(&a); Serial.print(a);", "void exchange(int &a, int &b) { int t = a; a = b; b = t; }\nvoid zero(int *p) { *p = 0; }") == "210");
  CHECK(outputOf("next(); next(); Serial.print(next()); Serial.print(calls);", "int calls = 0;\nint next() { static int n = 5; calls++; return ++n; }") == "83");
  CHECK(outputOf("int n = 0; bool x = false && ++n; x = true || ++n; if (x && !n) Serial.print(\"short\");") == "short");
  CHECK(outputOf("int x = 1; { int x = 2; Serial.print(x); } Serial.print(x); if (true) { int y = 5; x = y; } Serial.print(x);") == "215");
}

TEST_CASE("arrays, structs, enums and pointers work", "[mcu]") {
  CHECK(outputOf("int a[] = {3, 1, 2}; int n = sizeof(a) / sizeof(a[0]); for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (a[j] < a[i]) { int t = a[i]; a[i] = a[j]; a[j] = t; } for (int x : a) Serial.print(x);") == "123");
  CHECK(outputOf("Serial.print(sum(v, 4)); v[1]++; v[2] += v[1]; Serial.print(v[2]); Serial.print(grid[1][2]);", "int v[4] = {1, 2, 3, 4};\nconst byte grid[2][3] = {{1, 2, 3}, {4, 5, 6}};\nint sum(const int *p, int n) { int s = 0; while (n--) s += *p++; return s; }") == "1066");
  const std::string point = "struct Point { int x; float y; char name[8]; };\nPoint move(Point p, int by) { p.x += by; return p; }\nPoint all[2] = {{1, 1.5, \"one\"}, {2, 2.5, \"two\"}};\nvoid reset(Point &p) { p.x = 0; }\nvoid set(Point *p) { p->x = 77; }";
  CHECK(outputOf("Point p = move(all[1], 10); Serial.print(p.x); Serial.print(all[1].x); Serial.print(p.name); Serial.print(p.y); all[0] = p; Serial.print(all[0].name); reset(all[0]); Serial.print(all[0].x); set(&p); Serial.print(p.x); Serial.print(move(move(p, 1), 2).x);", point) ==
        "122two2.50two07780");
  CHECK(outputOf("state = RUN; Serial.print(state); Serial.print(LAST); if (color == Color::Green) Serial.print(\"green\");", "enum State { STOP, RUN = 5, LAST };\nState state = STOP;\nenum class Color { Red, Green };\nColor color = Color::Green;") == "56green");
  CHECK(outputOf("char t[10] = \"abc\"; t[0] = 'X'; Serial.print(t); Serial.print(strlen(t)); strcat(t, \"de\"); Serial.print(t); Serial.print(strcmp(t, \"Xbcde\")); const char *p = \"hello\"; p += 2; Serial.print(p); Serial.print(*p); Serial.print(p[1]);") == "Xbc3Xbcde0lloll");
  CHECK(outputOf("Serial.print(names[1]); Serial.print(pins[2]);", "const char *names[] = {\"red\", \"green\"};\nconst int pins[] = {2, 4, LED_BUILTIN + 3};") == "green5");
}

TEST_CASE("String does what Arduino does", "[mcu]") {
  CHECK(outputOf("String s = \"Temp: \"; s += 21.5; s += \" C\"; s += '!'; Serial.print(s); Serial.print(s.length());") == "Temp: 21.50 C!14");
  CHECK(outputOf("String s = String(42) + \"/\" + String(255, HEX) + \"/\" + String(3.14159, 3) + 'x' + 7; Serial.print(s);") == "42/ff/3.142x7");
  CHECK(outputOf("String s = \"a,b,c\"; int i = s.indexOf(','); Serial.print(i); Serial.print(s.substring(i + 1)); Serial.print(s.substring(0, 1)); Serial.print(s.lastIndexOf(\",\")); Serial.print(s.indexOf('z'));") == "1b,ca3-1");
  CHECK(outputOf("String s = \"  On \"; s.trim(); s.toUpperCase(); if (s == \"ON\") Serial.print(\"yes\"); if (s != \"on\" && s.equalsIgnoreCase(\"on\")) Serial.print(\"!\"); Serial.print(s[0]); s[0] = 'I'; Serial.print(s); Serial.print(s.charAt(1));") == "yes!OINN");
  CHECK(outputOf("String s = \"x=12;y=3.5\"; Serial.print(s.substring(2).toInt() + 1); Serial.print(s.substring(7).toFloat()); s.replace(\"=\", \"->\"); Serial.print(s); s.remove(1); Serial.print(s); Serial.print(s.startsWith(\"x\")); Serial.print(s.endsWith(\"y\"));") == "133.50x->12;y->3.5x10");
  CHECK(outputOf("char b[20]; sprintf(b, \"%02d:%02d %s\", 7, 5, \"am\"); Serial.print(b); snprintf(b, 5, \"%s\", \"abcdefgh\"); Serial.print(b); Serial.printf(\"|%5.1f|%-4d|%x|%c|%%|%lu\", 3.14159, 42, 255, 'z', 4000000000UL);") == "07:05 amabcd|  3.1|42  |ff|z|%|4000000000");
  CHECK(outputOf("Serial.print(name(2) + name(3)); String a = \"a\", b = a; b += \"b\"; Serial.print(a + b); Serial.print(a < b); Serial.print(a.c_str());", "String name(int i) { String r; for (int k = 0; k < i; k++) r += k; return r; }") == "01012aab1a");
  CHECK(outputOf("String s; Serial.print(s.length()); Serial.print(s.isEmpty()); Serial.print(s == \"\"); s.concat(\"q\"); s = s + s; Serial.print(s);") == "011qq");
}

TEST_CASE("many texts do not fill the memory, and none is lost", "[mcu]") {
  CHECK(outputOf("String keep[20]; for (int i = 0; i < 20; i++) keep[i] = \"text \" + String(i);\nlong n = 0; for (long i = 0; i < 60000; i++) { String s = \"number \" + String(i); n += s.length(); }\nSerial.println(n); for (int i = 0; i < 20; i++) if (keep[i] != \"text \" + String(i)) Serial.println(\"lost\");") == "708890\n");
}

TEST_CASE("the functions of Arduino calculate", "[mcu]") {
  const std::pair<const char *, const char *> cases[] = {
      {"map(512, 0, 1023, 0, 255)", "127"}, {"map(5, 0, 10, 100, 0)", "50"}, {"constrain(15, 0, 10)", "10"}, {"constrain(-1.5, 0, 10)", "0.00"}, {"constrain(4, 0, 10)", "4"},
      {"min(3, 4)", "3"}, {"max(3, 4.5)", "4.50"}, {"abs(-5)", "5"}, {"abs(-2.5)", "2.50"}, {"sq(5)", "25"}, {"sqrt(2), 4", "1.4142"}, {"pow(2, 10)", "1024.00"}, {"round(2.5)", "3.00"},
      {"sin(PI / 2)", "1.00"}, {"atan2(1, 1), 4", "0.7854"}, {"floor(-2.5)", "-3.00"}, {"bitRead(5, 2)", "1"}, {"bit(4)", "16"}, {"highByte(0x1234)", "18"}, {"lowByte(0x1234)", "52"},
      {"isDigit('5')", "1"}, {"isAlpha('5')", "0"}, {"atoi(\"-42x\")", "-42"}, {"atof(\"2.75\")", "2.75"}, {"strcmp(\"a\", \"b\")", "-1"}, {"isnan(NAN)", "1"},
  };
  for (const auto &[expression, expected] : cases) {
    INFO(expression);
    CHECK(printedValue(expression) == expected);
  }
  CHECK(outputOf("byte b = 0; bitSet(b, 3); bitWrite(b, 0, 1); bitClear(b, 3); bitToggle(b, 7); Serial.print(b);") == "129");
  CHECK(outputOf("int low = 100, high = -1; for (int i = 0; i < 1000; i++) { int r = random(5, 10); low = min(low, r); high = max(high, r); } Serial.print(low); Serial.print(high); randomSeed(4); int a = random(1000); randomSeed(4); Serial.print(a == random(1000));") == "591");
}

TEST_CASE("lines with # work", "[mcu]") {
  CHECK(printedValue("LED * 2", "#define LED 13") == "26");
  CHECK(printedValue("SQUARE(3 + 1)", "#define SQUARE(x) ((x) * (x))") == "16");
  CHECK(printedValue("V", "#include <Arduino.h>\n#ifdef ESP32\n#define V 32\n#else\n#define V 8\n#endif") == "32");
  CHECK(printedValue("V", "#define A 3\n#if A > 2 && defined(A)\nint V = 1;\n#elif A\nint V = 2;\n#else\nnonsense here\n#endif /* end */ // x") == "1");
}

TEST_CASE("texts over several lines, as pages of a board have", "[mcu][language]") {
  CHECK(outputOf("Serial.print(page); Serial.print(sizeof(page));", "const char page[] PROGMEM = R\"rawliteral(<p class=\"a\">\n  \\n)\" </p>)rawliteral\";") == "<p class=\"a\">\n  \\n)\" </p>26");
  CHECK(outputOf("String s = R\"(a\"b)\"; Serial.print(s + R\"()\");") == "a\"b");
}

TEST_CASE("a function can take a function first", "[mcu][language]") {
  CHECK(outputOf("Serial.print(twice(add, 4));", "int twice(int (*f)(const int *, int), int x) { return f(&x, x); }\nint add(const int *a, int b) { return *a + b; }") == "8");
}

TEST_CASE("a class can be announced before it is written", "[mcu][language]") {
  CHECK(outputOf("A a; B b; Serial.print(a.of(&b)); Serial.print(a.make().n);", "class B;\nclass A { public: int of(B *b); B make(); };\nclass B { public: int n = 4; };\nint A::of(B *b) { return b->n; }\nB A::make() { B b; b.n = 9; return b; }") == "49");
}

TEST_CASE("functions and templates share a name, and a loop makes what it needs", "[mcu][language]") {
  const std::string shared = "struct V { int n; };\nstruct W : public V { };\nint f(const V &v, int *to, int size) { return size; }\nint f(const V &v, const String &s) { return -1; }\ntemplate <size_t N> int f(const V &v, int (&to)[N]) { return f(v, to, N); }";
  CHECK(outputOf("W v; int b[25]; Serial.print(f(v, b)); Serial.print(f(v, \"text\"));", shared) == "25-1");
  CHECK(outputOf("for (Twice t : all) Serial.print(t.n);", "class Twice { public: int n; Twice(int x) : n(2 * x) { } };\nint all[] = {1, 2, 3};") == "246");
  CHECK(outputOf("char b[4]; Serial.print(strlcpy(b, \"abcdef\", sizeof(b))); Serial.print(b);") == "6abc");
}
