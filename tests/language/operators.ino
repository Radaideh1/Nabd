struct Timer {
  unsigned long last = 0; int every;
  Timer(int e) : every(e) { }
  Timer() : Timer(20) { }
};
class Money {
  long cents;
public:
  Money(double v = 0) : cents((long)(v * 100 + 0.5)) { }
  friend Money operator+(const Money &a, const Money &b);
  Money &operator-=(const Money &o) { cents -= o.cents; return *this; }
  bool operator>(const Money &o) const { return cents > o.cents; }
  operator double() const { return cents / 100.0; }
  long raw() const { return cents; }
  Money &self() { return *this; }
};
Money operator+(const Money &a, const Money &b) { Money m; m.cents = a.cents + b.cents; return m; }
class Matrix {
  float m[2][2];
public:
  Matrix(float a, float b, float c, float d) { m[0][0] = a; m[0][1] = b; m[1][0] = c; m[1][1] = d; }
  float &operator()(int r, int c) { return m[r][c]; }
  float operator()(int r, int c) const { return m[r][c]; }
  Matrix operator*(const Matrix &o) const { Matrix r(0, 0, 0, 0); for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) for (int k = 0; k < 2; k++) r(i, j) += m[i][k] * o(k, j); return r; }
};
enum class Mode { Off, Slow = 5, Fast };
class Machine {
  Mode mode = Mode::Off;
  int history[3] = {0};
  static const int kMost = 3;
  int used = 0;
public:
  Machine &set(Mode m) { mode = m; if (used < kMost) history[used++] = (int)m; return *this; }
  int sum() const { int s = 0; for (int h : history) s += h; return s; }
  Mode get() const { return mode; }
};
class A { public: int x; A(int x) : x(x) { Serial.print('A'); } virtual int f() { return x; } int g() { return f() * 10; } };
class B : public A { public: int y = 4; B() : A(3) { Serial.print('B'); } int f() override { return A::f() + y; } };
class C : public B { public: C() { Serial.print('C'); y = 6; } int g() { return B::g() + 1; } };
int byValue(A a) { return a.f(); }
int byRef(A &a) { return a.f(); }
int fact(int n) { return n < 2 ? 1 : n * fact(n - 1); }
typedef int (*Fn)(int);
Fn pick(bool a) { return a ? fact : [](int n) { return -n; }; }
int counter() { static int n = 10; return n++; }
void setup() {
  Serial.begin(115200);
  Timer t, u(7); Serial.print(t.every); Serial.println(u.every);
  Money a(1.25), b = 2.5; Money c = a + b; c -= a; Serial.print(c.raw()); Serial.print(' '); Serial.print(c > a); Serial.print(' '); Serial.print((double)(a + b)); Serial.println(c.self().raw());
  Matrix m(1, 2, 3, 4); const Matrix p = m * m; Serial.print(p(0, 0)); Serial.print(p(1, 1)); m(0, 1) = 8; Serial.println(m(0, 1));
  Machine k; k.set(Mode::Slow).set(Mode::Fast).set(Mode::Off).set(Mode::Fast); Serial.print(k.sum()); Serial.println(k.get() == Mode::Fast);
  C x; Serial.println(); Serial.print(x.g()); Serial.print(' '); Serial.print(byValue(x)); Serial.print(' '); Serial.print(byRef(x)); B *q = &x; Serial.print(' '); Serial.println(q->g());
  Serial.print(pick(true)(5)); Serial.println(pick(false)(5));
  counter(); counter(); Serial.println(counter());
  int n = 5; auto inc = [&]() { n++; }; inc(); inc(); auto show = [&](const char *s) { Serial.print(s); Serial.println(n); }; show("n=");
  auto outer = [&](int k) { auto inner = [&](int j) { n += j * k; }; inner(1); inner(2); return n; }; Serial.println(outer(10));
  A *list[] = {new A(1), new B(), new C()}; int s = 0; for (A *e : list) s = s * 100 + e->f(); Serial.println(s);
  B b1, b2; b2.x = 50; b1 = b2; Serial.println(b1.f());
  A &r = b2; A a3(9); r = a3; Serial.println(b2.f());
}
void loop() { }
