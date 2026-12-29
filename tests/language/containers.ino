#include <vector>
#include <array>
#include <algorithm>
#include <numeric>
#include <functional>
template <typename T, int N> class Ring {
  T all[N]; int head = 0, count = 0;
public:
  bool push(const T &v) { if (count == N) return false; all[(head + count++) % N] = v; return true; }
  T pop() { T v = all[head]; head = (head + 1) % N; count--; return v; }
  int size() const { return count; }
  static constexpr int room = N;
};
template <typename T> class Average {
  std::vector<T> values;
public:
  void add(T v) { values.push_back(v); if (values.size() > 4) values.erase(values.begin()); }
  float get() const { T s = 0; for (const T &v : values) s += v; return values.empty() ? 0 : (float)s / values.size(); }
};
template <typename T> T limit(T v, T low, T high) { return v < low ? low : v > high ? high : v; }
struct Reading { int id; float value; bool operator<(const Reading &o) const { return value < o.value; } };
struct Node { int v; Node *next; };
struct List {
  Node *first = nullptr; int size = 0;
  void add(int v) { first = new Node{v, first}; size++; }
  ~List() { }
  void clear() { while (first) { Node *n = first; first = first->next; delete n; } }
};
int twice(int x) { return 2 * x; }
int apply(std::function<int(int)> f, int x) { return f(x); }
std::function<int(int)> adder(int n) { return [n](int x) { return x + n; }; }
std::vector<int> firstOnes(int n) { std::vector<int> v; for (int i = 0; i < n; i++) v.push_back(i * i); return v; }
int total(const std::vector<int> &v) { int s = 0; for (int x : v) s += x; return s; }
void change(std::vector<int> v) { v[0] = 100; }
void setup() {
  Serial.begin(115200);
  Ring<int, 3> r; for (int i = 0; i < 5; i++) Serial.print(r.push(i * i)); Serial.print(r.pop() + r.pop()); r.push(7); Serial.print(r.size()); Serial.println(Ring<int, 3>::room);
  Average<float> a; for (int i = 1; i < 8; i++) a.add(i * 1.5); Serial.println(a.get());
  Serial.print(limit(15, 0, 10)); Serial.println(limit(0.5, 1.0, 2.0));
  std::vector<Reading> rs = {{1, 5.5}, {2, 1.5}, {3, 3.25}};
  std::sort(rs.begin(), rs.end()); for (auto &x : rs) Serial.print(x.id);
  std::sort(rs.begin(), rs.end(), [](const Reading &a, const Reading &b) { return a.id > b.id; }); for (auto &x : rs) Serial.print(x.id); Serial.println();
  List l; for (int i = 0; i < 5; i++) l.add(i); int s = 0; for (Node *n = l.first; n; n = n->next) s = s * 10 + n->v; Serial.println(s); l.clear(); Serial.println(l.first == nullptr);
  Serial.print(apply(twice, 4)); Serial.print(' '); Serial.print(apply(adder(5), 4)); int k = 3; Serial.print(apply([=](int x) { return x * k; }, 4)); Serial.println(adder(1)(2));
  std::vector<int> v = firstOnes(6), w = v; w[1] = 50; change(w); Serial.print(total(v)); Serial.print(' '); Serial.print(total(w)); Serial.print(' '); Serial.println((int)v.size());
  std::array<int, 4> f = {4, 2, 9, 1}; auto g = f; std::sort(f.begin(), f.end()); for (int x : f) Serial.print(x); Serial.println(g[0]);
  Serial.print(std::accumulate(v.begin(), v.end(), 0)); Serial.print(' '); Serial.println(*std::max_element(g.begin(), g.end()));
  std::vector<std::vector<int>> grid(3, std::vector<int>(4, 1)); grid[1][2] = 7; int t = 0; for (auto &row : grid) for (int x : row) t += x; Serial.println(t);
  std::pair<int, float> p = std::make_pair(3, 2.5f); Serial.print(p.first); Serial.println(p.second);
  v.insert(v.begin() + 2, 99); v.pop_back(); v.erase(v.begin()); for (int x : v) { Serial.print(x); Serial.print(','); } Serial.println();
  int *raw = new int[5]; for (int i = 0; i < 5; i++) raw[i] = i * 3; int z = 0; for (int i = 0; i < 5; i++) z += raw[i]; delete[] raw; Serial.println(z);
  std::vector<bool> bits(5, false); bits[2] = true; int c = 0; for (bool x : bits) c += x; Serial.println(c);
}
void loop() { }
