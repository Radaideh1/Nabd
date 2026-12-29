// SPDX-License-Identifier: GPL-3.0-or-later
#include "sketch.h"

namespace {

std::string errorOf(const std::string &before, const std::string &body = "") {
  const mcu::Compiled result = mcu::compile(before + "\nvoid setup() {\n" + body + "\n}\nvoid loop() { }", mcu::esp32());
  return result.errors.empty() ? "" : std::to_string(result.errors[0].line) + ": " + result.errors[0].text;
}

const std::string kCounter = R"(class Counter {
public:
  Counter(int start = 10) : value_(start) { made++; }
  void add(int n = 1) { value_ += n; }
  int value() const { return value_; }
  static int made;
  static const int kMost = 3;
private:
  int value_;
};
int Counter::made = 0;
)";

} // namespace

TEST_CASE("objects of a class have their own fields and functions", "[mcu]") {
  CHECK(outputOf("a.add(); a.add(5); b.add(); Serial.printf(\"%d %d %d %d\", a.value(), b.value(), Counter::made, Counter::kMost);", kCounter + "Counter a;\nCounter b(20);") == "16 21 2 3");
  // In a function, in an array, through a pointer and a reference.
  CHECK(outputOf("Counter c(1); Counter *p = &c; p->add(); twice(c); Serial.print(c.value());", kCounter + "void twice(Counter &c) { c.add(c.value()); }") == "4");
  CHECK(outputOf("Counter all[3] = {1, Counter(5)}; all[2].add(); for (Counter &c : all) { c.add(); Serial.print(c.value()); Serial.print(' '); } Serial.print(sizeof(all));", kCounter) == "2 6 12 12");
  CHECK(outputOf("Counter a = Counter(7), b = 8, c{9}, d = a; a.add(); Serial.printf(\"%d %d %d %d\", a.value(), b.value(), c.value(), d.value());", kCounter) == "8 8 9 7");
  CHECK(outputOf("Serial.print(Counter(5).value()); Counter c = make(6); Serial.print(c.value());", kCounter + "Counter make(int n) { Counter c(n); c.add(); return c; }") == "57");
  // One that is static in a function starts once.
  CHECK(outputOf("next(); next(); Serial.print(next()); Serial.print(Counter::made);", kCounter + "int next() { static Counter c(5); c.add(); return c.value(); }") == "81");
}

TEST_CASE("functions of a class can be written outside of it", "[mcu]") {
  const std::string button = R"(class Button {
  public:
    enum Edge { NONE, PRESSED = 4 };
    Button(uint8_t pin);
    void begin();
    Edge read(unsigned long now, bool down);
  private:
    uint8_t pin_;
    bool last_ = false;
    unsigned long since_ = 0;
};
Button::Button(uint8_t pin) : pin_(pin) { }
void Button::begin() { pinMode(pin_, INPUT_PULLUP); }
Button::Edge Button::read(unsigned long now, bool down) {
  if (down == last_ || now - since_ < 20) return NONE;
  this->last_ = down; since_ = now;
  return down ? PRESSED : NONE;
}
Button button(4);
)";
  CHECK(outputOf("button.begin(); Serial.print(button.read(100, true)); Button::Edge e = button.read(105, false); Serial.print(e == Button::NONE); Serial.print(button.read(200, false)); if (button.read(300, true) == Button::PRESSED) Serial.print('p');", button) == "410p");
}

TEST_CASE("fields start with the values of the class", "[mcu]") {
  CHECK(outputOf("P p; P q = {5}; P r[2]; Serial.printf(\"%d %d %d %d %.1f %s\", p.x, p.y, q.x, r[1].y, q.z, r[0].name.c_str());", "struct P { int x = 1; int y = x + 1; float z = 2.5; String name = \"abc\"; };") == "1 2 5 2 2.5 abc");
  // Fields that are objects themselves.
  CHECK(outputOf("Pair p(3); Serial.printf(\"%d %d %d\", p.a.value(), p.b.value(), p.c[1].value());", kCounter + "struct Pair { Counter a, b; Counter c[2]; Pair(int n) : b(n) { a.add(); } };") == "11 3 10");
  CHECK(outputOf("Box b; Serial.print(b.c.value());", kCounter + "struct Box { Counter c = Counter(4); };") == "4");
  // A name of the function hides a field, and a field hides a name of the program.
  CHECK(outputOf("X x; x.set(5); Serial.print(x.v); Serial.print(v); Serial.print(x.twice());", "int v = 1; struct X { int v; void set(int v) { this->v = v; } int twice() { return 2 * v; } };") == "5110");
}

TEST_CASE("functions with one name are chosen by their values", "[mcu]") {
  const std::string shows = "void show(int v) { Serial.print(\"i\"); }\nvoid show(float v) { Serial.print(\"f\"); }\nvoid show(const char *v) { Serial.print(\"t\"); }\nvoid show(String v, int n) { Serial.print(\"S\"); }\nvoid show(bool v) { Serial.print(\"b\"); }\n";
  CHECK(outputOf("show(1); show(1.5f); show(\"a\"); show(\"a\", 2); show(true); show('c'); show(2.5);", shows) == "iftSbif");
  CHECK(outputOf("V a(2), b(1.0f, 2.0f); Serial.printf(\"%.0f %.0f\", a.x, b.y); a.set(b); Serial.printf(\" %.0f\", a.y);", "struct V { float x, y; V(float v) : x(v), y(v) {} V(float a, float b) : x(a), y(b) {} void set(float v) { x = v; } void set(const V &o) { x = o.x; y = o.y; } };") == "2 2 2");
}

TEST_CASE("typedef and using give a type another name", "[mcu]") {
  CHECK(outputOf("reading r = {3, 4}; count n = 300; name_t t = \"abc\"; Mode m = ON; small s = 200; Serial.printf(\"%d %d %s %d %d\", r.b, n, t, m, s);", "typedef struct { int a, b; } reading;\ntypedef uint16_t count;\ntypedef char name_t[8];\ntypedef enum { OFF, ON } Mode;\nusing small = byte;") == "4 300 abc 1 200");
  CHECK(outputOf("float f = 2.9; Serial.print(static_cast<int>(f));") == "2");
}

TEST_CASE("mistakes with classes are explained", "[mcu]") {
  CHECK(errorOf(kCounter + "Counter a;", "a.value_ = 5;") == "14: value_ is private: only the functions of Counter can use it.");
  CHECK(errorOf(kCounter + "Counter a;", "a.ad(5);") == "14: Counter has no function ad(). Do you mean add()?");
  CHECK(errorOf(kCounter + "Counter a;", "a.add;") == "14: The function add needs brackets: add()");
  CHECK(errorOf(kCounter + "Counter a(1, 2);") == "12: Counter() needs 0 to 1 value, but 2 are given.");
  CHECK(errorOf(kCounter + "Counter *a;", "a.add();") == "14: This is a pointer: write -> and not a point.");
  CHECK(errorOf(kCounter, "Counter::add(1);") == "14: add() needs an object: write the name of a variable and a point before it.");
  CHECK(errorOf("class A { public: A(int x) { } };\nA a;") == "2: A A needs values: write them in ( ) after the name of the variable.");
  CHECK(errorOf("class A { void f(); };\nvoid A::g() { }") == "2: The class A has no function g with these parameters. It must be announced inside of the class.");
  CHECK(errorOf("void a();", "a();") == "1: The function a is announced, but it is written nowhere.");
  CHECK(errorOf("class A { public: void f(); };\nA a;", "a.f();") == "1: The function A::f is announced, but it is written nowhere.");
  CHECK(errorOf("class A { A inner; };").starts_with("1: The field inner cannot be of the type that it belongs to."));
  CHECK(errorOf("class A : public B { };").starts_with("1: The class B is unknown"));
  CHECK(errorOf("class A { ~A() { } };").empty());
  CHECK(errorOf("class A { public: static int f() { return x; } int x; };") == "1: x belongs to an object, which a static function does not have.");
  CHECK(errorOf("class A { public: int x; };", "A a; a.xx = 1;") == "3: The struct A has no field xx. Do you mean x?");
  CHECK(errorOf("void f(int a) { }\nvoid f(int b) { }") == "2: The function f is written twice, first on line 1.");
  CHECK(errorOf("void f(int a) { }\nvoid f(String b) { }", "f(1, 2);") == "4: There is no f() for 2 values.");
}

TEST_CASE("a String in an object lives as long as the object", "[mcu]") {
  CHECK(outputOf("Log l; for (int i = 0; i < 3000; i++) { String s = String(i) + \"abcdefghijklmnop\"; l.keep(s); } Serial.print(l.last); Serial.print(l.first);", "class Log { public: String first, last; void keep(String s) { if (first == \"\") first = s; last = s; } };") == "2999abcdefghijklmnop0abcdefghijklmnop");
}

TEST_CASE("a class can have functions that are templates", "[mcu][class]") {
  const std::string store = R"(
    class Store {
    public:
      template <typename T> const T &put(int at, const T &value) { memcpy(data + at, &value, sizeof(T)); count++; return value; }
      template <typename T> T &get(int at, T &value) { memcpy(&value, data + at, sizeof(T)); return value; }
      template <typename T> T read(int at) { T value; return get(at, value); }
      template <typename T> int twice(T value) { put(0, value); return size(value) * 2; }
      template <typename T> int size(T value) const { return sizeof(T); }
      template <typename T> static T larger(T a, T b) { return a > b ? a : b; }
      int count = 0;
    private:
      template <class T> int hidden(T value) { return 1; }
      uint8_t data[32];
    };
    struct Pair { int a; float b; };
    Store store;)";
  CHECK(outputOf("Pair p = {7, 1.5f}, q; store.put(4, p); store.get(4, q); Serial.println(q.a); Serial.println(q.b); Serial.println(store.read<int>(4)); Serial.println(store.count);", store) == "7\n1.50\n7\n1\n");
  CHECK(outputOf("Store *s = &store; Serial.println(s->twice((uint16_t)3)); Serial.println(s->read<uint16_t>(0)); Serial.println(Store::larger(2, 5)); Serial.println(Store::larger<float>(2, 5.5f)); Serial.println(store.larger('a', 'b'));", store) == "4\n3\n5\n5.50\nb\n");
  CHECK(outputOf("More m; Serial.println(m.both(1)); Serial.println(m.read<char>(0));", store + "class More : public Store { public: int both(long long v) { return size(v) + twice<char>('a'); } };") == "10\na\n");
  CHECK(errorOf(store, "store.hidden(1);").find("hidden() is private") != std::string::npos);
  CHECK(errorOf(store, "store.read(1);").find("T cannot be found out") != std::string::npos);
}

TEST_CASE("the values of a template in a class can be types and numbers", "[mcu][class]") {
  const std::string leds = R"(
    struct Red { static const int order = 1; };
    struct Blue { static const int order = 2; };
    class Strips {
    public:
      template <class Kind, int pin, int first> int &add(int *data, int count) { sum = Kind::order * 1000 + pin * 10 + first + count; return sum; }
      template <class Kind, int pin> int &add(int *data, int count) { return add<Kind, pin, 7>(data, count); }
      int sum = 0;
    };
    Strips strips;
    const int kPin = 5; int data[3];)";
  CHECK(outputOf("Serial.println(strips.add<Red, 4, 2>(data, 3)); Serial.println(strips.add<Blue, kPin>(data, 0)); int a = 3; Serial.println(a < strips.sum);", leds) == "1045\n2057\n1\n");
}

TEST_CASE("a class template can have functions that are templates", "[mcu][class]") {
  CHECK(outputOf("Box<int> b; b.value = 5; Serial.println(b.plus(2.5)); Serial.println(b.as<char>(60));", "template <class T> struct Box { T value; template <class U> U plus(U other) { return value + other; } template <class U> U as(int more) { return (U)(value + more); } };") == "7.50\nA\n");
}
