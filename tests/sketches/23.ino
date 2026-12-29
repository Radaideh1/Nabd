#include <FastLED.h>
CRGB leds[8];
void setup(){ FastLED.addLeds<WS2812B, 4, GRB>(leds, 8); leds[0]=CRGB::Red; FastLED.show(); }
void loop(){}
