unsigned long last=0; const long every=500; bool on=false;
void setup(){ pinMode(2,OUTPUT); }
void loop(){ unsigned long now=millis(); if(now-last>=every){ last=now; on=!on; digitalWrite(2,on?HIGH:LOW);} }
