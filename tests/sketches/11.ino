hw_timer_t* timer = NULL;
void IRAM_ATTR onTimer(){ }
void setup(){ timer = timerBegin(1000000); timerAttachInterrupt(timer, &onTimer); timerAlarm(timer, 1000000, true, 0); }
void loop(){}
