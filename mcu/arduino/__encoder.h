// SPDX-License-Identifier: GPL-3.0-or-later
// Two contacts that open and close one after the other, counted with interrupts. The
// libraries for encoders are made with it.

struct __Turns {
  uint8_t a = 0, b = 0, mode = 0; // 1, 2 or 4 counts for each step
  uint8_t before = 0;
  bool runs = false;
  volatile int32_t count = 0;
};
__Turns *__turns[8];
int __turnsUsed = 0;

void __turned() {
  for (int i = 0; i < __turnsUsed; i++) {
    __Turns *t = __turns[i];
    uint8_t now = digitalRead(t->a) << 1 | digitalRead(t->b), before = t->before;
    if (now == before) continue;
    t->before = now;
    if (!t->runs || (now ^ before) == 3) continue; // both at once: nobody knows the direction
    // It counts up while the second contact is ahead of the first one.
    bool isFirst = (now ^ before) == 2;
    int step = isFirst == ((now >> 1) == (now & 1)) ? 1 : -1;
    if (t->mode == 4 || (isFirst && (t->mode == 2 || now < 2))) t->count += step;
  }
}
bool __follow(__Turns *t, uint8_t a, uint8_t b, uint8_t mode, uint8_t kind) {
  if (__turnsUsed == 8) return false;
  pinMode(a, kind);
  pinMode(b, kind);
  t->a = a;
  t->b = b;
  t->mode = mode;
  t->before = digitalRead(a) << 1 | digitalRead(b);
  t->runs = true;
  __turns[__turnsUsed++] = t;
  attachInterrupt(a, __turned, CHANGE);
  attachInterrupt(b, __turned, CHANGE);
  return true;
}
