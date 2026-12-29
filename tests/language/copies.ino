#include <vector>
#include <functional>
#include <algorithm>
// Copies, results and nested templates.
struct Track { static int made, copied; int id; Track(int i = 0) : id(i) { made++; } Track(const Track &o) : id(o.id) { copied++; } Track &operator=(const Track &o) { id = o.id + 100; return *this; } };
int Track::made = 0; int Track::copied = 0;
struct Pair { Track a, b; int n = 3; };
template <typename T> struct Opt { bool has = false; T v; Opt() {} Opt(const T &x) : has(true), v(x) {} explicit operator bool() const { return has; } const T &operator*() const { return v; } T *operator->() { return &v; } };
struct P2 { int x, y; int sum() const { return x + y; } };
Opt<P2> findIt(const std::vector<P2> &v, int s) { for (const auto &p : v) if (p.sum() == s) return p; return {}; }
template <typename T> class LinkedList {
  struct Node { T v; Node *next; };
  Node *head = nullptr; int n = 0;
public:
  void push(const T &v) { head = new Node{v, head}; n++; }
  T sum() const { T s = T(); for (Node *p = head; p; p = p->next) s += p->v; return s; }
  int size() const { return n; }
};
class Base { protected: int v = 1; public: virtual void step() { v++; } virtual int get() const { return v; } void twice() { step(); step(); } };
class Fast : public Base { public: void step() override { Base::step(); v += 10; } };
class Faster : public Fast { public: void step() override { Fast::step(); v *= 2; } int get() const override { return -Fast::get(); } };
void useIt(Base &b) { b.twice(); }
template <typename T> T sum3(T a, T b, T c) { return a + b + c; }
int depth(int n) { int a[4] = {n, n, n, n}; if (n == 0) return 0; return a[3] - a[0] + 1 + depth(n - 1); }
int &pick(int *a, int i) { return a[i]; }
struct Vec3 { float v[3]; float &operator[](int i) { return v[i]; } float operator[](int i) const { return v[i]; } Vec3 &operator*=(float k) { for (float &x : v) x *= k; return *this; } friend Vec3 cross(const Vec3 &a, const Vec3 &b) { return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}}; } };
void setup() {
  Serial.begin(115200);
  Pair p; Pair q = p; Serial.print(Track::made); Serial.print(Track::copied); q.a.id = 5; p = q; Serial.print(p.a.id); Serial.println(p.n);
  std::vector<P2> ps = {{1, 2}, {3, 4}}; auto r = findIt(ps, 7); if (r) { Serial.print((*r).x); Serial.print(r->y); } Serial.println(findIt(ps, 9) ? 1 : 0);
  LinkedList<int> l; for (int i = 0; i < 10; i++) l.push(i); Serial.print(l.sum()); LinkedList<float> lf; lf.push(1.5); lf.push(2); Serial.print(lf.sum()); Serial.println(lf.size());
  Faster f; useIt(f); Serial.print(f.get()); Fast g; useIt(g); Serial.print(g.get()); Base *bs[] = {&f, &g}; for (Base *b : bs) b->twice(); Serial.print(bs[0]->get()); Serial.println(bs[1]->get());
  Serial.print(sum3(1, 2, 3)); Serial.print(sum3<float>(1, 2.5, 3)); Serial.println(depth(50));
  int a[3] = {1, 2, 3}; pick(a, 1) = 20; pick(a, 2)++; pick(a, 0) += 5; for (int x : a) { Serial.print(x); Serial.print(' '); } Serial.println();
  Vec3 x{{1, 0, 0}}, y{{0, 1, 0}}; Vec3 z = cross(x, y); z *= 4; Serial.print(z[2]); Serial.println(z[0]);
  std::vector<std::function<void()>> todo; int n = 0; for (int i = 0; i < 3; i++) todo.push_back([&n, i]() { n += i * i; }); for (const auto &t : todo) t(); Serial.println(n);
  std::vector<Track> ts; ts.reserve(4); ts.push_back(Track(1)); ts.push_back(Track(2)); Serial.println(ts[1].id + (int)ts.size());
  int64_t big = 1LL << 40; Serial.print((int)(big >> 35)); uint32_t w = 0; w--; Serial.println(w);
  int i = 5; int j = i++ + ++i; Serial.println(i); (void)j; int *m = a; Serial.print(*m++); Serial.print(*m); Serial.println((int)(m - a));
  bool b = false; b |= true; b &= !b; Serial.println(b); char c = 'a'; c += 2; Serial.println(c); Serial.println((char)(c + 1)); Serial.println(c + 1);
  const auto total = [](std::initializer_list<int> v) { int s = 0; for (auto x : v) s += x; return s; }; Serial.println(total({4, 5, 6}));
}
void loop() { }
