#include <vector>
#include <functional>
#include <algorithm>
class Observer { public: virtual void notify(const char *topic, float v) = 0; virtual ~Observer() = default; };
class Sensor {
  std::vector<Observer *> watchers;
protected:
  float last = 0;
  const char *topic;
  virtual float measure() = 0;
public:
  Sensor(const char *t) : topic(t) {}
  void attach(Observer *o) { watchers.push_back(o); }
  void update() { last = measure(); for (Observer *o : watchers) o->notify(topic, last); }
};
class Temp : public Sensor { int n = 0; protected: float measure() override { return 20 + 0.5f * n++; } public: Temp() : Sensor("temp") {} };
class Screen : public Observer { public: void notify(const char *t, float v) override { Serial.print(t); Serial.print('='); Serial.println(v); } };
class Alarm : public Observer {
  float limit; std::function<void(float)> action;
public:
  Alarm(float l, std::function<void(float)> a) : limit(l), action(a) {}
  void notify(const char *, float v) override { if (v > limit && action) action(v); }
};
struct Task { unsigned long period, last; void (*run)(); bool enabled; };
int aCount, bCount;
void taskA() { aCount++; }
void taskB() { bCount++; }
Task tasks[] = { {10, 0, taskA, true}, {25, 0, taskB, true}, {5, 0, nullptr, false} };
template <typename T, size_t N> size_t lengthOf(T (&)[N]) { return N; }
template <typename T> struct Box { T v; Box(T x) : v(x) {} T get() const { return v; } void set(const T &x) { v = x; } };
template <typename K, typename V, int N = 8> class Map {
  K keys[N]; V values[N]; int n = 0;
public:
  V &operator[](const K &k) { for (int i = 0; i < n; i++) if (keys[i] == k) return values[i]; keys[n] = k; values[n] = V(); return values[n++]; }
  bool has(const K &k) const { for (int i = 0; i < n; i++) if (keys[i] == k) return true; return false; }
  int size() const { return n; }
};
struct Pid { float kp, ki, kd, i = 0, e0 = 0; Pid(float p, float ii, float d) : kp(p), ki(ii), kd(d) {} float step(float sp, float x, float dt) { float e = sp - x; i += e * dt; float d = (e - e0) / dt; e0 = e; return kp * e + ki * i + kd * d; } };
typedef struct node { int value; struct node *left, *right; } node_t;
node_t *insert(node_t *root, int v) { if (!root) { node_t *n = (node_t *)malloc(sizeof(node_t)); n->value = v; n->left = n->right = NULL; return n; } if (v < root->value) root->left = insert(root->left, v); else root->right = insert(root->right, v); return root; }
void walk(node_t *n, void (*visit)(int)) { if (!n) return; walk(n->left, visit); visit(n->value); walk(n->right, visit); }
void print(int v) { Serial.print(v); Serial.print(' '); }
int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
class Stack { int *data; int cap, n; public: Stack(int c) : data(new int[c]), cap(c), n(0) {} Stack(const Stack &o) : data(new int[o.cap]), cap(o.cap), n(o.n) { memcpy(data, o.data, n * sizeof(int)); } void push(int v) { if (n < cap) data[n++] = v; } int pop() { return n ? data[--n] : -1; } int size() const { return n; } };
void setup() {
  Serial.begin(115200);
  Temp t; Screen s; float seen = 0; Alarm a(20.9, [&seen](float v) { seen += v; });
  t.attach(&s); t.attach(&a); for (int i = 0; i < 4; i++) t.update(); Serial.println(seen);
  for (unsigned long now = 0; now <= 100; now += 5) for (Task &k : tasks) if (k.enabled && now - k.last >= k.period) { k.last = now; k.run(); }
  Serial.print(aCount); Serial.print(' '); Serial.print(bCount); Serial.print(' '); Serial.println((int)lengthOf(tasks));
  Box<float> f(2.5); f.set(f.get() * 2); Serial.print(f.get()); Box<const char *> w("hey"); Serial.println(w.get());
  Map<char, int> m; for (const char *p = "hello world"; *p; p++) m[*p]++; Serial.print(m['l']); Serial.print(m['o']); Serial.print(m.has('z')); Serial.println(m.size());
  Pid pid(2, 0.5, 0.1); float x = 0; for (int i = 0; i < 50; i++) x += pid.step(10, x, 0.1) * 0.1; Serial.println(x);
  node_t *root = NULL; int vals[] = {5, 2, 8, 1, 9, 3}; for (int v : vals) root = insert(root, v); walk(root, print); walk(root, [](int v) { Serial.print(v * v); Serial.print(','); }); Serial.println();
  Stack q(4); q.push(1); q.push(2); Stack r = q; r.push(3); q.pop(); Serial.print(q.size()); Serial.print(r.size()); Serial.println(r.pop());
  std::vector<std::function<int(int)>> chain; for (int i = 1; i < 4; i++) chain.push_back([i](int v) { return v * 10 + i; }); int v = 0; for (auto &g : chain) v = g(v); Serial.println(v);
  auto best = std::max_element(vals, vals + 6); Serial.print((int)(best - vals)); std::sort(vals, vals + 6, [](int a, int b) { return a > b; }); for (int v : vals) Serial.print(v); Serial.println();
  int grid[3][4]; for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) grid[i][j] = i * j; int sum = 0; for (auto &row : grid) for (int c : row) sum += c; Serial.println(sum);
  const auto show = [](int v) { Serial.print(v); }; show(3); Serial.println();
  uint8_t u = 250; u += 10; Serial.print(u); int8_t c = 127; c++; Serial.print(c); Serial.println(7 / 2 * 2.0 + 7 % 4);
}
void loop() { }
