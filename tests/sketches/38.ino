#include <PID_v1.h>
double s=1,i,o; PID p(&i,&o,&s,2,5,1,DIRECT);
void setup(){ p.SetMode(AUTOMATIC); }
void loop(){ p.Compute(); }
