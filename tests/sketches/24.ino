#include <Adafruit_ST7735.h>
Adafruit_ST7735 t(5, 2, 4);
void setup(){ t.initR(INITR_BLACKTAB); t.fillScreen(ST77XX_BLACK); t.print("hi"); }
void loop(){}
