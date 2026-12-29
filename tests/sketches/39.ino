#include <IRremote.hpp>
void setup(){ IrReceiver.begin(4); }
void loop(){ if(IrReceiver.decode()) IrReceiver.resume(); }
