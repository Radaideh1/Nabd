// SPDX-License-Identifier: GPL-3.0-or-later
// Counts the steps of a rotary encoder. On the real chip its counters do that; here it
// happens with interrupts.
#include <__encoder.h>

enum class encType { single, half, full };
enum class puType { up, down, none };

class ESP32Encoder {
public:
  static puType useInternalWeakPullResistors;

  ESP32Encoder(bool always_interrupt = false) { }
  // To the right it counts up if the first pin is DT and the second one CLK.
  void attachSingleEdge(int a, int b) { attach(a, b, 1); }
  void attachHalfQuad(int a, int b) { attach(a, b, 2); }
  void attachFullQuad(int a, int b) { attach(a, b, 4); }
  bool isAttached() { return attached_; }
  void detach() {
    if (!attached_) return;
    detachInterrupt(turns_.a);
    detachInterrupt(turns_.b);
    turns_.runs = false;
  }

  int64_t getCount() { return turns_.count; }
  int64_t clearCount() { return turns_.count = 0; }
  void setCount(int64_t value) { turns_.count = value; }
  int64_t pauseCount() {
    turns_.runs = false;
    return 0;
  }
  int64_t resumeCount() {
    turns_.runs = attached_;
    return 0;
  }
  void setFilter(uint16_t value) { }

private:
  void attach(int a, int b, int mode) {
    if (attached_) return;
    attached_ = __follow(&turns_, a, b, mode, useInternalWeakPullResistors == puType::up ? INPUT_PULLUP : useInternalWeakPullResistors == puType::down ? INPUT_PULLDOWN : INPUT);
  }
  __Turns turns_;
  bool attached_ = false;
};
puType ESP32Encoder::useInternalWeakPullResistors = puType::down;
