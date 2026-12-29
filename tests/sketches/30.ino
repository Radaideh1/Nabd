const char text[] PROGMEM = "abc";
void setup(){ Serial.println(F("hello")); Serial.printf("%s %d\n", text, 5); }
void loop(){}
