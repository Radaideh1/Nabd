#include <TinyGPSPlus.h>
TinyGPSPlus gps;
void setup(){ Serial2.begin(9600); }
void loop(){ while(Serial2.available()) gps.encode(Serial2.read()); }
