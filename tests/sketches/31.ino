void setup(){ Serial.begin(9600); }
void serialEvent(){ while(Serial.available()) Serial.read(); }
void loop(){}
