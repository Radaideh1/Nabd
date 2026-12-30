// SPDX-License-Identifier: GPL-3.0-or-later
// Receives the codes of an infrared remote control that uses NEC.
#include <Print.h>

#define NEC 8
#define UNKNOWN 0
#define ENABLE_LED_FEEDBACK true
#define DISABLE_LED_FEEDBACK false

struct IRData {
  int protocol = 0;
  uint16_t address = 0;
  uint16_t command = 0;
  uint32_t decodedRawData = 0;
  uint8_t flags = 0;
};

volatile uint32_t __irBits = 0;
volatile int __irCount = -1; // -1: waiting for the long pulse at the start
volatile bool __irReady = false, __irLeader = false;
volatile unsigned long __irLast = 0;
int __irPin = 4;

void __irEdge() {
  unsigned long now = micros();
  unsigned long span = now - __irLast;
  __irLast = now;
  if (digitalRead(__irPin) == HIGH) { // light is over
    if (span > 8000) __irLeader = true;
  } else if (__irLeader) { // the gap after the long pulse
    __irLeader = false;
    if (span > 3500 && !__irReady) {
      __irCount = 0;
      __irBits = 0;
    }
  } else if (__irCount >= 0) {
    if (span > 1100) __irBits = __irBits | (1UL << __irCount);
    __irCount = __irCount + 1;
    if (__irCount == 32) {
      __irCount = -1;
      __irReady = true;
    }
  }
}

class IRrecv {
public:
  IRData decodedIRData;

  void begin(int pin, bool feedback = false) {
    __irPin = pin;
    pinMode(pin, INPUT);
    attachInterrupt(digitalPinToInterrupt(pin), __irEdge, CHANGE);
  }
  bool decode() {
    if (!__irReady) return false;
    decodedIRData.protocol = NEC;
    decodedIRData.address = __irBits & 0xFF;
    decodedIRData.command = (__irBits >> 16) & 0xFF;
    decodedIRData.decodedRawData = __irBits;
    return true;
  }
  void resume() { __irReady = false; }
  void stop() { detachInterrupt(digitalPinToInterrupt(__irPin)); }
  void printIRResultShort(Print *out) {
    out->print("Protocol=NEC Address=0x");
    out->print(decodedIRData.address, HEX);
    out->print(" Command=0x");
    out->println(decodedIRData.command, HEX);
  }
};

IRrecv IrReceiver;
