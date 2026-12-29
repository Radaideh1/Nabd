#include <LedControl.h>
LedControl lc(23,18,5,1);
void setup(){ lc.shutdown(0,false); lc.setRow(0,0,255); }
void loop(){}
