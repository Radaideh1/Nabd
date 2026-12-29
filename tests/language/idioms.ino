#include <vector>
#include <functional>
#define LED_COUNT 3
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
typedef void (*Handler)(const char *arg);
struct Command { const char *name; Handler handler; const char *help; };
void onLed(const char *a) { Serial.print("led "); Serial.println(a); }
void onHelp(const char *a);
const Command commands[] = {{"led", onLed, "switch"}, {"help", onHelp, "this"}};
void onHelp(const char *) { for (const Command &c : commands) { Serial.print(c.name); Serial.print(' '); Serial.print(c.help); Serial.print(' '); } Serial.println(); }
void execute(char *line) { char *name = strtok(line, " "); char *arg = strtok(NULL, " "); for (size_t i = 0; i < ARRAY_SIZE(commands); i++) if (strcmp(commands[i].name, name) == 0) { commands[i].handler(arg ? arg : ""); return; } Serial.println("?"); }
class Fsm {
public:
  enum State { Idle, Heating, Done };
  typedef void (*Listener)(State from, State to);
  Fsm() : state_(Idle), listener_(nullptr) { }
  void onChange(Listener l) { listener_ = l; }
  void feed(int t) { switch (state_) { case Idle: if (t < 20) go(Heating); break; case Heating: if (t > 25) go(Done); break; default: break; } }
  State state() const { return state_; }
private:
  void go(State s) { State old = state_; state_ = s; if (listener_) listener_(old, s); }
  State state_;
  Listener listener_;
};
class Led { int pin; bool on = false; public: Led() : pin(-1) {} Led(int p) : pin(p) {} void toggle() { on = !on; } int get() const { return on ? pin : 0; } };
Led leds[LED_COUNT] = {Led(4), Led(5), Led(6)};
Led more[] = {7, 8};
class Singleton { static Singleton *it; int n = 0; Singleton() {} public: static Singleton &get() { static Singleton one; return one; } int next() { return ++n; } };
struct Point { int x, y; Point operator+(const Point &o) const { return {x + o.x, y + o.y}; } bool operator!=(const Point &o) const { return !(x == o.x && y == o.y); } };
Point operator*(const Point &p, int k) { return {p.x * k, p.y * k}; }
Point origin() { return {}; }
struct Packet { uint8_t head; uint16_t value; uint8_t data[4]; };
int sumAll(std::initializer_list<int> v) { int s = 0; for (int x : v) s += x; return s; }
void fillAll(int *a, int n, int (*f)(int)) { for (int i = 0; i < n; i++) a[i] = f(i); }
template <typename F> int count(int n, F f) { int c = 0; for (int i = 0; i < n; i++) if (f(i)) c++; return c; }
template <typename T> class Filter { T *buf; int n, at = 0; T sum = 0; public: Filter(int size) { n = size; buf = new T[n]; for (int i = 0; i < n; i++) buf[i] = 0; } T add(T v) { sum -= buf[at]; buf[at] = v; sum += v; at = (at + 1) % n; return sum / n; } };
Filter<float> smooth(4);
void setup() {
  Serial.begin(115200);
  char line[] = "led on"; execute(line); char l2[] = "help"; execute(l2); char l3[] = "x y"; execute(l3);
  Fsm f; f.onChange([](Fsm::State a, Fsm::State b) { Serial.print((int)a); Serial.print((int)b); Serial.print(' '); }); f.feed(30); f.feed(10); f.feed(30); Serial.println(f.state() == Fsm::Done);
  leds[1].toggle(); more[0].toggle(); int s = 0; for (Led &l : leds) s += l.get(); for (auto &l : more) s += l.get(); Serial.println(s);
  Singleton::get().next(); Serial.println(Singleton::get().next());
  Point p = Point{1, 2} + Point{3, 4} * 2; Serial.print(p.x); Serial.print(p.y); Serial.print(p != origin()); p = origin(); Serial.println(p.x + p.y);
  Packet k; memset(&k, 0, sizeof k); k.value = 0x1234; k.data[2] = 9; uint8_t *raw = (uint8_t *)&k; Serial.print((int)sizeof(Packet)); Serial.print(raw[2]); Serial.println(raw[6]);
  Serial.println(sumAll({1, 2, 3, 4})); int a[5]; fillAll(a, 5, [](int i) { return i * i; }); Serial.println(a[4]);
  int limit = 3; Serial.println(count(10, [limit](int i) { return i % limit == 0; }));
  float y = 0; for (int i = 1; i <= 6; i++) y = smooth.add(i); Serial.println(y);
  const float &r = 5; Serial.println(r); const int &q = a[2] + 1; Serial.println(q);
  int i = 0; do { if (i == 2) continue; Serial.print(i); } while (++i < 5); Serial.println();
  std::function<void()> none; Serial.print(none ? 1 : 0); none = [] {}; Serial.print(none ? 1 : 0); none = nullptr; Serial.println(none == nullptr);
  std::function<int(int)> fib = [&fib](int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }; Serial.println(fib(12));
  int *pi = new int(7); int *&alias = pi; *alias += 1; Serial.println(*pi); delete pi;
  Led *dyn = new Led[2]; dyn[1] = Led(9); dyn[1].toggle(); Serial.println(dyn[0].get() + dyn[1].get()); delete[] dyn;
  auto t = [](float a, float b) -> bool { return a < b; }; Serial.println(t(1, 2) && !t(2, 1));
  const char *names[] = {"a", "bb", "ccc"}; size_t total = 0; for (auto n : names) total += strlen(n); Serial.println((int)total);
  char b[16]; snprintf(b, sizeof(b), "%03d|%-4s|%5.1f", 7, "ab", 3.14159); Serial.println(b);
}
void loop() { }
