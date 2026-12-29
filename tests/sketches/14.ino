#include <WiFi.h>
void setup(){ Serial.begin(115200); WiFi.begin("lab","secret"); while(WiFi.status()!=WL_CONNECTED){ delay(500); Serial.print("."); } Serial.println(WiFi.localIP()); }
void loop(){}
