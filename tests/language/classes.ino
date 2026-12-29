#include <functional>
#include <vector>
class Shape {
public:
  Shape(const char *n) : name(n) { count++; }
  virtual ~Shape() { }
  virtual float area() const = 0;
  virtual const char *kind() const { return "shape"; }
  void show() const { Serial.print(name); Serial.print(' '); Serial.print(kind()); Serial.print(' '); Serial.println(area()); }
  static int count;
protected:
  const char *name;
};
int Shape::count = 0;
class Circle : public Shape {
  float r;
public:
  Circle(float r) : Shape("circle"), r(r) { }
  float area() const override { return 3.0f * r * r; }
};
class Box : public Shape {
protected:
  float a, b;
public:
  Box(float a, float b) : Shape("box"), a(a), b(b) { }
  float area() const override { return a * b; }
  const char *kind() const override { return "flat"; }
};
class Square final : public Box {
public:
  explicit Square(float s) : Box(s, s) { name = "square"; }
  const char *kind() const override { return Box::kind()[0] == 'f' ? "even" : "odd"; }
};
struct Button {
  using Callback = std::function<void(int)>;
  Callback onClick;
  std::vector<Callback> others;
  void click(int n) { if (onClick) onClick(n); for (auto &f : others) f(n); }
};
typedef void (*State)();
void idle(); void run_(); 
State state = idle;
int steps = 0;
void idle() { Serial.print("idle "); state = run_; }
void run_() { Serial.print("run "); if (++steps > 2) state = idle; }
void (*table[])() = {idle, run_, idle};
struct Item { const char *name; void (*run)(); };
const Item menu[] = {{"one", idle}, {"two", run_}};
Shape *all[4];
void setup() {
  Serial.begin(9600);
  all[0] = new Circle(2); all[1] = new Box(2, 3.5); all[2] = new Square(4);
  for (Shape *s : all) if (s) s->show();
  Square q(1.5); const Shape &ref = q; ref.show();
  Serial.println(Shape::count);
  delete all[0]; all[0] = nullptr;
  Button b; int sum = 0;
  b.click(1);
  b.onClick = [&sum](int n) { sum += n; };
  for (int i = 1; i <= 3; i++) b.others.push_back([i, &sum](int n) { sum += i * n; });
  b.click(10);
  Serial.println(sum);
  for (int i = 0; i < 5; i++) state();
  Serial.println();
  for (auto f : table) f();
  for (const auto &m : menu) { Serial.print(m.name); m.run(); }
  Serial.println();
}
void loop() { }
