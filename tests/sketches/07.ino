enum class State { Off, On };
State s = State::Off;
void setup(){ switch(s){ case State::Off: Serial.println("off"); break; case State::On: break; } }
void loop(){}
