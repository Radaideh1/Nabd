// SPDX-License-Identifier: GPL-3.0-or-later
// Reads and writes JSON, with the functions of the usual library of this name
// (versions 6 and 7). A document needs no size here; if there is one, it is not used.
#include <HardwareSerial.h>
#include <Print.h>
#include <__text.h>

#define ARDUINOJSON_VERSION "7.0.0"
#define ARDUINOJSON_VERSION_MAJOR 7

struct __JsonNode {
  // 0 null, 1 bool, 2 whole number, 3 number, 4 text, 5 array, 6 object
  uint8_t kind = 0;
  uint8_t digits = 0; // of a number
  bool linked = false; // false for one that was only asked for: doc["nothing"]
  long long whole = 0;
  double real = 0;
  String key, text;
  __JsonNode *first = nullptr, *next = nullptr, *parent = nullptr;
};

inline __JsonNode *__jsonNew(__JsonNode *parent) {
  __JsonNode *n = (__JsonNode *)__storage(1, sizeof(__JsonNode));
  new (n) __JsonNode();
  n->parent = parent;
  return n;
}
inline void __jsonLink(__JsonNode *n) {
  if (n->linked || n->parent == nullptr) return;
  __JsonNode *p = n->parent;
  __jsonLink(p);
  uint8_t kind = n->key.length() > 0 ? 6 : 5;
  if (p->kind != kind) {
    p->kind = kind;
    p->first = nullptr;
  }
  __JsonNode *last = nullptr;
  for (__JsonNode *i = p->first; i != nullptr; i = i->next) {
    if (kind == 6 && i->key == n->key) { // the same place was asked for twice
      n->next = i->next;
      if (last == nullptr) p->first = n;
      else last->next = n;
      n->linked = true;
      return;
    }
    last = i;
  }
  if (last == nullptr) p->first = n;
  else last->next = n;
  n->linked = true;
}
inline void __jsonCopy(__JsonNode *to, const __JsonNode *from) {
  to->kind = from->kind;
  to->digits = from->digits;
  to->whole = from->whole;
  to->real = from->real;
  to->text = from->text;
  __JsonNode *first = nullptr, *last = nullptr;
  for (const __JsonNode *i = from->first; i != nullptr; i = i->next) {
    __JsonNode *n = __jsonNew(to);
    n->key = i->key;
    n->linked = true;
    __jsonCopy(n, i);
    if (last == nullptr) first = n;
    else last->next = n;
    last = n;
  }
  to->first = first;
}
inline void __jsonText(String &out, const String &text) {
  out += '"';
  for (unsigned int i = 0; i < text.length(); i++) {
    char c = text.charAt(i);
    if (c == '"') out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else out += c;
  }
  out += '"';
}
inline void __jsonWrite(String &out, const __JsonNode *n, int depth) { // depth below 0: all in one line
  char number[32];
  bool object = n->kind == 6, pretty = depth >= 0;
  switch (n->kind) {
  case 1: out += n->whole ? "true" : "false"; return;
  case 2: out += String(n->whole); return;
  case 3:
    if (isnan(n->real) || isinf(n->real)) {
      out += "null";
      return;
    }
    snprintf(number, sizeof(number), "%.*g", (int)n->digits, n->real);
    out += number;
    return;
  case 4: __jsonText(out, n->text); return;
  case 5:
  case 6: break;
  default: out += "null"; return;
  }
  out += object ? '{' : '[';
  for (const __JsonNode *i = n->first; i != nullptr; i = i->next) {
    if (pretty) {
      out += "\r\n";
      for (int k = 0; k <= depth; k++) out += "  ";
    }
    if (object) {
      __jsonText(out, i->key);
      out += pretty ? ": " : ":";
    }
    __jsonWrite(out, i, pretty ? depth + 1 : -1);
    if (i->next != nullptr) out += ',';
  }
  if (pretty && n->first != nullptr) {
    out += "\r\n";
    for (int k = 0; k < depth; k++) out += "  ";
  }
  out += object ? '}' : ']';
}

class JsonObject;
class JsonArray;

class JsonVariant {
public:
  __JsonNode *__node = nullptr;
  JsonVariant() { }
  JsonVariant(__JsonNode *n) : __node(n) { }

  bool isNull() const { return __node == nullptr || __node->kind == 0; }
  bool isUnbound() const { return __node == nullptr || !__node->linked; }
  size_t size() const {
    size_t count = 0;
    if (__node != nullptr)
      for (__JsonNode *i = __node->first; i != nullptr; i = i->next) count++;
    return count;
  }
  bool containsKey(const String &key) const { return __find(key) != nullptr; }
  void clear() {
    if (__node == nullptr) return;
    __node->first = nullptr;
    if (__node->kind < 5) __node->kind = 0;
  }
  void remove(const char *key) { __remove(__find(String(key))); }
  void remove(const String &key) { __remove(__find(key)); }
  void remove(int index) { __remove(__at(index)); }

  JsonVariant operator[](const char *key) const { return __member(String(key)); }
  JsonVariant operator[](const String &key) const { return __member(key); }
  JsonVariant operator[](int index) const {
    __JsonNode *n = __at(index);
    if (n == nullptr) n = __jsonNew(__node);
    return JsonVariant(n);
  }

  template <typename T> T as() const {
    T value;
    __get(value);
    return value;
  }
  template <typename T> bool is() const {
    T *kind = nullptr;
    return __is(kind);
  }
  template <typename T> T to() {
    T *kind = nullptr;
    __make(kind);
    return T(__node);
  }
  template <typename T> bool set(const T &value) {
    *this = value;
    return true;
  }

  operator bool() const { return as<bool>(); }
  operator int() const { return as<int>(); }
  operator unsigned int() const { return as<unsigned int>(); }
  operator long long() const { return as<long long>(); }
  operator float() const { return as<float>(); }
  operator double() const { return as<double>(); }
  operator const char *() const { return as<const char *>(); }
  operator String() const { return as<String>(); }

  JsonVariant &operator=(bool value) { return __whole(1, value); }
  JsonVariant &operator=(int value) { return __whole(2, value); }
  JsonVariant &operator=(unsigned int value) { return __whole(2, value); }
  JsonVariant &operator=(long long value) { return __whole(2, value); }
  JsonVariant &operator=(unsigned long long value) { return __whole(2, value); }
  JsonVariant &operator=(float value) { return __real(value, 7); }
  JsonVariant &operator=(double value) { return __real(value, 10); }
  JsonVariant &operator=(const char *value) {
    if (value == nullptr) return __whole(0, 0);
    return __words(String(value));
  }
  JsonVariant &operator=(const String &value) { return __words(value); }
  JsonVariant &operator=(const JsonVariant &other) {
    if (__node == nullptr) {
      __node = other.__node;
      return *this;
    }
    if (__node == other.__node) return *this;
    __jsonLink(__node);
    if (other.__node == nullptr) __node->kind = 0;
    else __jsonCopy(__node, other.__node);
    return *this;
  }

  bool operator==(const char *other) const { return __node != nullptr && __node->kind == 4 && __node->text == other; }
  bool operator==(const String &other) const { return __node != nullptr && __node->kind == 4 && __node->text == other; }
  bool operator==(int other) const { return __isNumber() && __number() == other; }
  bool operator==(double other) const { return __isNumber() && __number() == other; }
  bool operator==(bool other) const { return __node != nullptr && __node->kind == 1 && (__node->whole != 0) == other; }
  bool operator<(double other) const { return __number() < other; }
  bool operator>(double other) const { return __number() > other; }
  bool operator<=(double other) const { return __number() <= other; }
  bool operator>=(double other) const { return __number() >= other; }
  bool operator!=(const char *other) const { return !(*this == other); }
  bool operator!=(const String &other) const { return !(*this == other); }
  bool operator!=(int other) const { return !(*this == other); }
  bool operator!=(double other) const { return !(*this == other); }
  bool operator!=(bool other) const { return !(*this == other); }

  // The value, or this one if there is none of the kind.
  int operator|(int other) const { return __isNumber() ? as<int>() : other; }
  float operator|(float other) const { return __isNumber() ? as<float>() : other; }
  double operator|(double other) const { return __isNumber() ? as<double>() : other; }
  bool operator|(bool other) const { return __node != nullptr && __node->kind == 1 ? __node->whole != 0 : other; }
  const char *operator|(const char *other) const { return __node != nullptr && __node->kind == 4 ? __node->text.c_str() : other; }
  String operator|(const String &other) const { return __node != nullptr && __node->kind == 4 ? __node->text : other; }

  void add(bool value) { __new() = value; }
  void add(int value) { __new() = value; }
  void add(unsigned int value) { __new() = value; }
  void add(long long value) { __new() = value; }
  void add(float value) { __new() = value; }
  void add(double value) { __new() = value; }
  void add(const char *value) { __new() = value; }
  void add(const String &value) { __new() = value; }
  void add(const JsonVariant &value) { __new() = value; }
  template <typename T> T add() {
    JsonVariant made = __new();
    __jsonLink(made.__node);
    T *kind = nullptr;
    made.__make(kind);
    return T(made.__node);
  }
  JsonVariant createNestedArray() { return __nested(__new(), 5); }
  JsonVariant createNestedObject() { return __nested(__new(), 6); }
  JsonVariant createNestedArray(const String &key) { return __nested(__member(key), 5); }
  JsonVariant createNestedObject(const String &key) { return __nested(__member(key), 6); }

  // --- For the library itself ---
  JsonVariant __new() {
    if (__node != nullptr && __node->kind == 6) {
      __remark("add() is for a JSON array, but this is an object. Its values are gone now.");
    }
    return JsonVariant(__jsonNew(__node));
  }
  static JsonVariant __nested(JsonVariant made, uint8_t kind) {
    if (made.__node->parent == nullptr) return made;
    __jsonLink(made.__node);
    made.__node->kind = kind;
    made.__node->first = nullptr;
    return made;
  }
  __JsonNode *__find(const String &key) const {
    if (__node == nullptr || __node->kind != 6) return nullptr;
    for (__JsonNode *i = __node->first; i != nullptr; i = i->next)
      if (i->key == key) return i;
    return nullptr;
  }
  __JsonNode *__at(int index) const {
    if (__node == nullptr || __node->kind < 5) return nullptr;
    __JsonNode *i = __node->first;
    while (i != nullptr && index-- > 0) i = i->next;
    return i;
  }
  JsonVariant __member(const String &key) const {
    __JsonNode *n = __find(key);
    if (n == nullptr) {
      n = __jsonNew(__node);
      n->key = key;
    }
    return JsonVariant(n);
  }
  void __remove(__JsonNode *gone) {
    if (gone == nullptr) return;
    gone->linked = false;
    if (__node->first == gone) {
      __node->first = gone->next;
      return;
    }
    for (__JsonNode *i = __node->first; i != nullptr; i = i->next)
      if (i->next == gone) i->next = gone->next;
  }
  JsonVariant &__whole(uint8_t kind, long long value) {
    if (__node == nullptr) return *this;
    __jsonLink(__node);
    __node->kind = kind;
    __node->whole = value;
    __node->first = nullptr;
    return *this;
  }
  JsonVariant &__real(double value, uint8_t digits) {
    __whole(3, 0);
    if (__node == nullptr) return *this;
    __node->real = value;
    __node->digits = digits;
    return *this;
  }
  JsonVariant &__words(const String &value) {
    __whole(4, 0);
    if (__node != nullptr) __node->text = value;
    return *this;
  }
  bool __isNumber() const { return __node != nullptr && (__node->kind == 2 || __node->kind == 3); }
  double __number() const {
    if (__node == nullptr) return 0;
    if (__node->kind == 3) return __node->real;
    if (__node->kind == 4) return __node->text.toDouble();
    return __node->kind == 1 || __node->kind == 2 ? (double)__node->whole : 0;
  }
  long long __integer() const {
    if (__node != nullptr && (__node->kind == 1 || __node->kind == 2)) return __node->whole;
    return (long long)__number();
  }
  void __get(bool &v) const { v = __node != nullptr && (__node->kind >= 4 || __number() != 0); }
  void __get(int8_t &v) const { v = __integer(); }
  void __get(uint8_t &v) const { v = __integer(); }
  void __get(int16_t &v) const { v = __integer(); }
  void __get(uint16_t &v) const { v = __integer(); }
  void __get(int &v) const { v = __integer(); }
  void __get(unsigned int &v) const { v = __integer(); }
  void __get(long long &v) const { v = __integer(); }
  void __get(unsigned long long &v) const { v = __integer(); }
  void __get(float &v) const { v = __number(); }
  void __get(double &v) const { v = __number(); }
  void __get(const char *&v) const { v = __node != nullptr && __node->kind == 4 ? __node->text.c_str() : nullptr; }
  void __get(String &v) const {
    v = "";
    if (__node == nullptr) v = "null";
    else if (__node->kind == 4) v = __node->text;
    else __jsonWrite(v, __node, -1);
  }
  void __get(JsonVariant &v) const { v.__node = __node; }

  bool __is(bool *) const { return __node != nullptr && __node->kind == 1; }
  bool __is(int8_t *) const { return __fits(-128, 127); }
  bool __is(uint8_t *) const { return __fits(0, 255); }
  bool __is(int16_t *) const { return __fits(-32768, 32767); }
  bool __is(uint16_t *) const { return __fits(0, 65535); }
  bool __is(int *) const { return __fits(-2147483648LL, 2147483647LL); }
  bool __is(unsigned int *) const { return __fits(0, 4294967295LL); }
  bool __is(long long *) const { return __node != nullptr && __node->kind == 2; }
  bool __is(float *) const { return __isNumber(); }
  bool __is(double *) const { return __isNumber(); }
  bool __is(const char **) const { return __node != nullptr && __node->kind == 4; }
  bool __is(String *) const { return __node != nullptr && __node->kind == 4; }
  bool __is(JsonVariant *) const { return __node != nullptr && __node->linked; }
  bool __is(JsonObject *) const { return __node != nullptr && __node->kind == 6; }
  bool __is(JsonArray *) const { return __node != nullptr && __node->kind == 5; }
  bool __fits(long long low, long long high) const { return __node != nullptr && __node->kind == 2 && __node->whole >= low && __node->whole <= high; }

  void __make(JsonObject *) { __whole(6, 0); }
  void __make(JsonArray *) { __whole(5, 0); }
  void __make(JsonVariant *) { __whole(0, 0); }
};

class JsonPair {
public:
  __JsonNode *__node = nullptr;
  String key() const { return __node->key; }
  JsonVariant value() const { return JsonVariant(__node); }
};

class JsonObject : public JsonVariant {
public:
  JsonObject() { }
  JsonObject(__JsonNode *n) : JsonVariant(n) { }
  JsonObject(const JsonVariant &v) : JsonVariant(v.__node != nullptr && v.__node->kind == 6 ? v.__node : nullptr) { }
  JsonPair *begin() {
    size_t count = size(), at = 0;
    JsonPair *all = (JsonPair *)__storage(count + 1, sizeof(JsonPair));
    if (count > 0)
      for (__JsonNode *i = __node->first; i != nullptr; i = i->next) all[at++].__node = i;
    end_ = all + count;
    return all;
  }
  JsonPair *end() { return end_; }

private:
  JsonPair *end_ = nullptr;
};

class JsonArray : public JsonVariant {
public:
  JsonArray() { }
  JsonArray(__JsonNode *n) : JsonVariant(n) { }
  JsonArray(const JsonVariant &v) : JsonVariant(v.__node != nullptr && v.__node->kind == 5 ? v.__node : nullptr) { }
  JsonVariant *begin() {
    size_t count = size(), at = 0;
    JsonVariant *all = (JsonVariant *)__storage(count + 1, sizeof(JsonVariant));
    if (count > 0)
      for (__JsonNode *i = __node->first; i != nullptr; i = i->next) all[at++].__node = i;
    end_ = all + count;
    return all;
  }
  JsonVariant *end() { return end_; }

private:
  JsonVariant *end_ = nullptr;
};
typedef JsonObject JsonObjectConst;
typedef JsonArray JsonArrayConst;
typedef JsonVariant JsonVariantConst;

class JsonDocument : public JsonVariant {
public:
  JsonDocument() { __start(); }
  JsonDocument(size_t size) { __start(); }
  JsonDocument(const JsonDocument &other) {
    __start();
    __jsonCopy(__node, other.__node);
  }
  JsonDocument &operator=(const JsonDocument &other) {
    if (this != &other) __jsonCopy(__node, other.__node);
    return *this;
  }
  void clear() { __start(); }
  bool overflowed() const { return false; }
  size_t capacity() const { return 65536; }
  size_t memoryUsage() const { return 16 * size(); }
  void shrinkToFit() { }
  void garbageCollect() { }

private:
  void __start() {
    __node = __jsonNew(nullptr);
    __node->linked = true;
  }
};
class DynamicJsonDocument : public JsonDocument {
public:
  DynamicJsonDocument(size_t size) { }
};
template <size_t N> class StaticJsonDocument : public JsonDocument { };

class DeserializationError {
public:
  enum Code { Ok, EmptyInput, IncompleteInput, InvalidInput, NoMemory, TooDeep };
  DeserializationError() { }
  DeserializationError(Code c) : code_(c) { }
  Code code() const { return code_; }
  operator bool() const { return code_ != Ok; }
  bool operator==(Code c) const { return code_ == c; }
  bool operator!=(Code c) const { return code_ != c; }
  const char *c_str() const {
    switch (code_) {
    case Ok: return "Ok";
    case EmptyInput: return "EmptyInput";
    case IncompleteInput: return "IncompleteInput";
    case NoMemory: return "NoMemory";
    case TooDeep: return "TooDeep";
    default: return "InvalidInput";
    }
  }
  const char *f_str() const { return c_str(); }

private:
  Code code_ = Ok;
};

class __JsonReader {
public:
  __JsonReader(const String &text) : text_(text), size_(text.length()) { }
  DeserializationError read(JsonDocument &doc) {
    doc.clear();
    space_();
    if (at_ >= size_) return DeserializationError(DeserializationError::EmptyInput);
    DeserializationError::Code code = value_(doc.__node, 0);
    if (code != DeserializationError::Ok) doc.clear();
    return DeserializationError(code);
  }

private:
  String text_;
  int at_ = 0, size_ = 0;

  void space_() {
    while (at_ < size_ && isspace(text_.charAt(at_))) at_++;
  }
  DeserializationError::Code bad_() { return at_ >= size_ ? DeserializationError::IncompleteInput : DeserializationError::InvalidInput; }
  DeserializationError::Code words_(String &into) {
    char quote = text_.charAt(at_++);
    int start = at_;
    while (at_ < size_) {
      char c = text_.charAt(at_);
      if (c == quote) {
        into += text_.substring(start, at_++);
        return DeserializationError::Ok;
      }
      at_++;
      if (c != '\\') continue;
      into += text_.substring(start, at_ - 1);
      if (at_ >= size_) break;
      c = text_.charAt(at_++);
      if (c == 'u') {
        if (at_ + 4 > size_) break;
        long code = strtol(text_.substring(at_, at_ + 4).c_str(), nullptr, 16);
        at_ += 4;
        if (code < 0x80) into += (char)code;
        else {
          if (code < 0x800) into += (char)(0xC0 | code >> 6);
          else {
            into += (char)(0xE0 | code >> 12);
            into += (char)(0x80 | (code >> 6 & 63));
          }
          into += (char)(0x80 | (code & 63));
        }
      } else into += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c;
      start = at_;
    }
    at_ = size_;
    return DeserializationError::IncompleteInput;
  }
  DeserializationError::Code value_(__JsonNode *n, int depth) {
    if (depth > 10) return DeserializationError::TooDeep;
    space_();
    if (at_ >= size_) return DeserializationError::IncompleteInput;
    char c = text_.charAt(at_);
    if (c == '{' || c == '[') {
      bool object = c == '{';
      char close = object ? '}' : ']';
      at_++;
      n->kind = object ? 6 : 5;
      __JsonNode *last = nullptr;
      space_();
      if (at_ < size_ && text_.charAt(at_) == close) {
        at_++;
        return DeserializationError::Ok;
      }
      while (true) {
        __JsonNode *made = __jsonNew(n);
        made->linked = true;
        if (object) {
          space_();
          if (at_ >= size_ || (text_.charAt(at_) != '"' && text_.charAt(at_) != '\'')) return bad_();
          DeserializationError::Code code = words_(made->key);
          if (code != DeserializationError::Ok) return code;
          space_();
          if (at_ >= size_ || text_.charAt(at_) != ':') return bad_();
          at_++;
        }
        DeserializationError::Code code = value_(made, depth + 1);
        if (code != DeserializationError::Ok) return code;
        if (last == nullptr) n->first = made;
        else last->next = made;
        last = made;
        space_();
        if (at_ >= size_) return DeserializationError::IncompleteInput;
        c = text_.charAt(at_);
        if (c != ',' && c != close) return DeserializationError::InvalidInput;
        at_++;
        if (c == close) return DeserializationError::Ok;
      }
    }
    if (c == '"' || c == '\'') {
      n->kind = 4;
      return words_(n->text);
    }
    int start = at_;
    while (at_ < size_ && (isalnum(text_.charAt(at_)) || text_.charAt(at_) == '-' || text_.charAt(at_) == '+' || text_.charAt(at_) == '.')) at_++;
    String token = text_.substring(start, at_);
    if (token == "null") return DeserializationError::Ok;
    if (token == "true" || token == "false") {
      n->kind = 1;
      n->whole = token == "true";
      return DeserializationError::Ok;
    }
    if (at_ >= size_ && (String("true").startsWith(token) || String("false").startsWith(token) || String("null").startsWith(token))) return DeserializationError::IncompleteInput;
    bool fraction = false;
    if (token.length() == 0) return DeserializationError::InvalidInput;
    for (unsigned int i = 0; i < token.length(); i++) {
      char d = token.charAt(i);
      if (d == '.' || d == 'e' || d == 'E') fraction = true;
      else if (!isdigit(d) && d != '-' && d != '+') return DeserializationError::InvalidInput;
    }
    if (fraction || token.length() > 18) {
      n->kind = 3;
      n->real = token.toDouble();
      n->digits = 10;
    } else {
      n->kind = 2;
      bool below = token.charAt(0) == '-';
      for (unsigned int i = 0; i < token.length(); i++)
        if (isdigit(token.charAt(i))) n->whole = 10 * n->whole + (token.charAt(i) - '0');
      if (below) n->whole = -n->whole;
    }
    return DeserializationError::Ok;
  }
};

inline DeserializationError deserializeJson(JsonDocument &doc, const String &text) {
  __JsonReader reader(text);
  return reader.read(doc);
}
inline DeserializationError deserializeJson(JsonDocument &doc, const char *text) {
  if (text == nullptr) return DeserializationError(DeserializationError::EmptyInput);
  return deserializeJson(doc, String(text));
}
inline DeserializationError deserializeJson(JsonDocument &doc, const char *text, size_t size) {
  char *all = (char *)__storage(size + 1, 1);
  memcpy(all, text, size);
  all[size] = 0;
  return deserializeJson(doc, String(all));
}
inline DeserializationError deserializeJson(JsonDocument &doc, const uint8_t *text, size_t size) { return deserializeJson(doc, (const char *)text, size); }
// From a file, a WiFiClient or a serial port.
inline DeserializationError deserializeJson(JsonDocument &doc, Print &from) { return deserializeJson(doc, from.readString()); }

inline size_t measureJson(const JsonVariant &json) {
  String all;
  __jsonWrite(all, json.__node, -1);
  return all.length();
}
inline size_t serializeJson(const JsonVariant &json, String &to) {
  to = "";
  __jsonWrite(to, json.__node, -1);
  return to.length();
}
inline size_t serializeJson(const JsonVariant &json, Print &to) {
  String all;
  __jsonWrite(all, json.__node, -1);
  return to.print(all);
}
inline size_t serializeJson(const JsonVariant &json, char *to, size_t size) {
  String all;
  __jsonWrite(all, json.__node, -1);
  if (all.length() >= size) __remark("The JSON text has " + String(all.length()) + " letters, but there is only room for " + String((unsigned int)size - 1) + ".");
  strlcpy(to, all.c_str(), size);
  return all.length() < size ? all.length() : size - 1;
}
template <size_t N> size_t serializeJson(const JsonVariant &json, char (&to)[N]) { return serializeJson(json, to, N); }
inline size_t serializeJsonPretty(const JsonVariant &json, String &to) {
  to = "";
  __jsonWrite(to, json.__node, 0);
  return to.length();
}
inline size_t serializeJsonPretty(const JsonVariant &json, Print &to) {
  String all;
  __jsonWrite(all, json.__node, 0);
  return to.print(all);
}
