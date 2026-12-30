// SPDX-License-Identifier: GPL-3.0-or-later
// How fast programs run in a circuit. Results in docs/performance.md.
#include "io/bridge.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {

struct Case {
  const char *name, *program;
  bool filtered; // GPIO 4 with a resistor and a capacitor instead of an LED
  const char *sensor = nullptr; // at GPIO 21 and 22, or at GPIO 5
  void (*more)(io::Circuit &) = nullptr;
};
// More parts at GPIO 4, which is net 1. Nets 0 and 3 are ground and 3.3 V.
void add(io::Circuit &c, const char *type, std::vector<std::uint32_t> nets, std::vector<double> values = {}) {
  const analog::PartType *found = analog::findPartType(type);
  if (values.empty())
    for (const analog::Parameter &p : found->parameters) values.push_back(p.standard);
  c.analogItems.push_back(static_cast<io::ItemId>(c.analogItems.size() + 1));
  c.analogParts.push_back({found, std::move(values), 0, std::move(nets)});
}
constexpr std::uint32_t kNone = io::Circuit::kOpen;
void servo(io::Circuit &c) {
  add(c, "battery", {6, 0}, {5, 0.1});
  add(c, "sg90", {6, 0, 1});
}
void motor(io::Circuit &c) {
  add(c, "battery", {6, 0}, {12, 0.1});
  add(c, "l298n", {6, 0, kNone, 1, 3, 0, kNone, kNone, kNone, 7, 8, kNone, kNone});
  add(c, "motor", {7, 8});
}
template <std::uint32_t Micro> void stepper(io::Circuit &c) { // 3: sixteen steps instead of one
  add(c, "battery", {6, 0}, {12, 0.1});
  add(c, "a4988", {0, Micro, Micro, Micro, 11, 11, 1, 0, 6, 0, 10, 9, 7, 8, 3, 0});
  add(c, "nema17", {7, 8, 9, 10});
}
void gas(io::Circuit &c) { // at GPIO 16 and 17
  add(c, "battery", {6, 0}, {5, 0.1});
  add(c, "mhz19", {6, 0, 16, 15, kNone});
}
void converter(io::Circuit &c) { add(c, "mcp3008", {3, kNone, kNone, kNone, kNone, kNone, kNone, kNone, 3, 3, 0, 12, 13, 14, 4, 0}); }

void scale(io::Circuit &c) {
  add(c, "hx711", {3, 0, 4, 1, 7, 0, 8, 9, kNone, kNone});
  add(c, "loadcell", {7, 0, 8, 9});
}
void lights(io::Circuit &c) { // 24 at GPIO 4
  add(c, "battery", {6, 0}, {5, 0.1});
  add(c, "ws2812strip", {6, 0, 1, 7});
  add(c, "ws2812ring", {6, 0, 7, kNone});
}
// On the wires of SPI, with GPIO 5 as CS, and GPIO 4 as DC.
void screen(io::Circuit &c) { add(c, "ili9341", {3, 0, 4, 3, 1, 14, 12, 3}); }
void card(io::Circuit &c) { add(c, "sdcard", {3, 0, 12, 13, 14, 4}); }
void matrix(io::Circuit &c) {
  add(c, "battery", {6, 0}, {5, 0.1});
  add(c, "max7219x4", {6, 0, 14, 4, 12});
}
void laser(io::Circuit &c) { add(c, "vl53l0x", {3, 0, 5, 4, kNone}); }
template <std::uint32_t Outputs> void sixteen(io::Circuit &c) {
  std::vector<std::uint32_t> nets{3, 0, 5, 4, kNone};
  for (std::uint32_t i = 0; i < 16; ++i) nets.push_back(i < Outputs ? 7 + i : kNone);
  add(c, "pca9685", nets);
  for (std::uint32_t i = 0; i < Outputs; ++i) add(c, "lightdiode", {7 + i, 0}, {2, 0.03});
}

void network(io::Circuit &c) {
  add(c, "router", {});
  c.analogParts.back().setting = 0.7;
  add(c, "mqtt_broker", {});
  c.analogParts.back().setting = 1;
  add(c, "web_server", {});
  c.analogParts.back().setting = 1;
}
// SX1276 at GPIO 5 (CS), 18, 19, 23.
void radio(io::Circuit &c) { add(c, "sx1276", {3, 0, 12, 13, 14, 4, kNone, kNone}); }
#define JOIN "WiFi.begin(\"lab\", \"secret123\"); while (WiFi.status() != WL_CONNECTED) delay(10); "

constexpr Case kCases[] = {
    {"blink", "void setup() { pinMode(4, OUTPUT); } void loop() { digitalWrite(4, HIGH); delay(500); digitalWrite(4, LOW); delay(500); }", false},
    {"asks a button all the time", "void setup() { pinMode(4, OUTPUT); pinMode(5, INPUT_PULLUP); } void loop() { digitalWrite(4, digitalRead(5)); }", false},
    {"the same with a capacitor that charges", "void setup() { analogWrite(4, 99); pinMode(5, INPUT_PULLUP); } int n; void loop() { if (digitalRead(5)) n++; }", true},
    {"measures all the time", "int v; void setup() { } void loop() { v = analogRead(34); }", false},
    {"PWM of 1 kHz on an LED", "void setup() { analogWrite(4, 99); } void loop() { delay(1000); }", false},
    {"PWM of 5 kHz on an LED", "void setup() { ledcAttach(4, 5000, 8); ledcWrite(4, 99); } void loop() { delay(1000); }", false},
    {"PWM of 1 kHz on a capacitor", "void setup() { analogWrite(4, 99); } void loop() { delay(1000); }", true},
    {"calculates all the time", "float x = 1; void setup() { } void loop() { for (int i = 0; i < 1000; i++) x = x * 1.0001 + i; }", false},
    {"BME280 all the time", "#include <Adafruit_BME280.h>\nAdafruit_BME280 b; float t; void setup() { b.begin(0x76); } void loop() { t = b.readTemperature(); }", false, "bme280"},
    {"DHT22 every two seconds", "#include <DHT.h>\nDHT d(5, DHT22); float t; void setup() { d.begin(); } void loop() { t = d.readTemperature(); delay(2000); }", false, "dht22"},
    {"DS18B20 all the time", "#include <DallasTemperature.h>\nOneWire w(5); DallasTemperature s(&w); float t; void setup() { s.begin(); } void loop() { t = s.getTempCByIndex(0); }", false, "ds18b20"},
    {"OLED all the time", "#include <Adafruit_SSD1306.h>\nAdafruit_SSD1306 d(128, 64); int n; void setup() { d.begin(SSD1306_SWITCHCAPVCC, 0x3C); d.setTextColor(WHITE); } "
                          "void loop() { d.clearDisplay(); d.setCursor(0, 0); d.setTextSize(2); d.print(n++); d.setTextSize(1); d.println(\" a line of text\"); d.drawCircle(64, 40, 20, WHITE); d.fillRect(0, 50, 60, 10, WHITE); d.display(); }", false, "ssd1306"},
    {"LCD all the time", "#include <LiquidCrystal_I2C.h>\nLiquidCrystal_I2C l(0x27, 16, 2); int n; void setup() { l.init(); } void loop() { l.setCursor(0, 0); l.print(n++); }", false, "lcd1602"},
    {"asks an MH-Z19B all the time", "#include <MHZ19.h>\nMHZ19 m; int v; void setup() { Serial1.begin(9600, SERIAL_8N1, 16, 17); m.begin(Serial1); } void loop() { v = m.getCO2(); }", false, nullptr, gas},
    {"sends all the time with 115200 baud", "void setup() { Serial1.begin(115200, SERIAL_8N1, 16, 17); } void loop() { Serial1.println(\"a line of text\"); }", false, nullptr, gas},
    {"MCP3008 all the time", "#include <Adafruit_MCP3008.h>\nAdafruit_MCP3008 a; int v; void setup() { a.begin(5); } void loop() { v = a.readADC(0); }", false, nullptr, converter},
    {"the same bit by bit", "#include <Adafruit_MCP3008.h>\nAdafruit_MCP3008 a; int v; void setup() { a.begin(18, 23, 19, 5); } void loop() { v = a.readADC(0); }", false, nullptr, converter},
    {"servo that moves all the time", "#include <ESP32Servo.h>\nServo s; void setup() { s.attach(4); } void loop() { s.write(0); delay(500); s.write(180); delay(500); }", false, nullptr, servo},
    {"HX711 all the time", "#include <HX711.h>\nHX711 s; long v; void setup() { s.begin(21, 4); } void loop() { v = s.read(); }", false, nullptr, scale},
    {"VL53L0X all the time", "#include <VL53L0X.h>\nVL53L0X s; int v; void setup() { Wire.begin(); s.init(); s.startContinuous(); } void loop() { v = s.readRangeContinuousMillimeters(); }", false, nullptr, laser},
    {"FastLED, 24 LEDs all the time", "#include <FastLED.h>\nCRGB l[24]; uint8_t h; void setup() { FastLED.addLeds<WS2812B, 4, GRB>(l, 24); } void loop() { fill_rainbow(l, 24, h++, 7); FastLED.show(); }", false, nullptr, lights},
    {"ILI9341, fills the screen and writes", "#include <Adafruit_ILI9341.h>\nAdafruit_ILI9341 t(5, 4, -1); int n; void setup() { t.begin(); } "
     "void loop() { t.fillScreen(n % 2 ? ILI9341_RED : ILI9341_BLUE); t.setCursor(0, 0); t.print(n++); }", false, nullptr, screen},
    {"SD card, a line all the time", "#include <SD.h>\nvoid setup() { SD.begin(5); } void loop() { File f = SD.open(\"/log.txt\", FILE_APPEND); f.println(\"12:00,21.5,40\"); f.close(); }", false, nullptr, card},
    {"MAX7219, text that moves", "#include <MD_Parola.h>\n#include <SPI.h>\nMD_Parola p(MD_MAX72XX::FC16_HW, 5, 4); void setup() { p.begin(); p.displayText(\"Hello\", PA_LEFT, 20, 0, PA_SCROLL_LEFT, PA_SCROLL_LEFT); } "
     "void loop() { if (p.displayAnimate()) p.displayReset(); }", false, nullptr, matrix},
    {"MQTT messages all the time", "#include <WiFi.h>\n#include <PubSubClient.h>\nWiFiClient n; PubSubClient m(n); int i; void got(char *, byte *, unsigned int) { } void setup() { " JOIN "m.setServer(\"broker\", 1883); m.setCallback(got); m.connect(\"a\"); m.subscribe(\"a\"); } "
     "void loop() { m.loop(); m.publish(\"a\", String(i++).c_str()); }", false, nullptr, network},
    {"JSON from a web server all the time", "#include <HTTPClient.h>\n#include <ArduinoJson.h>\nfloat t; void setup() { " JOIN "} void loop() { HTTPClient h; h.begin(\"http://server/data\"); if (h.GET() == 200) { JsonDocument d; deserializeJson(d, h.getString()); t = d[\"temperature\"]; } h.end(); }", false, nullptr, network},
    {"LoRa, a packet all the time", "#include <SPI.h>\n#include <LoRa.h>\nvoid setup() { LoRa.setPins(5, -1, -1); LoRa.begin(433E6); } void loop() { LoRa.beginPacket(); LoRa.print(\"21.5;40\"); LoRa.endPacket(); }", false, nullptr, radio},
    {"two tasks with a queue", "QueueHandle_t q; void a(void *p) { int i = 0; for (;;) { i++; xQueueSend(q, &i, portMAX_DELAY); vTaskDelay(1); } } void b(void *p) { int i; for (;;) { xQueueReceive(q, &i, portMAX_DELAY); digitalWrite(4, i & 64); } } void setup() { pinMode(4, OUTPUT); q = xQueueCreate(4, 4); xTaskCreate(a, \"a\", 2048, NULL, 1, NULL); xTaskCreate(b, \"b\", 2048, NULL, 1, NULL); } void loop() { delay(1000); }", false},
    {"four tasks that never wait", "volatile int n = 0; void a(void *p) { for (;;) n = n * 3 + 1; } void setup() { for (int i = 0; i < 4; i++) xTaskCreate(a, \"a\", 2048, NULL, 1, NULL); } void loop() { delay(1000); }", false},
    {"PCA9685, 3 outputs, 50 Hz", "#include <Adafruit_PWMServoDriver.h>\nAdafruit_PWMServoDriver p; void setup() { p.begin(); p.setPWMFreq(50); for (int i = 0; i < 3; i++) p.setPWM(i, 0, 200 + 100 * i); } void loop() { delay(1000); }", false, nullptr, sixteen<3>},
    {"PCA9685, 16 LEDs, 1000 Hz", "#include <Adafruit_PWMServoDriver.h>\nAdafruit_PWMServoDriver p; void setup() { p.begin(); for (int i = 0; i < 16; i++) p.setPin(i, 200 * i + 100); } void loop() { delay(1000); }", false, nullptr, sixteen<16>},
    {"motor behind an L298N, PWM of 1 kHz", "void setup() { analogWrite(4, 99); } void loop() { delay(1000); }", false, nullptr, motor},
    {"stepper motor behind an A4988, 1000 steps", "#include <AccelStepper.h>\nAccelStepper m(1, 4, 13); void setup() { m.setMaxSpeed(1000); m.setSpeed(1000); } void loop() { m.runSpeed(); }", false, nullptr, stepper<0>},
    {"the same with 16 microsteps", "#include <AccelStepper.h>\nAccelStepper m(1, 4, 13); void setup() { m.setMaxSpeed(1000); m.setSpeed(1000); } void loop() { m.runSpeed(); }", false, nullptr, stepper<3>},
};

} // namespace

// Without arguments all cases; `board_bench 2 6` does the third of six shares of them.
int main(int argc, char **argv) {
  const std::size_t share = argc > 2 ? std::strtoul(argv[1], nullptr, 10) : 0, shares = argc > 2 ? std::max(1ul, std::strtoul(argv[2], nullptr, 10)) : 1;
  constexpr std::uint32_t kOpen = io::Circuit::kOpen;
  const core::Registry registry;
  bool good = true;
  for (std::size_t n = share; n < std::size(kCases); n += shares) {
    const Case &test = kCases[n];
    const io::BoardType *type = io::findBoard("esp32");
    const mcu::Compiled compiled = mcu::compile(test.program, type->board);
    io::Circuit c;
    c.netCount = 6;
    std::vector<std::uint32_t> nets(type->pins.size(), kOpen);
    nets[13] = 0;
    nets[25] = 1; // GPIO 4
    nets[29] = 3, nets[19] = 4, nets[16] = 5, nets[22] = 4; // 3.3 V, SDA, SCL, GPIO 5
    const analog::PartType *sensor = test.sensor ? analog::findPartType(test.sensor) : nullptr;
    if (test.more == converter || test.more == screen || test.more == card || test.more == matrix || test.more == radio) nets[19] = kOpen, nets[21] = 12, nets[20] = 13, nets[15] = 14; // GPIO 18, 19, 23
    else if (test.more == gas) nets[22] = kOpen, nets[24] = 16, nets[23] = 15;                  // GPIO 16, 17
    else if (sensor && sensor->pins == 3) nets[19] = nets[16] = kOpen;
    else nets[22] = kOpen;
    c.analogParts.push_back({analog::findPartType("esp32"), {1}, 0, nets});
    c.analogParts.push_back({analog::findPartType("resistor"), {test.filtered ? 10e3 : 220.0}, 0, {1, 2}});
    if (test.filtered) c.analogParts.push_back({analog::findPartType("capacitor"), {1e-6}, 0, {2, 0}});
    else c.analogParts.push_back({analog::findPartType("lightdiode"), {2, 0.03}, 0, {2, 0}});
    c.analogItems = {1, 2, 3, 4, 5};
    c.analogParts.push_back({analog::findPartType("resistor"), {4700}, 0, {3, 4}});
    if (sensor) {
      c.analogParts.push_back({sensor, std::vector<double>(sensor->parameters.size()), 0.5, sensor->pins == 4 ? std::vector<std::uint32_t>{3, 0, 5, 4} : std::vector<std::uint32_t>{3, 4, 0}});
    } else {
      c.analogItems.pop_back();
    }
    if (test.more) c.netCount = 24, test.more(c);
    core::Simulator digital(io::buildNetlist(c, registry));
    io::Bridge bridge(c, registry);
    io::Boards boards;
    boards.set(c, {{1, compiled.program}}, 0);
    analog::Simulator analog;
    analog.setLongestStep(8e-3);
    analog.setCircuit(c.analogParts, c.netCount);
    boards.takeLevels(analog);
    bridge.restart(digital, analog);
    constexpr double kSeconds = 1;
    if (test.more == network) // first it has to join the Wi-Fi
      for (int i = 0; i < 90; ++i) bridge.run(digital, analog, 1.0 / 30, {1000, {}, {}, &boards});
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 30; ++i) bridge.run(digital, analog, kSeconds / 30, {1000, {}, {}, &boards});
    const double needed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    good = good && analog.time() > kSeconds * 0.95 && !boards.machine(1)->error();
    std::printf("%-40s %8.1f ms for each second\n", test.name, needed / kSeconds * 1000);
  }
  return good ? EXIT_SUCCESS : EXIT_FAILURE;
}
