#include <SD.h>
void setup(){ SD.begin(5); File f = SD.open("/log.txt", FILE_WRITE); f.println("a"); f.close(); }
void loop(){}
