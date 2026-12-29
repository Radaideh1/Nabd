struct Tone { int f; int ms; };
Tone song[] = { {262, 200}, {294, 200} };
int m[2][2] = {{1,2},{3,4}};
void setup(){ for (int i=0;i<2;i++) Serial.println(song[i].f + m[i][1]); }
void loop(){}
