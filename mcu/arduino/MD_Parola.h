// SPDX-License-Identifier: GPL-3.0-or-later
// Texts that move over matrices with a MAX7219.
#include <Print.h>
#include <MD_MAX72xx.h>

enum textPosition_t { PA_LEFT, PA_CENTER, PA_RIGHT };
enum textEffect_t { PA_NO_EFFECT, PA_PRINT, PA_SCROLL_UP, PA_SCROLL_DOWN, PA_SCROLL_LEFT, PA_SCROLL_RIGHT };

class MD_Parola : public Print {
public:
  MD_Parola(MD_MAX72XX::moduleType_t type, uint8_t select, uint8_t count = 1) : dots_(type, select, count) { }
  MD_Parola(MD_MAX72XX::moduleType_t type, uint8_t data, uint8_t clock, uint8_t select, uint8_t count) : dots_(type, data, clock, select, count) { }

  bool begin() {
    dots_.begin();
    dots_.control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
    return true;
  }
  MD_MAX72XX *getGraphicObject() { return &dots_; }
  void setIntensity(uint8_t level) { dots_.control(MD_MAX72XX::INTENSITY, level); }
  void displayShutdown(bool off) { dots_.control(MD_MAX72XX::SHUTDOWN, off ? MD_MAX72XX::ON : MD_MAX72XX::OFF); }
  void displayClear() {
    dots_.clear();
    dots_.update();
  }
  void setInvert(bool on) { inverted_ = on; }
  bool getInvert() { return inverted_; }
  void setCharSpacing(uint8_t columns) { gap_ = columns; }
  void setTextAlignment(textPosition_t where) { where_ = where; }
  textPosition_t getTextAlignment() { return where_; }

  // A text that stays: print() and all its relatives.
  size_t write(uint8_t letter) { return write(&letter, 1); }
  size_t write(const uint8_t *letters, size_t count) {
    own_ = "";
    for (int i = 0; i < count; i++)
      if (letters[i] >= 32) own_ += (char)letters[i];
    draw_(own_.c_str(), place_(getTextColumns(own_.c_str())), 0);
    phase_ = 3;
    return count;
  }

  // A text that moves. displayAnimate() must run again and again; it is true at the end.
  void displayText(const char *text, textPosition_t where, uint16_t speed, uint16_t pause, textEffect_t in, textEffect_t out = PA_NO_EFFECT) {
    text_ = text;
    where_ = where;
    speed_ = speed;
    pause_ = pause;
    in_ = in;
    out_ = out;
    displayReset();
  }
  void displayScroll(const char *text, textPosition_t where, textEffect_t effect, uint16_t speed) { displayText(text, where, speed, 0, effect, effect); }
  void setTextBuffer(const char *text) { text_ = text; }
  void setSpeed(uint16_t milliseconds) { speed_ = milliseconds; }
  void setPause(uint16_t milliseconds) { pause_ = milliseconds; }
  uint16_t getSpeed() { return speed_; }
  uint16_t getPause() { return pause_; }
  void setTextEffect(textEffect_t in, textEffect_t out) {
    in_ = in;
    out_ = out;
  }
  void displayReset() {
    phase_ = 0;
    fresh_ = true;
  }
  bool displayAnimate() {
    if (phase_ == 3 || text_ == nullptr) return true;
    int all = dots_.getColumnCount();
    if (fresh_) { // where it comes from
      fresh_ = false;
      width_ = getTextColumns(text_);
      target_ = width_ <= all ? place_(width_) : out_ == PA_NO_EFFECT && in_ == PA_SCROLL_LEFT ? all - width_ : 0;
      x_ = in_ == PA_SCROLL_LEFT ? all : in_ == PA_SCROLL_RIGHT ? -width_ : target_;
      y_ = in_ == PA_SCROLL_UP ? 8 : in_ == PA_SCROLL_DOWN ? -8 : 0;
      draw_(text_, x_, y_);
      last_ = millis();
      if (x_ == target_ && y_ == 0) phase_ = 1;
      return false;
    }
    if (millis() - last_ < (phase_ == 1 ? pause_ : speed_)) return false;
    last_ = millis();
    if (phase_ == 0) {
      step_(in_);
      if (x_ == target_ && y_ == 0) phase_ = 1;
    } else if (out_ == PA_NO_EFFECT) {
      phase_ = 3;
    } else if (out_ == PA_PRINT) {
      displayClear();
      phase_ = 3;
    } else {
      phase_ = 2;
      step_(out_);
      if (x_ >= all || x_ <= -width_ || y_ >= 8 || y_ <= -8) phase_ = 3;
    }
    return phase_ == 3;
  }
  uint16_t getTextColumns(const char *text) {
    int columns = 0;
    uint8_t dots[8];
    for (int i = 0; text[i]; i++) columns += dots_.getChar((uint8_t)text[i], 8, dots) + (i > 0 ? gap_ : 0);
    return columns;
  }

private:
  int place_(int width) {
    int free = (int)dots_.getColumnCount() - width;
    return where_ == PA_LEFT || free < 0 ? 0 : where_ == PA_RIGHT ? free : free / 2;
  }
  void step_(textEffect_t how) {
    if (how == PA_SCROLL_LEFT) x_--;
    else if (how == PA_SCROLL_RIGHT) x_++;
    else if (how == PA_SCROLL_UP) y_--;
    else if (how == PA_SCROLL_DOWN) y_++;
    draw_(text_, x_, y_);
  }
  // With its left side in this column, counted from the left, and so many rows lower.
  void draw_(const char *text, int x, int y) {
    int all = dots_.getColumnCount(), at = 0;
    uint8_t dots[8];
    for (int i = 0; i < all; i++) line_[i] = 0;
    for (int i = 0; text[i] && x + at < all; i++) {
      int width = dots_.getChar((uint8_t)text[i], 8, dots);
      for (int j = 0; j < width; j++)
        if (x + at + j >= 0 && x + at + j < all) line_[x + at + j] = y >= 0 ? dots[j] << y : dots[j] >> -y;
      at += width + gap_;
    }
    for (int i = 0; i < all; i++) dots_.setColumn(all - 1 - i, inverted_ ? ~line_[i] : line_[i]);
    dots_.update();
  }
  MD_MAX72XX dots_;
  const char *text_ = nullptr;
  String own_;
  textPosition_t where_ = PA_LEFT;
  textEffect_t in_ = PA_PRINT, out_ = PA_NO_EFFECT;
  uint16_t speed_ = 10, pause_ = 10;
  unsigned long last_ = 0;
  int phase_ = 3, x_ = 0, y_ = 0, target_ = 0, width_ = 0, gap_ = 1;
  bool inverted_ = false, fresh_ = false;
  uint8_t line_[128];
};
