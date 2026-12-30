// SPDX-License-Identifier: GPL-3.0-or-later
// TWAI, the CAN controller inside the ESP32. It needs a transceiver such as the
// SN65HVD230 on its two pins. In the simulator the controller talks to the
// transceiver over serial port 1, so Serial1 is taken while TWAI runs.
#include <HardwareSerial.h>


#ifndef ESP_OK
#define ESP_OK 0
#endif
#define ESP_FAIL -1
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_TIMEOUT 0x107

#define TWAI_MODE_NORMAL 0

struct twai_general_config_t {
  int tx_io = 5;
  int rx_io = 4;
  int mode = 0;
};
struct twai_timing_config_t {
  int code = 20;  // bit rate / 25000
};
struct twai_filter_config_t {
  int acceptance = 0;
};
struct twai_message_t {
  uint32_t identifier = 0;
  uint8_t extd = 0;
  uint8_t data_length_code = 0;
  uint8_t data[8];
};

twai_general_config_t __twaiGeneral(int tx, int rx, int mode) {
  twai_general_config_t config;
  config.tx_io = tx;
  config.rx_io = rx;
  config.mode = mode;
  return config;
}
twai_timing_config_t __twaiTiming(int code) {
  twai_timing_config_t config;
  config.code = code;
  return config;
}
#define TWAI_GENERAL_CONFIG_DEFAULT(tx, rx, mode) __twaiGeneral(tx, rx, mode)
#define TWAI_TIMING_CONFIG_125KBITS() __twaiTiming(5)
#define TWAI_TIMING_CONFIG_250KBITS() __twaiTiming(10)
#define TWAI_TIMING_CONFIG_500KBITS() __twaiTiming(20)
#define TWAI_TIMING_CONFIG_1MBITS() __twaiTiming(40)
#define TWAI_FILTER_CONFIG_ACCEPT_ALL() twai_filter_config_t()

int __twaiTx = -1;
int __twaiRx = -1;
int __twaiCode = 20;
bool __twaiStarted = false;
uint8_t __twaiIn[5][13];  // frames that came and are not read yet
int __twaiCount = 0;
int __twaiAnswer = 0;  // 'A' or 'N' for the frame sent last

// Takes what the transceiver said.
void __twaiListen() {
  while (Serial1.available()) {
    int kind = Serial1.read();
    if (kind == 'A' || kind == 'N') __twaiAnswer = kind;
    if (kind != 'F') continue;
    uint8_t frame[13];
    for (int i = 0; i < 13; i++) {
      unsigned long begun = millis();
      while (!Serial1.available() && millis() - begun < 2) delay(1);
      frame[i] = Serial1.read();
    }
    if (__twaiCount < 5) {
      for (int i = 0; i < 13; i++) __twaiIn[__twaiCount][i] = frame[i];
      __twaiCount++;
    }
  }
}

int twai_driver_install(const twai_general_config_t *general, const twai_timing_config_t *timing, const twai_filter_config_t *filter) {
  __twaiTx = general->tx_io;
  __twaiRx = general->rx_io;
  __twaiCode = timing->code;
  return ESP_OK;
}
int twai_start() {
  if (__twaiTx < 0) return ESP_ERR_INVALID_STATE;
  Serial1.begin(1000000, SERIAL_8N1, __twaiRx, __twaiTx);
  delay(2);
  Serial1.write('S');
  Serial1.write(__twaiCode);
  __twaiStarted = true;
  return ESP_OK;
}
int twai_stop() {
  __twaiStarted = false;
  return ESP_OK;
}
int twai_driver_uninstall() {
  __twaiTx = -1;
  return ESP_OK;
}

int twai_transmit(const twai_message_t *message, int ticks) {
  if (!__twaiStarted) return ESP_ERR_INVALID_STATE;
  if (message->data_length_code > 8) return ESP_FAIL;
  uint32_t id = message->identifier;
  uint8_t frame[14];
  frame[0] = 'F';
  if (message->extd) {
    frame[1] = id >> 21;
    frame[2] = ((id >> 13) & 0xE0) | 0x08 | ((id >> 16) & 3);
    frame[3] = id >> 8;
    frame[4] = id;
  } else {
    frame[1] = id >> 3;
    frame[2] = (id << 5) & 0xE0;
    frame[3] = 0;
    frame[4] = 0;
  }
  frame[5] = message->data_length_code;
  for (int i = 0; i < 8; i++) frame[6 + i] = i < message->data_length_code ? message->data[i] : 0;
  __twaiListen();
  __twaiAnswer = 0;
  Serial1.write(frame, 14);
  unsigned long begun = millis();
  while (__twaiAnswer == 0) {
    if (millis() - begun > 50) return ESP_ERR_TIMEOUT;  // no transceiver
    delay(1);
    __twaiListen();
  }
  return __twaiAnswer == 'A' ? ESP_OK : ESP_FAIL;
}

int twai_receive(twai_message_t *message, int ticks) {
  if (!__twaiStarted) return ESP_ERR_INVALID_STATE;
  unsigned long begun = millis();
  __twaiListen();
  while (__twaiCount == 0) {
    if (millis() - begun >= ticks) return ESP_ERR_TIMEOUT;
    delay(1);
    __twaiListen();
  }
  uint32_t id = ((uint32_t)__twaiIn[0][0] << 3) | (__twaiIn[0][1] >> 5);
  message->extd = (__twaiIn[0][1] & 0x08) ? 1 : 0;
  if (message->extd) {
    id = (id << 2) | (__twaiIn[0][1] & 3);
    id = (id << 8) | __twaiIn[0][2];
    id = (id << 8) | __twaiIn[0][3];
  }
  message->identifier = id;
  message->data_length_code = __twaiIn[0][4] & 15;
  for (int i = 0; i < 8; i++) message->data[i] = __twaiIn[0][5 + i];
  __twaiCount--;
  for (int n = 0; n < __twaiCount; n++)
    for (int i = 0; i < 13; i++) __twaiIn[n][i] = __twaiIn[n + 1][i];
  return ESP_OK;
}
