# Gauge: 44 programs in the style of tutorials

Written by hand on 2026-12-29 to find what the interpreter does not know. Most of them try something that was expected to be missing, so
the share says nothing about programs in general. It shows progress: after each phase of the [road map](../../roadmap.md) more of them have to be accepted.

"Accepted" means that `mcu::compile()` translated it for the ESP32 and `mcu::Machine` ran it for one second without a mistake. It does not mean that every
result was compared, and not that the part it talks to exists.

**Now: 38 of 44.** It began with 9, phase 1 made 21, phase 2 made 31 and phase 3 made 38. Phase 4 makes 43, phase 5 makes 44.

They are in `tests/sketches/`, one file each, and `tests/gauge_test.cpp` counts them.

| No. | About | State |
|---|---|---|
| 01 | Interrupt with `[]` | accepted (phase 1) |
| 02 | Pointer to a function | accepted (phase 1) |
| 03 | Class from a class | accepted (phase 1) |
| 04 | Template of a function | accepted (phase 1) |
| 05 | `std::vector` | accepted (phase 1) |
| 06 | `for (int x : a)` | accepted |
| 07 | `enum class` | accepted |
| 08 | `auto`, `nullptr` | accepted |
| 09 | Task | accepted (phase 1) |
| 10 | Deep sleep | phase 5 |
| 11 | Hardware timer | accepted (phase 1) |
| 12 | Preferences | accepted |
| 13 | EEPROM | accepted |
| 14 | Joins a Wi-Fi | accepted (phase 3) |
| 15 | Web server | accepted (phase 3) |
| 16 | MQTT | accepted (phase 3) |
| 17 | JSON | accepted (phase 3) |
| 18 | Clock | accepted |
| 19 | SD card | accepted |
| 20 | LCD with parallel wires | accepted |
| 21 | Key pad | accepted |
| 22 | LED strip (Adafruit) | accepted |
| 23 | LED strip (FastLED) | accepted |
| 24 | Colour TFT | accepted |
| 25 | RFID | phase 4 |
| 26 | LoRa | phase 4 |
| 27 | GNSS | phase 4 |
| 28 | Time from the network | accepted (phase 3) |
| 29 | Lists of lists and of structs | accepted |
| 30 | `F()`, `PROGMEM` | accepted (phase 1) |
| 31 | `serialEvent()` | accepted |
| 32 | `touchRead()` | accepted (phase 1) |
| 33 | Operator of a struct | accepted (phase 1) |
| 34 | `millis()` without `delay()` | accepted |
| 35 | BLE | phase 4 |
| 36 | HTTP client | accepted (phase 3) |
| 37 | ESP-NOW | accepted (phase 3) |
| 38 | PID | accepted (phase 1) |
| 39 | Infrared | phase 4 |
| 40 | TM1637 | accepted |
| 41 | MAX7219 | accepted |
| 42 | A second file | accepted (phase 1) |
| 43 | `ESP` | accepted |
| 44 | `sizeof`, single bits | accepted |

## The programs

```cpp
// 01
volatile int n;
void setup(){ pinMode(4,INPUT_PULLUP); attachInterrupt(4, [](){ n++; }, FALLING); }
void loop(){}

// 02
void a(){Serial.println("a");}
void (*f)() = a;
void setup(){Serial.begin(115200); f();}
void loop(){}

// 03
class Shape { public: virtual int area() { return 0; } };
class Box : public Shape { public: int w=2,h=3; int area() override { return w*h; } };
Box b;
void setup(){ Shape* s=&b; Serial.println(s->area()); }
void loop(){}

// 04
template <typename T> T biggest(T a, T b) { return a>b?a:b; }
void setup(){ Serial.println(biggest(3,4)); }
void loop(){}

// 05
#include <vector>
std::vector<int> v;
void setup(){ v.push_back(3); Serial.println(v.size()); }
void loop(){}

// 06
int a[3]={1,2,3};
void setup(){ for (int x : a) Serial.println(x); }
void loop(){}

// 07
enum class State { Off, On };
State s = State::Off;
void setup(){ switch(s){ case State::Off: Serial.println("off"); break; case State::On: break; } }
void loop(){}

// 08
void setup(){ auto x = 3.5; int* p = nullptr; if(!p) Serial.println(x); }
void loop(){}

// 09
void blink(void* p){ for(;;){ digitalWrite(2,!digitalRead(2)); vTaskDelay(500 / portTICK_PERIOD_MS); } }
void setup(){ pinMode(2,OUTPUT); xTaskCreate(blink,"blink",2048,NULL,1,NULL); }
void loop(){ delay(1000); }

// 10
RTC_DATA_ATTR int boots = 0;
void setup(){ Serial.begin(115200); boots++; Serial.println(boots); esp_sleep_enable_timer_wakeup(5000000ULL); esp_deep_sleep_start(); }
void loop(){}

// 11
hw_timer_t* timer = NULL;
void IRAM_ATTR onTimer(){ }
void setup(){ timer = timerBegin(1000000); timerAttachInterrupt(timer, &onTimer); timerAlarm(timer, 1000000, true, 0); }
void loop(){}

// 12
#include <Preferences.h>
Preferences p;
void setup(){ p.begin("app", false); unsigned int c = p.getUInt("c", 0); p.putUInt("c", c+1); p.end(); }
void loop(){}

// 13
#include <EEPROM.h>
void setup(){ EEPROM.begin(64); EEPROM.write(0, 5); EEPROM.commit(); }
void loop(){}

// 14
#include <WiFi.h>
void setup(){ Serial.begin(115200); WiFi.begin("lab","secret"); while(WiFi.status()!=WL_CONNECTED){ delay(500); Serial.print("."); } Serial.println(WiFi.localIP()); }
void loop(){}

// 15
#include <WiFi.h>
#include <WebServer.h>
WebServer server(80);
void setup(){ server.on("/", [](){ server.send(200,"text/plain","hi"); }); server.begin(); }
void loop(){ server.handleClient(); }

// 16
#include <WiFi.h>
#include <PubSubClient.h>
WiFiClient net;
PubSubClient mqtt(net);
void got(char* topic, byte* payload, unsigned int length){ }
void setup(){ mqtt.setServer("broker",1883); mqtt.setCallback(got); }
void loop(){ mqtt.loop(); }

// 17
#include <ArduinoJson.h>
void setup(){ JsonDocument doc; doc["t"]=21.5; String s; serializeJson(doc,s); Serial.println(s); }
void loop(){}

// 18
#include <RTClib.h>
RTC_DS3231 rtc;
void setup(){ rtc.begin(); DateTime now = rtc.now(); Serial.println(now.hour()); }
void loop(){}

// 19
#include <SD.h>
void setup(){ SD.begin(5); File f = SD.open("/log.txt", FILE_WRITE); f.println("a"); f.close(); }
void loop(){}

// 20
#include <LiquidCrystal.h>
LiquidCrystal lcd(19,23,18,17,16,15);
void setup(){ lcd.begin(16,2); lcd.print("hi"); }
void loop(){}

// 21
#include <Keypad.h>
const byte ROWS=4, COLS=4;
char keys[ROWS][COLS]={{'1','2','3','A'},{'4','5','6','B'},{'7','8','9','C'},{'*','0','#','D'}};
byte r[ROWS]={13,12,14,27}; byte c[COLS]={26,25,33,32};
Keypad k = Keypad(makeKeymap(keys), r, c, ROWS, COLS);
void setup(){}
void loop(){ char x = k.getKey(); }

// 22
#include <Adafruit_NeoPixel.h>
Adafruit_NeoPixel s(8, 4, NEO_GRB + NEO_KHZ800);
void setup(){ s.begin(); for(int i=0;i<s.numPixels();i++) s.setPixelColor(i, s.Color(255,0,0)); s.show(); }
void loop(){}

// 23
#include <FastLED.h>
CRGB leds[8];
void setup(){ FastLED.addLeds<WS2812B, 4, GRB>(leds, 8); leds[0]=CRGB::Red; FastLED.show(); }
void loop(){}

// 24
#include <Adafruit_ST7735.h>
Adafruit_ST7735 t(5, 2, 4);
void setup(){ t.initR(INITR_BLACKTAB); t.fillScreen(ST77XX_BLACK); t.print("hi"); }
void loop(){}

// 25
#include <SPI.h>
#include <MFRC522.h>
MFRC522 r(5, 22);
void setup(){ SPI.begin(); r.PCD_Init(); }
void loop(){ if(!r.PICC_IsNewCardPresent()) return; }

// 26
#include <LoRa.h>
void setup(){ LoRa.setPins(5,14,2); LoRa.begin(433E6); LoRa.beginPacket(); LoRa.print("x"); LoRa.endPacket(); }
void loop(){}

// 27
#include <TinyGPSPlus.h>
TinyGPSPlus gps;
void setup(){ Serial2.begin(9600); }
void loop(){ while(Serial2.available()) gps.encode(Serial2.read()); }

// 28
#include <WiFi.h>
#include "time.h"
void setup(){ configTime(0,0,"pool.ntp.org"); struct tm t; if(getLocalTime(&t)) Serial.println(&t, "%H:%M:%S"); }
void loop(){}

// 29
struct Tone { int f; int ms; };
Tone song[] = { {262, 200}, {294, 200} };
int m[2][2] = {{1,2},{3,4}};
void setup(){ for (int i=0;i<2;i++) Serial.println(song[i].f + m[i][1]); }
void loop(){}

// 30
const char text[] PROGMEM = "abc";
void setup(){ Serial.println(F("hello")); Serial.printf("%s %d\n", text, 5); }
void loop(){}

// 31
void setup(){ Serial.begin(9600); }
void serialEvent(){ while(Serial.available()) Serial.read(); }
void loop(){}

// 32
void setup(){ Serial.println(touchRead(4)); }
void loop(){}

// 33
struct V { float x,y; V operator+(const V& o) const { return V{x+o.x, y+o.y}; } };
void setup(){ V a{1,2}, b{3,4}; V c = a+b; Serial.println(c.x); }
void loop(){}

// 34
unsigned long last=0; const long every=500; bool on=false;
void setup(){ pinMode(2,OUTPUT); }
void loop(){ unsigned long now=millis(); if(now-last>=every){ last=now; on=!on; digitalWrite(2,on?HIGH:LOW);} }

// 35
#include <BLEDevice.h>
void setup(){ BLEDevice::init("node"); }
void loop(){}

// 36
#include <HTTPClient.h>
void setup(){ HTTPClient h; h.begin("http://server/data"); int code=h.GET(); String s=h.getString(); h.end(); }
void loop(){}

// 37
#include <esp_now.h>
#include <WiFi.h>
void setup(){ WiFi.mode(WIFI_STA); esp_now_init(); }
void loop(){}

// 38
#include <PID_v1.h>
double s=1,i,o; PID p(&i,&o,&s,2,5,1,DIRECT);
void setup(){ p.SetMode(AUTOMATIC); }
void loop(){ p.Compute(); }

// 39
#include <IRremote.hpp>
void setup(){ IrReceiver.begin(4); }
void loop(){ if(IrReceiver.decode()) IrReceiver.resume(); }

// 40
#include <TM1637Display.h>
TM1637Display d(4,5);
void setup(){ d.setBrightness(7); d.showNumberDec(1234); }
void loop(){}

// 41
#include <LedControl.h>
LedControl lc(23,18,5,1);
void setup(){ lc.shutdown(0,false); lc.setRow(0,0,255); }
void loop(){}

// 42
#include "pins.h"
void setup(){ pinMode(LED,OUTPUT); }
void loop(){}

// 43
void setup(){ Serial.println(ESP.getFreeHeap()); ESP.restart(); }
void loop(){}

// 44
uint8_t b[4]; void setup(){ memset(b,0,sizeof(b)); b[0] |= 1<<3; Serial.println(b[0], BIN); Serial.println(sizeof(b)/sizeof(b[0])); }
void loop(){}
```
