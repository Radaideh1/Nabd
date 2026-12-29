#include <LoRa.h>
void setup(){ LoRa.setPins(5,14,2); LoRa.begin(433E6); LoRa.beginPacket(); LoRa.print("x"); LoRa.endPacket(); }
void loop(){}
