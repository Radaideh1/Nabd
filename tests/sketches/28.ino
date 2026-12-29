#include <WiFi.h>
#include "time.h"
void setup(){ configTime(0,0,"pool.ntp.org"); struct tm t; if(getLocalTime(&t)) Serial.println(&t, "%H:%M:%S"); }
void loop(){}
