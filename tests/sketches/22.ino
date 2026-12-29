#include <Adafruit_NeoPixel.h>
Adafruit_NeoPixel s(8, 4, NEO_GRB + NEO_KHZ800);
void setup(){ s.begin(); for(int i=0;i<s.numPixels();i++) s.setPixelColor(i, s.Color(255,0,0)); s.show(); }
void loop(){}
