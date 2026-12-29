struct V { float x,y; V operator+(const V& o) const { return V{x+o.x, y+o.y}; } };
void setup(){ V a{1,2}, b{3,4}; V c = a+b; Serial.println(c.x); }
void loop(){}
