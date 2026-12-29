#include <WiFi.h>
#include <PubSubClient.h>
WiFiClient net;
PubSubClient mqtt(net);
void got(char* topic, byte* payload, unsigned int length){ }
void setup(){ mqtt.setServer("broker",1883); mqtt.setCallback(got); }
void loop(){ mqtt.loop(); }
