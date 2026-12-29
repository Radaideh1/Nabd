// SPDX-License-Identifier: GPL-3.0-or-later
// The hardware timers of the ESP32, in the way of version 3 of its package and in
// that of version 2, and esp_timer.

struct hw_timer_t {
  void (*call)();
  void (*callWith)(void *);
  void *value;
  double tick; // nanoseconds
  long long started, counted; // when it began to count, and what it had then
  long long alarm; // ticks, 0 without one
  int number;
  bool runs, repeats;
};
void __timerCalls(void *p) {
  hw_timer_t *t = (hw_timer_t *)p;
  if (t->repeats) t->started = __nanoseconds(), t->counted = 0;
  if (t->callWith) t->callWith(t->value);
  else if (t->call) t->call();
}
uint64_t timerRead(hw_timer_t *t) { return t->counted + (t->runs ? (long long)((__nanoseconds() - t->started) / t->tick) : 0); }
void __timerSet(hw_timer_t *t) {
  long long left = t->alarm - (long long)timerRead(t);
  if (t->runs && t->alarm > 0 && left > 0) t->number = __alarm(t->number, __timerCalls, t, (long long)(left * t->tick), false, t->repeats ? (long long)(t->alarm * t->tick) : 0);
  else __alarmStop(t->number);
}
hw_timer_t *timerBegin(uint32_t frequency) {
  if (frequency == 0) return NULL;
  hw_timer_t *t = new hw_timer_t;
  t->call = NULL;
  t->callWith = NULL;
  t->value = NULL;
  t->tick = 1e9 / frequency;
  t->started = __nanoseconds();
  t->counted = 0;
  t->alarm = 0;
  t->number = -1;
  t->runs = true;
  t->repeats = false;
  return t;
}
hw_timer_t *timerBegin(int number, int divider, bool up) { return timerBegin((uint32_t)(80000000 / max(divider, 1))); }
void timerEnd(hw_timer_t *t) {
  __alarmDelete(t->number);
  delete t;
}
void timerAttachInterrupt(hw_timer_t *t, void (*call)()) { t->call = call; }
void timerAttachInterrupt(hw_timer_t *t, void (*call)(), bool edge) { t->call = call; }
void timerAttachInterruptArg(hw_timer_t *t, void (*call)(void *), void *value) {
  t->callWith = call;
  t->value = value;
}
void timerDetachInterrupt(hw_timer_t *t) {
  t->call = NULL;
  t->callWith = NULL;
}
void timerAlarm(hw_timer_t *t, uint64_t ticks, bool repeats, uint64_t count) {
  t->alarm = ticks;
  t->repeats = repeats;
  __timerSet(t);
}
void timerAlarmWrite(hw_timer_t *t, uint64_t ticks, bool repeats) {
  t->alarm = ticks;
  t->repeats = repeats;
}
void timerAlarmEnable(hw_timer_t *t) { __timerSet(t); }
void timerAlarmDisable(hw_timer_t *t) { __alarmStop(t->number); }
void timerStop(hw_timer_t *t) {
  t->counted = timerRead(t);
  t->runs = false;
  __alarmStop(t->number);
}
void timerStart(hw_timer_t *t) {
  if (t->runs) return;
  t->started = __nanoseconds();
  t->runs = true;
  __timerSet(t);
}
void timerWrite(hw_timer_t *t, uint64_t ticks) {
  t->counted = ticks;
  t->started = __nanoseconds();
  __timerSet(t);
}
void timerRestart(hw_timer_t *t) { timerWrite(t, 0); }
uint64_t timerReadMicros(hw_timer_t *t) { return (uint64_t)(timerRead(t) * t->tick / 1000); }
uint64_t timerReadMilis(hw_timer_t *t) { return timerReadMicros(t) / 1000; }

// --- esp_timer ---

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERROR_CHECK(x) (x)
#define ESP_TIMER_TASK 0
struct esp_timer_create_args_t {
  void (*callback)(void *);
  void *arg;
  int dispatch_method;
  const char *name;
  bool skip_unhandled_events;
};
struct __EspTimer {
  void (*call)(void *);
  void *value;
  int number;
};
typedef __EspTimer *esp_timer_handle_t;
esp_err_t esp_timer_create(const esp_timer_create_args_t *args, esp_timer_handle_t *timer) {
  __EspTimer *t = new __EspTimer;
  t->call = args->callback;
  t->value = args->arg;
  t->number = -1;
  *timer = t;
  return ESP_OK;
}
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t microseconds) {
  t->number = __alarm(t->number, t->call, t->value, microseconds * 1000, true);
  return ESP_OK;
}
esp_err_t esp_timer_start_once(esp_timer_handle_t t, uint64_t microseconds) {
  t->number = __alarm(t->number, t->call, t->value, microseconds * 1000, false);
  return ESP_OK;
}
esp_err_t esp_timer_stop(esp_timer_handle_t t) {
  __alarmStop(t->number);
  return ESP_OK;
}
esp_err_t esp_timer_delete(esp_timer_handle_t t) {
  __alarmDelete(t->number);
  delete t;
  return ESP_OK;
}
int64_t esp_timer_get_time() { return __nanoseconds() / 1000; }
