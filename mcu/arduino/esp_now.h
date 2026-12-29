// SPDX-License-Identifier: GPL-3.0-or-later
// ESP-NOW: up to 250 bytes from board to board, without a router. The functions that
// it calls can have the parameters of version 2 or of version 3 of the ESP32 package.
#include <WiFi.h>
#include <__timers.h>

#define ESP_NOW_ETH_ALEN 6
#define ESP_NOW_KEY_LEN 16
#define ESP_NOW_MAX_DATA_LEN 250
#define ESP_NOW_MAX_TOTAL_PEER_NUM 20
#define ESP_ERR_ESPNOW_NOT_INIT 12389
#define ESP_ERR_ESPNOW_ARG 12390
#define ESP_ERR_ESPNOW_NO_MEM 12391
#define ESP_ERR_ESPNOW_FULL 12392
#define ESP_ERR_ESPNOW_NOT_FOUND 12393
#define ESP_ERR_ESPNOW_INTERNAL 12394
#define ESP_ERR_ESPNOW_EXIST 12395
#define WIFI_IF_STA 0
#define WIFI_IF_AP 1

enum esp_now_send_status_t { ESP_NOW_SEND_SUCCESS, ESP_NOW_SEND_FAIL };
struct esp_now_peer_info_t {
  uint8_t peer_addr[6];
  uint8_t lmk[16];
  uint8_t channel;
  int ifidx;
  bool encrypt;
  void *priv;
};
typedef esp_now_peer_info_t esp_now_peer_info;
struct wifi_pkt_rx_ctrl_t {
  int rssi;
  int channel;
};
struct esp_now_recv_info_t {
  uint8_t *src_addr;
  uint8_t *des_addr;
  wifi_pkt_rx_ctrl_t *rx_ctrl;
};
typedef esp_now_recv_info_t esp_now_recv_info;
struct wifi_tx_info_t {
  uint8_t *des_addr;
  uint8_t *src_addr;
};
typedef wifi_tx_info_t esp_now_send_info_t;
// Tutorials write esp_now_recv_cb_t(function), for either kind of parameters.
#define esp_now_recv_cb_t
#define esp_now_send_cb_t

bool __nowOn = false;
int __nowPeers = 0;
uint8_t __nowPeer[120];
void (*__nowGot2)(const uint8_t *, const uint8_t *, int) = nullptr;
void (*__nowGot3)(const esp_now_recv_info_t *, const uint8_t *, int) = nullptr;
void (*__nowSent2)(const uint8_t *, esp_now_send_status_t) = nullptr;
void (*__nowSent3)(const wifi_tx_info_t *, esp_now_send_status_t) = nullptr;

void __nowLooks(void *) {
  long long mac;
  uint8_t from[6], to[6], data[250];
  while ((mac = __net(__NET_DELIVERED)) >= 0) {
    for (int i = 0; i < 6; i++) to[i] = mac >> (40 - 8 * i);
    esp_now_send_status_t status = (mac >> 48 & 1) ? ESP_NOW_SEND_SUCCESS : ESP_NOW_SEND_FAIL;
    if (__nowSent2) __nowSent2(to, status);
    if (__nowSent3) {
      WiFi.macAddress(from);
      wifi_tx_info_t info;
      info.des_addr = to;
      info.src_addr = from;
      __nowSent3(&info, status);
    }
  }
  while (__net(__NET_WAITING)) {
    int count = __netTake(from, to, data);
    if (count < 0) break;
    if (__nowGot2) __nowGot2(from, data, count);
    if (__nowGot3) {
      wifi_pkt_rx_ctrl_t radio;
      radio.rssi = -50;
      radio.channel = 1;
      esp_now_recv_info_t info;
      info.src_addr = from;
      info.des_addr = to;
      info.rx_ctrl = &radio;
      __nowGot3(&info, data, count);
    }
  }
}

esp_err_t esp_now_init() {
  if (__wifiMode == WIFI_OFF) {
    __remark("esp_now_init() needs the radio. Call WiFi.mode(WIFI_STA) before it.");
    return ESP_ERR_ESPNOW_INTERNAL;
  }
  if (__nowOn) return ESP_OK;
  __nowOn = true;
  __net(__NET_HEAR, 1);
  __alarm(-1, __nowLooks, nullptr, 1000000, true);
  return ESP_OK;
}
esp_err_t esp_now_deinit() {
  __nowOn = false;
  __net(__NET_HEAR, 0);
  return ESP_OK;
}
int __nowFind(const uint8_t *peer) {
  for (int i = 0; i < __nowPeers; i++) {
    int same = 0;
    while (same < 6 && __nowPeer[6 * i + same] == peer[same]) same++;
    if (same == 6) return i;
  }
  return -1;
}
bool esp_now_is_peer_exist(const uint8_t *peer) { return __nowFind(peer) >= 0; }
esp_err_t esp_now_add_peer(const esp_now_peer_info_t *peer) {
  if (!__nowOn) return ESP_ERR_ESPNOW_NOT_INIT;
  if (__nowFind(peer->peer_addr) >= 0) return ESP_ERR_ESPNOW_EXIST;
  if (__nowPeers >= 20) return ESP_ERR_ESPNOW_FULL;
  memcpy(__nowPeer + 6 * __nowPeers++, peer->peer_addr, 6);
  return ESP_OK;
}
esp_err_t esp_now_del_peer(const uint8_t *peer) {
  int i = __nowFind(peer);
  if (i < 0) return ESP_ERR_ESPNOW_NOT_FOUND;
  memcpy(__nowPeer + 6 * i, __nowPeer + 6 * --__nowPeers, 6);
  return ESP_OK;
}
esp_err_t esp_now_register_recv_cb(void (*call)(const uint8_t *, const uint8_t *, int)) {
  __nowGot2 = call;
  return __nowOn ? ESP_OK : ESP_ERR_ESPNOW_NOT_INIT;
}
esp_err_t esp_now_register_recv_cb(void (*call)(const esp_now_recv_info_t *, const uint8_t *, int)) {
  __nowGot3 = call;
  return __nowOn ? ESP_OK : ESP_ERR_ESPNOW_NOT_INIT;
}
esp_err_t esp_now_register_send_cb(void (*call)(const uint8_t *, esp_now_send_status_t)) {
  __nowSent2 = call;
  return __nowOn ? ESP_OK : ESP_ERR_ESPNOW_NOT_INIT;
}
esp_err_t esp_now_register_send_cb(void (*call)(const wifi_tx_info_t *, esp_now_send_status_t)) {
  __nowSent3 = call;
  return __nowOn ? ESP_OK : ESP_ERR_ESPNOW_NOT_INIT;
}
esp_err_t esp_now_send(const uint8_t *peer, const uint8_t *data, size_t count) {
  if (!__nowOn) return ESP_ERR_ESPNOW_NOT_INIT;
  if (count == 0 || count > 250) {
    __remark("esp_now_send() takes 1 to 250 bytes at a time.");
    return ESP_ERR_ESPNOW_ARG;
  }
  if (peer == nullptr) { // to all that were added
    if (__nowPeers == 0) return ESP_ERR_ESPNOW_NOT_FOUND;
    for (int i = 0; i < __nowPeers; i++)
      if (!__netFrame(__nowPeer + 6 * i, data, count)) return ESP_ERR_ESPNOW_NO_MEM;
    return ESP_OK;
  }
  if (__nowFind(peer) < 0) {
    __remark("esp_now_send() knows this address only after esp_now_add_peer().");
    return ESP_ERR_ESPNOW_NOT_FOUND;
  }
  return __netFrame(peer, data, count) ? ESP_OK : ESP_ERR_ESPNOW_NO_MEM;
}
