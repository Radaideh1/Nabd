// SPDX-License-Identifier: GPL-3.0-or-later
// Keys in rows and columns. The program pulls one column after the other to LOW and
// looks which rows follow.
#define makeKeymap(keys) ((char *)keys)
#define NO_KEY '\0'
#define LIST_MAX 10
#define OPEN LOW
#define CLOSED HIGH

typedef char KeypadEvent;
enum KeyState { IDLE, PRESSED, HOLD, RELEASED };

class Key {
public:
  char kchar = NO_KEY;
  int kcode = -1;
  KeyState kstate = IDLE;
  bool stateChanged = false;
  unsigned long since_ = 0;
};

class Keypad {
public:
  Key key[LIST_MAX];

  Keypad(char *map, const byte *rowPins, const byte *columnPins, byte rows, byte columns) : map_(map), rowPins_(rowPins), columnPins_(columnPins), rows_(rows), columns_(columns) { }

  // The key that was pressed since the last time, or NO_KEY.
  char getKey() {
    if (getKeys() && key[0].stateChanged && key[0].kstate == PRESSED) return key[0].kchar;
    return NO_KEY;
  }
  // True if something changed. All keys that are held are in key[].
  bool getKeys() {
    if (looked_ && millis() - last_ <= debounce_) return false;
    looked_ = true;
    last_ = millis();
    scan_();
    bool changed = false;
    // Those that went up are forgotten one turn later.
    for (int i = 0; i < LIST_MAX; i++) {
      key[i].stateChanged = false;
      if (key[i].kstate == RELEASED) {
        key[i].kstate = IDLE;
        key[i].stateChanged = true;
        tell_(key[i].kchar);
        key[i].kcode = -1;
        changed = true;
      } else if (key[i].kstate == IDLE) {
        key[i].kchar = NO_KEY;
      }
    }
    for (int row = 0; row < rows_; row++)
      for (int column = 0; column < columns_; column++) {
        int code = row * columns_ + column, place = find_(code);
        if (!(down_[row] >> column & 1) || place >= 0) continue;
        for (int i = 0; i < LIST_MAX; i++)
          if (key[i].kcode < 0 && !key[i].stateChanged) {
            key[i].kcode = code;
            key[i].kchar = map_[code];
            become_(i, PRESSED);
            changed = true;
            break;
          }
      }
    for (int i = 0; i < LIST_MAX; i++) {
      if (key[i].kcode < 0 || key[i].stateChanged) continue;
      if (!(down_[key[i].kcode / columns_] >> (key[i].kcode % columns_) & 1)) {
        become_(i, RELEASED);
        changed = true;
      } else if (key[i].kstate == PRESSED && millis() - key[i].since_ > hold_) {
        become_(i, HOLD);
        changed = true;
      }
    }
    return changed;
  }
  KeyState getState() { return key[0].kstate; }
  bool keyStateChanged() { return key[0].stateChanged; }
  bool isPressed(char wanted) {
    for (int i = 0; i < LIST_MAX; i++)
      if (key[i].kchar == wanted && key[i].kstate == PRESSED && key[i].stateChanged) return true;
    return false;
  }
  int findInList(char wanted) {
    for (int i = 0; i < LIST_MAX; i++)
      if (key[i].kchar == wanted) return i;
    return -1;
  }
  byte numKeys() { return LIST_MAX; }
  char waitForKey() {
    char found = NO_KEY;
    while ((found = getKey()) == NO_KEY) delay(1);
    return found;
  }
  void begin(char *map) { map_ = map; }
  void setDebounceTime(unsigned int milliseconds) { debounce_ = milliseconds < 1 ? 1 : milliseconds; }
  void setHoldTime(unsigned int milliseconds) { hold_ = milliseconds; }
  void addEventListener(void (*listener)(char)) { listener_ = listener; }

private:
  int find_(int code) {
    for (int i = 0; i < LIST_MAX; i++)
      if (key[i].kcode == code) return i;
    return -1;
  }
  void become_(int i, KeyState state) {
    key[i].kstate = state;
    key[i].stateChanged = true;
    key[i].since_ = millis();
    tell_(key[i].kchar);
  }
  void tell_(char which) {
    if (listener_ != nullptr) listener_(which);
  }
  void scan_() {
    for (int row = 0; row < rows_; row++) {
      pinMode(rowPins_[row], INPUT_PULLUP);
      down_[row] = 0;
    }
    for (int column = 0; column < columns_; column++) {
      pinMode(columnPins_[column], OUTPUT);
      digitalWrite(columnPins_[column], LOW);
      for (int row = 0; row < rows_; row++)
        if (digitalRead(rowPins_[row]) == LOW) down_[row] |= 1 << column;
      digitalWrite(columnPins_[column], HIGH);
      pinMode(columnPins_[column], INPUT);
    }
  }
  char *map_;
  const byte *rowPins_, *columnPins_;
  byte rows_, columns_;
  unsigned int down_[10];
  unsigned long last_ = 0;
  unsigned int debounce_ = 10, hold_ = 500;
  bool looked_ = false;
  void (*listener_)(char) = nullptr;
};
