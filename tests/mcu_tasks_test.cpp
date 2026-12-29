// SPDX-License-Identifier: GPL-3.0-or-later
// Tasks of FreeRTOS, queues and semaphores, timers and what else runs beside loop().
#include "sketch.h"

#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Matchers::ContainsSubstring;

namespace {

constexpr mcu::Nanoseconds kUs = Sketch::kMicrosecond, kMs = Sketch::kMillisecond, kS = Sketch::kSecond;

bool isNear(mcu::Nanoseconds t, mcu::Nanoseconds wanted, mcu::Nanoseconds within = 100 * kUs) { return t >= wanted - within && t <= wanted + within; }

std::string mistakeOf(const std::string &source, const mcu::Board &board = mcu::esp32()) {
  Sketch s(source, board);
  s.until(3 * kS);
  return s.machine.error() ? std::to_string(s.machine.error()->line) + ": " + s.machine.error()->text : "";
}
std::string notesOf(const std::string &source, mcu::Nanoseconds time, const mcu::Board &board = mcu::esp32()) {
  Sketch s(source, board);
  s.until(time);
  REQUIRE_FALSE(s.machine.error());
  std::string all;
  for (const mcu::Message &note : s.machine.notes()) all += note.text;
  return all;
}

} // namespace

TEST_CASE("two tasks and loop() run beside each other", "[mcu][tasks]") {
  const std::string source = R"(
void blink(void *p) {
  int pin = (int)p;
  pinMode(pin, OUTPUT);
  for (;;) {
    digitalWrite(pin, !digitalRead(pin));
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
int n = 0;
void setup() {
  Serial.begin(115200);
  xTaskCreate(blink, "a", 2048, (void *)4, 1, NULL);
  xTaskCreatePinnedToCore(blink, "b", 2048, (void *)5, 1, NULL, 0);
}
void loop() { n++; delay(250); if (n == 4) Serial.print(n); }
)";
  for (const mcu::Board *board : {&mcu::esp32(), &mcu::esp32c3()}) {
    Sketch s(source, *board);
    s.until(1050 * kMs);
    CHECK(s.changes >= 22); // each pin: made an output, then 11 changes
    CHECK(s.high(4));
    CHECK(s.high(5));
    CHECK(s.machine.takeOutput() == "4");
    CHECK_FALSE(s.machine.error());
    CHECK(s.machine.notes().empty());
  }
}

TEST_CASE("a task without waits leaves the others their time", "[mcu][tasks]") {
  const std::string source = R"(
volatile unsigned long a = 0, b = 0;
void count(void *p) { for (;;) (*(volatile unsigned long *)p)++; }
void setup() {
  Serial.begin(115200);
  xTaskCreatePinnedToCore(count, "a", 2048, (void *)&a, 1, NULL, 0);
  xTaskCreatePinnedToCore(count, "b", 2048, (void *)&b, PRIORITY, NULL, 0);
  delay(200);
  Serial.print(a > 1000); Serial.print(b > 1000); Serial.print(a > b * 9 / 10 && b > a * 9 / 10);
}
void loop() { delay(10); }
)";
  const auto with = [&](const char *priority, const mcu::Board &board) {
    Sketch s("#define PRIORITY " + std::string(priority) + source, board);
    s.until(300 * kMs);
    return s.machine.takeOutput();
  };
  CHECK(with("1", mcu::esp32()) == "111"); // in turns
  CHECK(with("2", mcu::esp32()) == "010"); // the more important one only, loop() has the other core
  CHECK(with("1", mcu::esp32c3()) == "111");
  CHECK(with("2", mcu::esp32c3()) == ""); // one core: loop() does not come back either
}

TEST_CASE("two cores work at the same time", "[mcu][tasks]") {
  const std::string source = R"(
void work(void *p) { for (;;) { } }
void setup() {
  Serial.begin(115200);
  unsigned long t = micros();
  for (volatile int i = 0; i < 20000; i++) { }
  unsigned long alone = micros() - t;
  xTaskCreatePinnedToCore(work, "w", 2048, NULL, 1, NULL, 0);
  t = micros();
  for (volatile int i = 0; i < 20000; i++) { }
  unsigned long both = micros() - t;
  Serial.print(both < alone * 11 / 10);
  Serial.print(both > alone * 18 / 10);
}
void loop() { delay(10); }
)";
  Sketch two(source), one(source, mcu::esp32c3());
  two.until(kS), one.until(kS);
  CHECK(two.machine.takeOutput() == "10");
  CHECK(one.machine.takeOutput() == "01");
}

TEST_CASE("the more important task goes first", "[mcu][tasks]") {
  CHECK(outputOf("xTaskCreatePinnedToCore(say, \"s\", 2048, (void *)\"task \", 2, &h, 1); Serial.print(\"setup \"); vTaskResume(h); Serial.print(h != NULL);",
                 "TaskHandle_t h = NULL;\nvoid say(void *p) { for (;;) { Serial.print((const char *)p); vTaskSuspend(NULL); } }") == "task setup task 1");
  CHECK(outputOf("xTaskCreatePinnedToCore(say, \"s\", 2048, NULL, 1, &h, 1); Serial.print(uxTaskPriorityGet(h)); vTaskPrioritySet(h, 3); Serial.print(uxTaskPriorityGet(h)); Serial.print(uxTaskPriorityGet(NULL));",
                 "TaskHandle_t h = NULL;\nvoid say(void *p) { Serial.print(pcTaskGetName(NULL)); Serial.print(xPortGetCoreID()); vTaskSuspend(NULL); }") == "1s131");
}

TEST_CASE("vTaskDelayUntil keeps a period", "[mcu][tasks]") {
  Sketch s(R"(
void t(void *p) {
  pinMode(4, OUTPUT);
  TickType_t last = xTaskGetTickCount();
  for (;;) { digitalWrite(4, !digitalRead(4)); delayMicroseconds(3300); vTaskDelayUntil(&last, 10 / portTICK_PERIOD_MS); }
}
void setup() { xTaskCreate(t, "t", 2048, NULL, 1, NULL); }
void loop() { delay(1000); })");
  s.change(); // OUTPUT
  const mcu::Nanoseconds first = s.change();
  for (int i = 1; i < 50; ++i) CHECK(isNear(s.change(), first / kMs * kMs + i * 10 * kMs, 50 * kUs));
}

TEST_CASE("a queue carries values between tasks", "[mcu][tasks]") {
  CHECK(outputOf(R"(q = xQueueCreate(3, sizeof(Reading));
xTaskCreate(send, "send", 2048, NULL, 1, NULL);
Reading r;
for (int i = 0; i < 5; i++) if (xQueueReceive(q, &r, portMAX_DELAY) == pdPASS) { Serial.print(r.n); Serial.print(r.name); Serial.print(r.v); Serial.print(" "); }
Serial.print(xQueueReceive(q, &r, 20));)",
                 R"(struct Reading { int n; String name; float v; };
QueueHandle_t q;
void send(void *p) {
  for (int i = 0; i < 5; i++) { Reading r = {i, String("x") + i, i / 2.0f}; xQueueSend(q, &r, portMAX_DELAY); if (i > 2) vTaskDelay(5); }
  vTaskDelete(NULL);
})") == "0x00.00 1x10.50 2x21.00 3x31.50 4x42.00 0");
  CHECK(outputOf(R"(QueueHandle_t q = xQueueCreate(2, sizeof(int));
int a = 1, b = 2, c = 3, got = 0;
Serial.print(xQueueSend(q, &a, 0)); Serial.print(xQueueSendToFront(q, &b, 0)); Serial.print(xQueueSend(q, &c, 0));
Serial.print(uxQueueMessagesWaiting(q)); Serial.print(uxQueueSpacesAvailable(q));
xQueuePeek(q, &got, 0); Serial.print(got); xQueueReceive(q, &got, 0); Serial.print(got); xQueueReceive(q, &got, 0); Serial.print(got);
QueueHandle_t one = xQueueCreate(1, sizeof(int)); xQueueOverwrite(one, &a); xQueueOverwrite(one, &c); xQueueReceive(one, &got, 0); Serial.print(got);
xQueueSend(q, &a, 0); xQueueReset(q); Serial.print(uxQueueMessagesWaiting(q)); vQueueDelete(q);)") == "1102022130");
  // Waits for room, and for the exact time.
  CHECK(outputOf(R"(QueueHandle_t q = xQueueCreate(1, 4); int a = 1; xQueueSend(q, &a, 0);
unsigned long t = millis(); Serial.print(xQueueSend(q, &a, pdMS_TO_TICKS(50))); t = millis() - t; Serial.print(t >= 49 && t <= 51);)") == "01");
}

TEST_CASE("semaphores and mutexes", "[mcu][tasks]") {
  // From an interrupt to a task.
  Sketch s(R"(
SemaphoreHandle_t pressed;
void IRAM_ATTR isr() { BaseType_t woken = pdFALSE; xSemaphoreGiveFromISR(pressed, &woken); portYIELD_FROM_ISR(woken); }
void t(void *p) { for (;;) if (xSemaphoreTake(pressed, portMAX_DELAY) == pdTRUE) digitalWrite(5, HIGH); }
void setup() { pressed = xSemaphoreCreateBinary(); pinMode(5, OUTPUT); pinMode(4, INPUT); attachInterrupt(digitalPinToInterrupt(4), isr, RISING); xTaskCreate(t, "t", 2048, NULL, 5, NULL); }
void loop() { })");
  s.until(100 * kMs);
  CHECK_FALSE(s.high(5));
  s.machine.setLevel(4, true);
  CHECK(isNear(s.change(), 100 * kMs, 20 * kUs));
  CHECK(s.high(5));

  // Without the mutex both would write into the same words.
  CHECK(outputOf(R"x(m = xSemaphoreCreateMutex(); xTaskCreate(t, "a", 2048, (void *)"aaa", 1, NULL); xTaskCreate(t, "b", 2048, (void *)"bbb", 1, NULL); delay(100);)x",
                 R"(SemaphoreHandle_t m;
void t(void *p) { const char *s = (const char *)p; for (int k = 0; k < 2; k++) { xSemaphoreTake(m, portMAX_DELAY); for (int i = 0; i < 3; i++) { Serial.print(s[i]); vTaskDelay(1); } xSemaphoreGive(m); vTaskDelay(1); } vTaskDelete(NULL); })") == "aaabbbaaabbb");
  CHECK(outputOf(R"(SemaphoreHandle_t c = xSemaphoreCreateCounting(2, 1); Serial.print(xSemaphoreTake(c, 0)); Serial.print(xSemaphoreTake(c, 0)); xSemaphoreGive(c); xSemaphoreGive(c); Serial.print(xSemaphoreGive(c)); Serial.print(uxSemaphoreGetCount(c));
SemaphoreHandle_t r = xSemaphoreCreateRecursiveMutex(); Serial.print(xSemaphoreTakeRecursive(r, 0)); Serial.print(xSemaphoreTakeRecursive(r, 0)); xSemaphoreGiveRecursive(r); xSemaphoreGiveRecursive(r);)") == "100211");
  CHECK_THAT(notesOf("SemaphoreHandle_t m; void setup() { m = xSemaphoreCreateMutex(); xSemaphoreTake(m, portMAX_DELAY); xSemaphoreTake(m, portMAX_DELAY); } void loop() { }", kS), ContainsSubstring("has this mutex already"));
}

TEST_CASE("a task that holds a mutex gets the importance of the one that waits", "[mcu][tasks]") {
  // Without that, "busy" would keep "low" from ever giving it back.
  CHECK(outputOf(R"(m = xSemaphoreCreateMutex();
xTaskCreatePinnedToCore(low, "low", 2048, NULL, 1, NULL, 0); delay(2);
xTaskCreatePinnedToCore(high, "high", 2048, NULL, 3, NULL, 0); xTaskCreatePinnedToCore(busy, "busy", 2048, NULL, 2, NULL, 0); delay(100);)",
                 R"(SemaphoreHandle_t m;
void low(void *p) { xSemaphoreTake(m, portMAX_DELAY); delayMicroseconds(5000); xSemaphoreGive(m); for (;;) delay(10); }
void busy(void *p) { for (;;) { } }
void high(void *p) { xSemaphoreTake(m, portMAX_DELAY); Serial.print("high"); for (;;) delay(10); })").starts_with("high[The task busy never waits"));
}

TEST_CASE("notifications of tasks", "[mcu][tasks]") {
  CHECK(outputOf(R"(xTaskCreate(t, "t", 2048, NULL, 1, &h); delay(5); xTaskNotifyGive(h); delay(5); xTaskNotify(h, 42, eSetValueWithOverwrite); delay(5);)",
                 R"(TaskHandle_t h;
void t(void *p) { Serial.print(ulTaskNotifyTake(pdTRUE, portMAX_DELAY)); uint32_t v = 0; if (xTaskNotifyWait(0, 0xFFFFFFFF, &v, portMAX_DELAY)) Serial.print(v); Serial.print(ulTaskNotifyTake(pdTRUE, 1)); vTaskDelete(NULL); })") == "1420");
}

TEST_CASE("mistakes with tasks are named", "[mcu][tasks]") {
  CHECK_THAT(mistakeOf("void t(void *p) {\n}\nvoid setup() { xTaskCreate(t, \"lamp\", 2048, NULL, 1, NULL); }\nvoid loop() { }"), ContainsSubstring("The function of the task lamp came to its end"));
  CHECK_THAT(mistakeOf("void t(void *p) {\nint a[1000]; a[0] = 1;\nfor (;;) delay(a[0]); }\nvoid setup() { xTaskCreate(t, \"lamp\", 2048, NULL, 1, NULL); }\nvoid loop() { }"), ContainsSubstring("The stack of the task lamp is full"));
  CHECK_THAT(mistakeOf("QueueHandle_t q;\nvoid setup() {\nint a = 1;\nxQueueSend(q, &a, 0); }\nvoid loop() { }"), ContainsSubstring("4: This queue or semaphore was not created"));
  CHECK_THAT(notesOf("void t(void *p) { for (;;) { } }\nvoid setup() { xTaskCreatePinnedToCore(t, \"lamp\", 2048, NULL, 1, NULL, 0); }\nvoid loop() { }", 6 * kS), ContainsSubstring("The task lamp never waits"));
  CHECK_THAT(notesOf("void t(void *p) { for (;;) delay(10); }\nvoid setup() { xTaskCreatePinnedToCore(t, \"lamp\", 2048, NULL, 1, NULL, 1); }\nvoid loop() { }", kS, mcu::esp32c3()), ContainsSubstring("only one core"));
  // Too large for the memory: it says so to the program.
  CHECK(outputOf("Serial.print(xTaskCreate(t, \"t\", 400000, NULL, 1, NULL) == pdPASS);", "void t(void *p) { for (;;) delay(10); }") == "0[There is no memory for the task t.]");
}

TEST_CASE("the loop can end itself, and tasks give their memory back", "[mcu][tasks]") {
  Sketch s(R"(
void t(void *p) { for (int i = 0; i < 3; i++) { Serial.print(i); delay(10); } vTaskDelete(NULL); }
void setup() {
  Serial.begin(115200);
  unsigned before = ESP.getFreeHeap();
  for (int i = 0; i < 100; i++) { xTaskCreate(t, "t", 8192, NULL, 1, NULL); delay(50); }
  Serial.print(before - ESP.getFreeHeap() < 100);
}
void loop() { Serial.print("once"); vTaskDelete(NULL); Serial.print("never"); })");
  s.until(10 * kS);
  const std::string all = s.machine.takeOutput();
  CHECK(all.size() == 305);
  CHECK(all.ends_with("0121once"));
  CHECK(s.machine.sleepsUntil() > 1000 * kS);
}

TEST_CASE("the same program with tasks always does the same", "[mcu][tasks]") {
  const std::string source = "void t(void *p) { for (;;) { Serial.print((const char *)p); delayMicroseconds(random(900)); vTaskDelay(random(3)); } }\n"
                             "void setup() { Serial.begin(2000000); const char *names[] = {\"a\", \"b\", \"c\", \"d\"}; for (const char *s : names) xTaskCreate(t, s, 2048, (void *)s, random(1, 4), NULL); }\nvoid loop() { Serial.print(\"-\"); delay(1); }";
  Sketch whole(source), sliced(source);
  whole.until(kS);
  for (mcu::Nanoseconds t = 0; t < kS;) sliced.until(t += 777'777);
  sliced.until(kS + 1);
  const std::string a = whole.machine.takeOutput(), b = sliced.machine.takeOutput();
  CHECK(a.size() > 1500);
  CHECK(a.substr(0, 1500) == b.substr(0, 1500));
}

TEST_CASE("hardware timers call a function in both versions of the package", "[mcu][tasks]") {
  for (const char *setup : {"timer = timerBegin(1000000); timerAttachInterrupt(timer, &tick); timerAlarm(timer, 2500, true, 0);",
                            "timer = timerBegin(0, 80, true); timerAttachInterrupt(timer, &tick, true); timerAlarmWrite(timer, 2500, true); timerAlarmEnable(timer);"}) {
    Sketch s("hw_timer_t *timer = NULL;\nportMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;\nvolatile bool on = false;\nvoid IRAM_ATTR tick() { portENTER_CRITICAL_ISR(&mux); on = !on; portEXIT_CRITICAL_ISR(&mux); digitalWrite(4, on); }\n"
             "void setup() { pinMode(4, OUTPUT); " + std::string(setup) + " }\nvoid loop() { }");
    s.change();
    const mcu::Nanoseconds first = s.change();
    for (int i = 1; i < 20; ++i) CHECK(isNear(s.change(), first + i * 2500 * kUs, 5 * kUs));
  }
  CHECK(outputOf("hw_timer_t *t = timerBegin(1000000); delay(10); Serial.print(timerRead(t) / 100); timerStop(t); delay(10); Serial.print(timerRead(t) / 100); timerWrite(t, 0); timerStart(t); delay(1); Serial.print(timerRead(t) / 100);") == "10010010");
}

TEST_CASE("Ticker, esp_timer and the timers of FreeRTOS", "[mcu][tasks]") {
  CHECK(outputOf("a.attach(0.01, plain); b.attach_ms(20, with, 7); c.once_ms(35, plain); d.attach_ms(50, [] { Serial.print(\"L\"); }); delay(55); a.detach(); b.detach(); d.detach(); delay(50); Serial.print(a.active());",
                 "#include <Ticker.h>\nTicker a, b, c, d;\nvoid plain() { Serial.print(\"p\"); }\nvoid with(int n) { Serial.print(n); }") == "pp7ppp7pL0");
  CHECK(outputOf("esp_timer_create_args_t args = {}; args.callback = &call; args.arg = (void *)\"e\"; args.name = \"x\"; esp_timer_handle_t t; esp_timer_create(&args, &t); esp_timer_start_periodic(t, 10000); delay(35); esp_timer_stop(t); delay(20); esp_timer_start_once(t, 500); delay(5); Serial.print(esp_timer_get_time() > 50000);",
                 "void call(void *p) { Serial.print((const char *)p); }") == "eeee1");
  CHECK(outputOf("TimerHandle_t t = xTimerCreate(\"t\", pdMS_TO_TICKS(10), pdTRUE, (void *)5, call), o = xTimerCreate(\"o\", 15, pdFALSE, (void *)9, call); xTimerStart(t, 0); xTimerStart(o, 0); delay(35); xTimerStop(t, 0); delay(30); Serial.print(xTimerIsTimerActive(o));",
                 "void call(TimerHandle_t t) { Serial.print((int)pvTimerGetTimerID(t)); }") == "59550");
}

TEST_CASE("an interrupt can have a value of its own", "[mcu][tasks]") {
  Sketch s("int n = 0;\nvoid count(void *p) { (*(int *)p) += 3; }\nvoid setup() { Serial.begin(115200); pinMode(4, INPUT); attachInterruptArg(4, count, &n, RISING); }\nvoid loop() { delay(10); Serial.print(n); }");
  s.until(5 * kMs);
  s.machine.setLevel(4, true);
  s.until(15 * kMs);
  CHECK(s.machine.takeOutput() == "3");
}

TEST_CASE("touchRead tells whether something is connected", "[mcu][tasks]") {
  const std::string source = "void setup() { Serial.begin(115200); Serial.print(touchRead(T4)); }\nvoid loop() { }";
  const auto read = [&](const mcu::Board &board, std::optional<double> volts) {
    Sketch s(source, board);
    while (s.machine.run(kS) != mcu::Machine::Stop::Time)
      if (s.machine.voltagePin() >= 0) s.machine.answer(volts);
    CHECK(s.machine.notes().empty());
    return std::stoi(s.machine.takeOutput());
  };
  CHECK(read(mcu::esp32(), {}) > 50);
  CHECK(read(mcu::esp32(), 0) < 20);
  CHECK(read(mcu::esp32s3(), 0) > 3 * read(mcu::esp32s3(), {})); // the other way round
  CHECK_THAT(notesOf("void setup() { touchRead(2); }\nvoid loop() { }", kS, mcu::esp32c3()), ContainsSubstring("cannot feel a touch"));
  CHECK_THAT(notesOf("void setup() { touchRead(5); }\nvoid loop() { }", kS), ContainsSubstring("touchRead() works at GPIO"));
}

TEST_CASE("the PID library controls a simple process", "[mcu][tasks]") {
  // A heater: with 100 of 255 it settles at 40 degrees above the room.
  CHECK(outputOf("p.SetMode(AUTOMATIC); p.SetSampleTime(100); bool within = true; for (int i = 0; i < 190; i++) { p.Compute(); in += (20 + out * 0.4 - in) * 0.05; within = within && out >= 0 && out <= 255; delay(100); } Serial.print(fabs(in - 60) < 0.1); Serial.print(fabs(out - 100) < 1); Serial.print(within); Serial.print(p.GetKp());",
                 "#include <PID_v1.h>\ndouble set = 60, in = 20, out = 0;\nPID p(&in, &out, &set, 4, 3, 0.1, DIRECT);") == "1114.00");
}

TEST_CASE("texts and numbers in the flash memory", "[mcu][tasks]") {
  CHECK(outputOf("Serial.print(F(\"a\")); Serial.print(text); for (int i = 0; i < 3; i++) Serial.print(pgm_read_byte(&numbers[i])); Serial.print(pgm_read_word(words + 1)); char b[8]; strcpy_P(b, text); Serial.print(b); Serial.print(strlen_P(text));",
                 "const char text[] PROGMEM = \"bcd\";\nconst uint8_t numbers[] PROGMEM = {1, 2, 3};\nconst uint16_t words[] PROGMEM = {500, 600};") == "abcd123600bcd3");
}

TEST_CASE("an interrupt wakes a task after loop() ended itself", "[mcu][tasks]") {
  Sketch s("SemaphoreHandle_t gave;\nhw_timer_t *timer;\nvoid IRAM_ATTR tick() { xSemaphoreGiveFromISR(gave, NULL); }\nvoid say(void *p) { for (;;) { xSemaphoreTake(gave, portMAX_DELAY); Serial.print(\"x\"); } }\n"
           "void setup() { Serial.begin(115200); gave = xSemaphoreCreateBinary(); configASSERT(gave); xTaskCreate(say, \"say\", 2048, NULL, 2, NULL); timer = timerBegin(1000000); timerAttachInterrupt(timer, tick); timerAlarm(timer, 10000, true, 0); }\nvoid loop() { vTaskDelete(NULL); }");
  s.until(105 * kMs);
  CHECK(s.machine.takeOutput() == "xxxxxxxxxx");
}
