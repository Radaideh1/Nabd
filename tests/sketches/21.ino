#include <Keypad.h>
const byte ROWS=4, COLS=4;
char keys[ROWS][COLS]={{'1','2','3','A'},{'4','5','6','B'},{'7','8','9','C'},{'*','0','#','D'}};
byte r[ROWS]={13,12,14,27}; byte c[COLS]={26,25,33,32};
Keypad k = Keypad(makeKeymap(keys), r, c, ROWS, COLS);
void setup(){}
void loop(){ char x = k.getKey(); }
