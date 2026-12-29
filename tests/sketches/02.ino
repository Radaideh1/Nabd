void a(){Serial.println("a");}
void (*f)() = a;
void setup(){Serial.begin(115200); f();}
void loop(){}
