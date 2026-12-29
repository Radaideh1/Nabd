#include <RTClib.h>
RTC_DS3231 rtc;
void setup(){ rtc.begin(); DateTime now = rtc.now(); Serial.println(now.hour()); }
void loop(){}
