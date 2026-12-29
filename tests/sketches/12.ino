#include <Preferences.h>
Preferences p;
void setup(){ p.begin("app", false); unsigned int c = p.getUInt("c", 0); p.putUInt("c", c+1); p.end(); }
void loop(){}
