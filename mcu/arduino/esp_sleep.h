// SPDX-License-Identifier: GPL-3.0-or-later
// Light and deep sleep of the ESP32. After a deep sleep the program starts again
// with setup(); only the variables marked RTC_DATA_ATTR keep their values.
#define ESP_SLEEP_WAKEUP_UNDEFINED 0
#define ESP_SLEEP_WAKEUP_EXT0 2
#define ESP_SLEEP_WAKEUP_TIMER 4
#ifndef ESP_OK
#define ESP_OK 0
#endif

typedef int esp_sleep_wakeup_cause_t;

int esp_sleep_enable_timer_wakeup(uint64_t microseconds) {
  __sleepTimer(microseconds);
  return ESP_OK;
}
int esp_sleep_enable_ext0_wakeup(int gpio, int level) {
  __sleepPin(gpio, level);
  return ESP_OK;
}
void esp_deep_sleep_start() {
  __sleepStart(1);
  __sleepDone(1);
}
void esp_deep_sleep(uint64_t microseconds) {
  __sleepTimer(microseconds);
  esp_deep_sleep_start();
}
int esp_light_sleep_start() {
  __sleepStart(0);
  __sleepDone(0);
  return ESP_OK;
}
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() { return __sleepCause(); }
