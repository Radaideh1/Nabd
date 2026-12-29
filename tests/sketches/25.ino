#include <SPI.h>
#include <MFRC522.h>
MFRC522 r(5, 22);
void setup(){ SPI.begin(); r.PCD_Init(); }
void loop(){ if(!r.PICC_IsNewCardPresent()) return; }
