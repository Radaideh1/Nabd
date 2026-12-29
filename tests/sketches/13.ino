#include <EEPROM.h>
void setup(){ EEPROM.begin(64); EEPROM.write(0, 5); EEPROM.commit(); }
void loop(){}
