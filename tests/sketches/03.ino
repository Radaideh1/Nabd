class Shape { public: virtual int area() { return 0; } };
class Box : public Shape { public: int w=2,h=3; int area() override { return w*h; } };
Box b;
void setup(){ Shape* s=&b; Serial.println(s->area()); }
void loop(){}
