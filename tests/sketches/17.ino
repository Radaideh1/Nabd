#include <ArduinoJson.h>
void setup(){ JsonDocument doc; doc["t"]=21.5; String s; serializeJson(doc,s); Serial.println(s); }
void loop(){}
