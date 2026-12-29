// SPDX-License-Identifier: GPL-3.0-or-later
// Functions as values, classes from classes, operators, templates and memory.
#include "sketch.h"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

std::string errorOf(const std::string &before, const std::string &body = "") {
  const mcu::Compiled result = mcu::compile(before + "\nvoid setup() {\n" + body + "\n}\nvoid loop() { }", mcu::esp32());
  return result.errors.empty() ? "" : std::to_string(result.errors[0].line) + ": " + result.errors[0].text;
}

} // namespace

TEST_CASE("a variable can hold a function", "[mcu][values]") {
  const std::string two = "int twice(int x) { return 2 * x; }\nint next(int x) { return x + 1; }\nvoid hi() { Serial.print(\"hi\"); }\n";
  CHECK(outputOf("int (*f)(int) = twice; Serial.print(f(4)); f = &next; Serial.print(f(4)); Serial.print((*f)(7)); void (*g)() = hi; g(); if (f == next) Serial.print('=');", two) == "858hi=");
  CHECK(outputOf("for (int i = 0; i < 3; i++) Serial.print(all[i](10));", two + "int none(int) { return 0; }\nint (*all[])(int) = {twice, next, none};") == "20110");
  CHECK(outputOf("Serial.print(use(twice, 5)); Serial.print(use2(next, 5));", two + "typedef int (*Rule)(int);\nusing Other = int (*)(int);\nint use(Rule r, int x) { return r(x); }\nint use2(Other r, int x) { return r ? r(x) : 0; }\n") == "106");
  CHECK(outputOf("Serial.print(use(5, twice)); Serial.print(menu[1].run(1));", two + "int use(int x, int f(int)) { return f(x); }\nstruct Entry { const char *name; int (*run)(int); };\nEntry menu[] = {{\"a\", twice}, {\"b\", next}};\n") == "102");
  CHECK(outputOf("Shape s; s.when = hi; s.when();", two + "struct Shape { void (*when)() = nullptr; };") == "hi");
  // Of several functions with one name the one that has the right type.
  CHECK(outputOf("void (*f)(float) = show; f(1);", "void show(int) { Serial.print('i'); }\nvoid show(float) { Serial.print('f'); }") == "f");
  CHECK(outputOf("void (*f)() = nullptr; f();").starts_with("line 4: This function is not set"));
  CHECK(errorOf(two, "void (*f)() = twice;").starts_with("6: The variable needs a function"));
  CHECK(errorOf(two, "hi;") == "6: The function hi needs brackets: hi()");
  CHECK(errorOf(two, "int x = twice;").starts_with("6: "));
}

TEST_CASE("functions without a name", "[mcu][values]") {
  CHECK(outputOf("auto f = [](int a, int b) { return a * b; }; Serial.print(f(3, 4)); auto g = [](float x) -> int { return x; }; Serial.print(g(2.9)); [] { Serial.print('!'); }();") == "122!");
  CHECK(outputOf("int n = 5; auto add = [n](int x) { return x + n; }; n = 100; Serial.print(add(1)); auto more = [&n]() { n++; }; more(); more(); Serial.print(n);") == "6102");
  CHECK(outputOf("int a = 1, b = 2; String s = \"x\"; auto all = [=]() { return s + String(a + b); }; auto set = [&] { a = 7; s += \"y\"; }; set(); Serial.print(all()); Serial.print(a); Serial.print(s);") == "x37xy");
  CHECK(outputOf("std::function<int(int)> f = make(10); Serial.print(f(5)); f = make(20); Serial.print(f(5)); f = nullptr; Serial.print(f ? 1 : 0);", "#include <functional>\nstd::function<int(int)> make(int n) { return [n](int x) { return n + x; }; }") == "15250");
  CHECK(outputOf("Lamp l; l.start(); l.when(3); Serial.print(l.count);", "#include <functional>\nclass Lamp { public: int count = 1; std::function<void(int)> when; void start() { when = [this](int n) { count += n; add(); }; } void add() { count *= 10; } };") == "40");
  // One in another, static variables and constants of the function around.
  CHECK(outputOf("const int k = 3; static int s = 4; int v = 5; auto f = [v]() { auto g = [v]() { return v * k + s; }; return g(); }; Serial.print(f());") == "19");
  CHECK(errorOf("", "int n = 1; auto f = []() { return n; };") == "3: n belongs to the function around this one. Write it into the brackets: [n] for its value now, or [&n] for the variable itself.");
  CHECK(errorOf("", "int n = 1; void (*f)() = [n]() { };").starts_with("3: The variable needs a plain function"));
  CHECK(errorOf("", "int n = 1; auto f = [n]() { n = 2; };").starts_with("3: n is a copy"));
}

TEST_CASE("closures do not fill the memory, and none in use is lost", "[mcu][values]") {
  CHECK(outputOf("std::function<int()> kept = [] { return 0; }; for (int i = 0; i < 20000; i++) { String s = String(i); int big[20]; big[3] = i; std::function<int()> f = [big, s]() { return big[3] + s.length(); }; if (i == 5) kept = f; if (f() < 0) return; } Serial.print(kept());", "#include <functional>") == "6");
}

TEST_CASE("a class can be made from another one", "[mcu][values]") {
  const std::string shapes = R"(class Shape {
public:
  Shape(const char *name) : name_(name) { }
  virtual ~Shape() { }
  virtual float area() const { return 0; }
  void show() { Serial.printf("%s %.1f;", name_, area()); }
  int seen = 0;
protected:
  const char *name_;
};
class Box : public Shape {
public:
  Box(float w, float h) : Shape("box"), w_(w), h_(h) { seen = 1; }
  float area() const override { return w_ * h_; }
protected:
  float w_, h_;
};
class Square : public Box {
public:
  Square(float a) : Box(a, a) { name_ = "square"; }
  float area() const override { return Box::area() + 0.5; }
};
)";
  CHECK(outputOf("Box b(2, 3); Square q(2); Shape s(\"none\"); Shape *all[] = {&b, &q, &s}; for (Shape *p : all) p->show(); use(q); Serial.print(q.seen);", shapes + "void use(const Shape &s) { Serial.print(s.area()); }") == "box 6.0;square 4.5;none 0.0;4.501");
  // A copy into the first class is one of the first class.
  CHECK(outputOf("Box b(2, 3); Shape s = b; Serial.print(s.area()); s = b; Serial.print(s.area()); Shape *p = &s; *p = b; Serial.print(p->area()); Serial.print(p->seen);", shapes) == "0.000.000.001");
  // Without virtual, the type of the variable decides.
  CHECK(outputOf("B b; A *a = &b; Serial.print(a->f()); Serial.print(b.f()); Serial.print(b.x + b.y); Serial.print(sizeof(B));", "struct A { int x = 1; int f() { return 1; } };\nstruct B : A { int y = 2; int f() { return 2; } };") == "1238");
  CHECK(outputOf("B b; A *a = &b; a->go(); Serial.print(b.two(1)); Serial.print(b.K);", "class A { public: enum { K = 7 }; void go() { step(); } virtual void step() = 0; int two(int) { return 5; } };\nclass B : public A { public: void step() { Serial.print('s'); } };") == "s57");
  // Virtual functions that begin only in the second class.
  CHECK(outputOf("C c; B *b = &c; A *a = &c; Serial.print(b->f()); Serial.print(a->x);", "struct A { int x = 3; };\nstruct B : public A { virtual int f() { return 1; } };\nstruct C : public B { int f() override { return 2; } };") == "23");
  CHECK(errorOf("class A { public: virtual void f() = 0; };", "A a;").starts_with("3: A A cannot be made: its function f"));
  CHECK(errorOf(shapes, "Box b(1, 2); b.w_ = 3;").ends_with("w_ is protected: only the functions of Box and of the classes made from it can use it."));
  CHECK(errorOf("class A { int x; };\nclass B : public A { public: int f() { return x; } };") == "2: x is private: only the functions of A can use it.");
  CHECK(errorOf("class A { public: void f() { } };\nclass B : public A { void f(int) override { } };").starts_with("2: The function f says override"));
  CHECK(errorOf("class A : public B { };").starts_with("1: The class B is unknown"));
  CHECK(errorOf("struct A { };\nstruct B { };\nstruct C : public A, public B { };").starts_with("3: "));
}

TEST_CASE("everything that shows texts is a Print", "[mcu][values]") {
  CHECK(outputOf("Count c; report(c); report(Serial); Serial.print(c.n);", "#include <Print.h>\nclass Count : public Print { public: int n = 0; size_t write(uint8_t) override { n++; return 1; } };\nvoid report(Print &out) { out.print(\"a = \"); out.println(12); out.printf(\"%d\", 5); }") == "a = 12\n59");
}

TEST_CASE("classes have operators", "[mcu][values]") {
  const std::string v = R"(struct V {
  float x, y;
  V operator+(const V &o) const { return V{x + o.x, y + o.y}; }
  V operator-() const { return {-x, -y}; }
  V &operator+=(const V &o) { x += o.x; y += o.y; return *this; }
  bool operator==(const V &o) const { return x == o.x && y == o.y; }
  float &operator[](int i) { return i == 0 ? x : y; }
  V &operator++() { x++; return *this; }
  V operator++(int) { V old = *this; x++; return old; }
  explicit operator bool() const { return x != 0 || y != 0; }
};
V operator*(float k, const V &v) { return {k * v.x, k * v.y}; }
V operator*(const V &v, float k) { return k * v; }
)";
  CHECK(outputOf("V a{1, 2}, b{3, 4}; V c = a + b + a; Serial.print(c.x); c += a; Serial.print(c.y); Serial.print(-c.x); Serial.print((2 * a + b * 0.5).y);", v) == "5.0010.00-6.006.00");
  CHECK(outputOf("V a{1, 2}; a[1] = 9; a[0] += 1; Serial.print(a.x + a.y); Serial.print(a == V{2, 9}); if (a) Serial.print('t'); if (!V{0, 0}) Serial.print('f'); V d = a++; Serial.print((++a).x - d.x);", v) == "11.001tf2.00");
  CHECK(outputOf("int n = 5; std::function<void()> f = [&n]() { return n++; }; f(); f(); std::function<float(int)> half = [](int x) { return x * 2; }; Serial.print(n); Serial.print(half(3)); (n > 6 ? n : n) = 1; Serial.print(n);", "#include <functional>") == "76.001");
  CHECK(outputOf("Add f(3); Serial.print(f(4)); T t; Serial.print(t + 1); float x = t; Serial.print(x); String s = t; Serial.print(s);", "struct Add { int n; Add(int k) : n(k) { } int operator()(int x) { return x + n; } };\nstruct T { operator float() const { return 1.5; } operator String() const { return \"T\"; } };") == "72.501.50T");
  CHECK(outputOf("Box b = 4; b = 5; Serial.print(b.v); Serial.print(sum(7, 8));", "struct Box { int v; Box(int n) : v(n) { } };\nint sum(Box a, const Box &b) { return a.v + b.v; }") == "515");
  CHECK(errorOf(v, "V a{1, 2}; V b = a - a;") == "16: V has no operator -.");
  CHECK(errorOf(v, "V a{1, 2}; if (a < a) { }") == "16: V has no operator <.");
}

TEST_CASE("a class decides how it is copied", "[mcu][values]") {
  const std::string note = "struct Note { int v = 0; Note() { } Note(const Note &o) : v(o.v + 1) { } Note &operator=(const Note &o) { v = o.v + 10; return *this; } };\nstruct Two { int a = 5; Note n; Note m[2]; };\nNote kept;\nNote give() { return kept; }\nint take(Note n) { return n.v; }\n";
  CHECK(outputOf("Note a; Note b = a; Serial.print(b.v); a = b; Serial.print(a.v); Serial.print(take(a)); Serial.print(give().v); Two t; Two u = t; Serial.print(u.n.v + u.m[1].v + u.a); u = t; Serial.print(u.m[0].v);", note) == "111121710");
}

TEST_CASE("templates of functions", "[mcu][values]") {
  const std::string most = "template <typename T> T biggest(T a, T b) { return a > b ? a : b; }\n";
  CHECK(outputOf("Serial.print(biggest(3, 4)); Serial.print(biggest(1.5, 0.5)); Serial.print(biggest(String(\"a\"), String(\"b\"))); Serial.print(biggest<float>(1, 2.5));", most) == "41.50b2.50");
  CHECK(outputOf("int a[] = {4, 5, 6}; Serial.print(sum(a, 3)); float f[2] = {0.5, 1}; Serial.print(sum(f, 2)); swapThem(a[0], a[2]); Serial.print(a[0]);", "template <class T> T sum(const T *all, int n) { T s = 0; for (int i = 0; i < n; i++) s += all[i]; return s; }\ntemplate <typename T> void swapThem(T &a, T &b) { T c = a; a = b; b = c; }") == "151.506");
  CHECK(outputOf("Serial.print(times<3>(5)); Serial.print(power<4>(2));", "template <int N> int times(int x) { return N * x; }\ntemplate <int N, typename T> T power(T x) { T r = 1; for (int i = 0; i < N; i++) r *= x; return r; }") == "1516");
  CHECK(errorOf(most, "biggest(1, 2.5);").starts_with("4: T cannot be"));
  CHECK(errorOf("template <int N> int f() { return f<N + 1>(); }", "f<1>();").find("too many") != std::string::npos);
}

TEST_CASE("templates of classes", "[mcu][values]") {
  const std::string ring = R"(const int SIZE = 4;
template <typename T, int N = 3> class Ring {
public:
  void push(T v) { all_[at_++ % N] = v; }
  T first() const;
  int size() const { return N; }
  Ring &clear() { at_ = 0; return *this; }
private:
  T all_[N];
  int at_ = 0;
};
template <typename T, int N> T Ring<T, N>::first() const { return all_[0]; }
Ring<int, SIZE> whole;
Ring<String> text;
template <typename T> int sizeOfRing(const Ring<T> &r) { return r.size(); }
)";
  CHECK(outputOf("whole.push(7); text.push(\"t\"); Serial.print(whole.first()); Serial.print(text.first()); Serial.print(whole.size()); Serial.print(sizeOfRing(text)); whole.clear().push(9); Serial.print(whole.first());", ring) == "7t439");
  CHECK(outputOf("Pair<int, Pair<char, float>> p{1, {'c', 2.5}}; Serial.print(p.b.a); Serial.print(p.b.b); Special s; s.a = 3; Serial.print(s.sum());", "template <typename A, typename B> struct Pair { A a; B b; };\ntemplate <typename T> struct Base { T a = 1; T twice() { return 2 * a; } };\nstruct Special : public Base<int> { int sum() { return a + twice(); } };") == "c2.509");
  CHECK(errorOf("template <typename T> struct A { A<A<T>> *next; };", "A<int> a;").find("too many") != std::string::npos);
  CHECK(errorOf("template <typename T> struct A { };", "A a;") != "");
}

TEST_CASE("memory can be taken and given back", "[mcu][values]") {
  CHECK(outputOf("int *p = new int; *p = 5; int *a = new int[3]; a[2] = 7; P *q = new P(4); Serial.print(*p + a[2] + a[0] + q->v); delete p; delete[] a; delete q; P *l = new P[2]; Serial.print(l[1].v); delete[] l; delete (int *)nullptr;", "struct P { int v; P(int n = 9) : v(n) { } };") == "169");
  CHECK(outputOf("Node *first = nullptr; for (int i = 0; i < 3; i++) { Node *n = new Node; n->v = i; n->next = first; first = n; } while (first) { Serial.print(first->v); Node *next = first->next; delete first; first = next; }", "struct Node { int v; String s = \"x\"; Node *next; };") == "210");
  CHECK(outputOf("char *t = (char *)malloc(10); strcpy(t, \"abc\"); Serial.print(t); free(t); int *n = (int *)calloc(4, sizeof(int)); Serial.print(n[3]); free(n); Serial.print(malloc(1000000) == NULL);") == "abc01");
  CHECK(outputOf("for (int i = 0; i < 1000; i++) { int *p = new int[1000]; p[0] = i; delete[] p; } Serial.print(\"ok\");") == "ok");
  CHECK(outputOf("while (true) new int[1000];").starts_with("line 4: The memory is full"));
  CHECK(outputOf("int *p = new int; delete p;\ndelete p;").starts_with("line 5: This memory was given back already"));
  CHECK(outputOf("int x; int *p = &x; delete p;").starts_with("line 4: This was not made with new"));
  CHECK(outputOf("uint32_t a = ESP.getFreeHeap(); char *p = new char[1000]; uint32_t b = ESP.getFreeHeap(); delete[] p; Serial.print(a - b >= 1000 && a == ESP.getFreeHeap());") == "1");
}

TEST_CASE("std::vector and std::array", "[mcu][values]") {
  CHECK(outputOf("std::vector<int> v; for (int i = 0; i < 100; i++) v.push_back(i * i); Serial.print(v.size()); Serial.print(v[99]); v.pop_back(); Serial.print(v.back()); int s = 0; for (int x : v) s += x; Serial.print(s); for (auto &x : v) x = 1; Serial.print(v.front()); v.clear(); Serial.print(v.empty());", "#include <vector>") == "1009801960431854911");
  CHECK(outputOf("std::vector<String> v = {\"b\", \"c\", \"a\"}; std::sort(v.begin(), v.end()); for (const String &s : v) Serial.print(s); std::vector<String> w = v; w[0] = \"x\"; Serial.print(v[0]); v.erase(v.begin() + 1); v.insert(v.begin(), \"z\"); for (auto it = v.begin(); it != v.end(); ++it) Serial.print(*it);", "#include <vector>\n#include <algorithm>") == "abcazac");
  CHECK(outputOf("std::vector<std::vector<int>> m(3, std::vector<int>(2, 7)); m[1][1] = 1; auto n = m; n[0][0] = 5; Serial.print(m[0][0]); Serial.print(m[1][1]); Serial.print(sum(n)); m.resize(1); Serial.print(m.size());", "#include <vector>\nint sum(std::vector<std::vector<int>> v) { int s = 0; for (auto &r : v) for (int x : r) s += x; v[0][0] = 0; return s; }") == "71341");
  CHECK(outputOf("std::vector<P> v; v.push_back({1, 2}); v.push_back(P{3, 4}); v.emplace_back(P{5, 6}); Serial.print(v[1].y + v[2].x); std::sort(v.begin(), v.end(), [](const P &a, const P &b) { return a.x > b.x; }); Serial.print(v[0].x);", "#include <vector>\n#include <algorithm>\nstruct P { int x, y; };") == "95");
  CHECK(outputOf("std::array<int, 3> a = {3, 1, 2}; std::sort(a.begin(), a.end()); for (int x : a) Serial.print(x); Serial.print(a.size()); auto b = a; b[0] = 9; Serial.print(a[0]);", "#include <array>\n#include <algorithm>") == "12331");
  CHECK(outputOf("vector<int> v{1, 2}; Serial.print(v.size() + max(1, 2));", "#include <vector>\nusing namespace std;") == "4");
  CHECK(outputOf("std::vector<std::function<int()>> f; for (int i = 0; i < 3; i++) f.push_back([i]() { return i * 2; }); for (auto &g : f) Serial.print(g());", "#include <vector>\n#include <functional>") == "024");
  CHECK(outputOf("std::vector<int> v(3);\nv[3] = 1;", "#include <vector>") == "line 5: The index 3 is outside of the vector. It has 3 places: 0 to 2.");
  CHECK(outputOf("std::vector<int> v;\nwhile (true) v.push_back(1);", "#include <vector>") == "line 5: The memory is full.");
  // Those that nobody needs any more are cleared away.
  CHECK(outputOf("int s = 0; for (int i = 0; i < 3000; i++) { std::vector<String> v; for (int k = 0; k < 10; k++) v.push_back(String(k)); s += v[9].toInt(); } Serial.print(s);", "#include <vector>") == "27000");
  CHECK(errorOf("std::vector<int> v;").starts_with("1: std::vector needs its library. Write at the top: #include <vector>"));
}

TEST_CASE("texts that are an array of char", "[mcu][values]") {
  CHECK(outputOf("char a[] = \"  one, two,,three \"; for (char *p = strtok(a, \", \"); p; p = strtok(NULL, \", \")) { Serial.print(p); Serial.print('|'); }") == "one|two|three|");
  CHECK(outputOf("Serial.print(strstr(\"hello world\", \"o w\")); Serial.print(strstr(\"abc\", \"x\") == NULL); Serial.print(strchr(\"abc\", 'b')); char *end; Serial.print(strtol(\" -42xyz\", &end, 10)); Serial.print(end); Serial.print(strtol(\"0x1F\", NULL, 0));") == "o world1bc-42xyz31");
  CHECK(outputOf("const char *t = \"abcdef\"; int i = 2; const char *p = t + i; Serial.print(p); Serial.print(*(t + i)); while (p != t) p--; Serial.print(p);") == "cdefcabcdef");
  CHECK(errorOf("", "char a[4]; if (a == \"on\") { }").starts_with("3: This compares two addresses"));
}

TEST_CASE("types inside of a class", "[mcu][values]") {
  const std::string fsm = "class Fsm {\npublic:\n  enum State { Idle, Busy };\n  typedef void (*Listener)(State);\n  using Number = float;\n  void onChange(Listener l) { l_ = l; }\n  void go(State s);\n  Number half(Number x) { return x / 2; }\nprivate:\n  Listener l_ = nullptr;\n};\nvoid Fsm::go(State s) { Listener now = l_; if (now) now(s); }\n";
  CHECK(outputOf("Fsm f; f.go(Fsm::Busy); f.onChange([](Fsm::State s) { Serial.print((int)s); }); f.go(Fsm::Busy); Fsm::Number n = f.half(5); Serial.print(n);", fsm) == "12.50");
  CHECK(outputOf("Node *n = add(add(NULL, 1), 2); Serial.print(n->v + n->next->v); const Node &r = *n; Serial.print(r.v);", "typedef struct node { int v; struct node *next; } Node;\nNode *add(Node *first, int v) { Node *n = (Node *)malloc(sizeof(Node)); n->v = v; n->next = first; return n; }") == "32");
}

// The .txt files are what the same programs wrote after a real C++ compiler
// (MSVC, with a Serial made from printf) had translated them.
TEST_CASE("programs give the same as with a real compiler", "[mcu][values]") {
  const auto content = [](const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file);
    std::string text{std::istreambuf_iterator<char>(file), {}};
    std::erase(text, '\r');
    return text;
  };
  for (const std::string name : {"classes", "containers", "operators", "patterns", "idioms", "texts", "copies"}) {
    INFO(name);
    Sketch s(content(std::filesystem::path(LANGUAGE) / (name + ".ino")));
    s.until(20 * Sketch::kSecond);
    CHECK_FALSE(s.machine.error());
    std::string text = s.machine.takeOutput();
    std::erase(text, '\r');
    CHECK(text == content(std::filesystem::path(LANGUAGE) / (name + ".txt")));
  }
}

TEST_CASE("the values of a struct can have names", "[mcu][values]") {
  const std::string before = "struct In { int x; int y = 4; };\nstruct Pin { int number; const char *name; In in; float f; };";
  CHECK(outputOf("Pin p = {.number = 3, .in = {.y = 7}, .f = 1.5}; Serial.print(p.number); Serial.print(p.name == NULL); Serial.print(p.in.x); Serial.print(p.in.y); Serial.print(p.f); Pin all[] = {{.number = 1}, {.number = 2, .in{5}}}; Serial.print(all[1].in.x); Serial.print(all[0].in.y);", before) == "31071.5054");
  const auto mistake = [&](const std::string &line) {
    const mcu::Compiled c = mcu::compile(before + "\nvoid setup() {\n" + line + "\n}\nvoid loop() { }", mcu::esp32());
    return c.errors.empty() ? std::string() : std::to_string(c.errors[0].line) + ": " + c.errors[0].text;
  };
  CHECK(mistake("Pin p = {.f = 1, .number = 2};") == "4: number must come earlier: the names have to be in the order of the struct Pin.");
  CHECK(mistake("Pin p = {.size = 1};") == "4: The struct Pin has no size.");
  CHECK(mistake("Pin p = {.number = 1, \"a\"};") == "4: Either all values of this list have names, or none.");
  CHECK(mistake("int a[2] = {.x = 1};").starts_with("4: Names inside of a list are only"));
}
