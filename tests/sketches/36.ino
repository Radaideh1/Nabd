#include <HTTPClient.h>
void setup(){ HTTPClient h; h.begin("http://server/data"); int code=h.GET(); String s=h.getString(); h.end(); }
void loop(){}
