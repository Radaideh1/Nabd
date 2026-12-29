#include <TM1637Display.h>
TM1637Display d(4,5);
void setup(){ d.setBrightness(7); d.showNumberDec(1234); }
void loop(){}
