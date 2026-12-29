volatile int n;
void setup(){ pinMode(4,INPUT_PULLUP); attachInterrupt(4, [](){ n++; }, FALLING); }
void loop(){}
