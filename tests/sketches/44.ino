uint8_t b[4]; void setup(){ memset(b,0,sizeof(b)); b[0] |= 1<<3; Serial.println(b[0], BIN); Serial.println(sizeof(b)/sizeof(b[0])); }
void loop(){}
