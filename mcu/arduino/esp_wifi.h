// SPDX-License-Identifier: GPL-3.0-or-later
#include <WiFi.h>
#include <__timers.h>

#define WIFI_IF_STA 0
#define WIFI_IF_AP 1
#define WIFI_SECOND_CHAN_NONE 0
esp_err_t esp_wifi_get_mac(int which, uint8_t *to) {
  WiFi.macAddress(to);
  if (which == WIFI_IF_AP) to[5]++;
  return ESP_OK;
}
esp_err_t esp_wifi_set_channel(uint8_t channel, int second) { return ESP_OK; }
