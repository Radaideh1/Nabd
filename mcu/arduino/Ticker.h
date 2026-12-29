// SPDX-License-Identifier: GPL-3.0-or-later
// Calls a function again and again, or once, beside the program.

class Ticker {
public:
  Ticker() {}

  void attach(float seconds, std::function<void()> call) { start(seconds * 1000, true, call); }
  void attach(float seconds, void (*call)(int), int value) { start(seconds * 1000, true, [call, value]() { call(value); }); }
  void attach(float seconds, void (*call)(void *), void *value) { start(seconds * 1000, true, [call, value]() { call(value); }); }
  void attach_ms(uint32_t milliseconds, std::function<void()> call) { start(milliseconds, true, call); }
  void attach_ms(uint32_t milliseconds, void (*call)(int), int value) { start(milliseconds, true, [call, value]() { call(value); }); }
  void attach_ms(uint32_t milliseconds, void (*call)(void *), void *value) { start(milliseconds, true, [call, value]() { call(value); }); }
  void once(float seconds, std::function<void()> call) { start(seconds * 1000, false, call); }
  void once(float seconds, void (*call)(int), int value) { start(seconds * 1000, false, [call, value]() { call(value); }); }
  void once(float seconds, void (*call)(void *), void *value) { start(seconds * 1000, false, [call, value]() { call(value); }); }
  void once_ms(uint32_t milliseconds, std::function<void()> call) { start(milliseconds, false, call); }
  void once_ms(uint32_t milliseconds, void (*call)(int), int value) { start(milliseconds, false, [call, value]() { call(value); }); }
  void once_ms(uint32_t milliseconds, void (*call)(void *), void *value) { start(milliseconds, false, [call, value]() { call(value); }); }

  void detach() {
    __alarmStop(number_);
    active_ = false;
  }
  bool active() { return active_; }

  void __call() {
    if (!repeats_) active_ = false;
    call_();
  }

private:
  void start(float milliseconds, bool repeats, std::function<void()> call);

  std::function<void()> call_;
  int number_ = -1;
  bool active_ = false, repeats_ = false;
};

void __tickerCalls(void *p) { ((Ticker *)p)->__call(); }
void Ticker::start(float milliseconds, bool repeats, std::function<void()> call) {
  call_ = call;
  repeats_ = repeats;
  active_ = true;
  number_ = __alarm(number_, __tickerCalls, this, (long long)(milliseconds * 1000.0) * 1000, repeats);
}
