// SPDX-License-Identifier: GPL-3.0-or-later
// Values with names that are still there after a reset.

enum PreferenceType { PT_I8, PT_U8, PT_I16, PT_U16, PT_I32, PT_U32, PT_I64, PT_U64, PT_STR, PT_BLOB, PT_INVALID };

class Preferences {
public:
  Preferences() { }

  bool begin(const char *name, bool readOnly = false, const char *partition = nullptr) {
    if (open_) return false;
    open_ = __flashOpen(name, readOnly);
    readOnly_ = readOnly;
    name_ = name;
    return open_;
  }
  void end() { open_ = false; }

  bool clear() { return mayWrite() && __flashRemove(name_.c_str(), ""); }
  bool remove(const char *key) { return mayWrite() && __flashRemove(name_.c_str(), key); }
  bool isKey(const char *key) { return isOpen() && __flashType(name_.c_str(), key) >= 0; }
  PreferenceType getType(const char *key) {
    int type = isOpen() ? __flashType(name_.c_str(), key) : -1;
    return type < 0 ? PT_INVALID : (PreferenceType)type;
  }
  size_t freeEntries() { return __flashFree(); }

  size_t putChar(const char *key, int8_t value) { return put(key, PT_I8, &value, 1); }
  size_t putUChar(const char *key, uint8_t value) { return put(key, PT_U8, &value, 1); }
  size_t putShort(const char *key, int16_t value) { return put(key, PT_I16, &value, 2); }
  size_t putUShort(const char *key, uint16_t value) { return put(key, PT_U16, &value, 2); }
  size_t putInt(const char *key, int32_t value) { return put(key, PT_I32, &value, 4); }
  size_t putUInt(const char *key, uint32_t value) { return put(key, PT_U32, &value, 4); }
  size_t putLong(const char *key, int32_t value) { return put(key, PT_I32, &value, 4); }
  size_t putULong(const char *key, uint32_t value) { return put(key, PT_U32, &value, 4); }
  size_t putLong64(const char *key, int64_t value) { return put(key, PT_I64, &value, 8); }
  size_t putULong64(const char *key, uint64_t value) { return put(key, PT_U64, &value, 8); }
  size_t putFloat(const char *key, float value) { return put(key, PT_BLOB, &value, 4); }
  size_t putDouble(const char *key, double value) { return put(key, PT_BLOB, &value, 8); }
  size_t putBool(const char *key, bool value) { return putUChar(key, value ? 1 : 0); }
  size_t putString(const char *key, const char *value) { return put(key, PT_STR, value, strlen(value)); }
  size_t putString(const char *key, String value) { return put(key, PT_STR, value.c_str(), value.length()); }
  size_t putBytes(const char *key, const void *value, size_t length) { return put(key, PT_BLOB, value, length); }

  int8_t getChar(const char *key, int8_t value = 0) {
    get(key, PT_I8, &value, 1);
    return value;
  }
  uint8_t getUChar(const char *key, uint8_t value = 0) {
    get(key, PT_U8, &value, 1);
    return value;
  }
  int16_t getShort(const char *key, int16_t value = 0) {
    get(key, PT_I16, &value, 2);
    return value;
  }
  uint16_t getUShort(const char *key, uint16_t value = 0) {
    get(key, PT_U16, &value, 2);
    return value;
  }
  int32_t getInt(const char *key, int32_t value = 0) {
    get(key, PT_I32, &value, 4);
    return value;
  }
  uint32_t getUInt(const char *key, uint32_t value = 0) {
    get(key, PT_U32, &value, 4);
    return value;
  }
  int32_t getLong(const char *key, int32_t value = 0) { return getInt(key, value); }
  uint32_t getULong(const char *key, uint32_t value = 0) { return getUInt(key, value); }
  int64_t getLong64(const char *key, int64_t value = 0) {
    get(key, PT_I64, &value, 8);
    return value;
  }
  uint64_t getULong64(const char *key, uint64_t value = 0) {
    get(key, PT_U64, &value, 8);
    return value;
  }
  float getFloat(const char *key, float value = NAN) {
    get(key, PT_BLOB, &value, 4);
    return value;
  }
  double getDouble(const char *key, double value = NAN) {
    get(key, PT_BLOB, &value, 8);
    return value;
  }
  bool getBool(const char *key, bool value = false) { return getUChar(key, value ? 1 : 0) == 1; }
  // With the 0 at its end; 0 if there is not enough room.
  size_t getString(const char *key, char *value, size_t most) {
    int length = get(key, PT_STR, nullptr, 0);
    if (length < 0 || value == nullptr || length + 1 > most) return 0;
    get(key, PT_STR, value, length);
    value[length] = 0;
    return length + 1;
  }
  String getString(const char *key, String value = String()) {
    int length = get(key, PT_STR, nullptr, 0);
    if (length < 0) return value;
    char *text = new char[length + 1];
    getString(key, text, length + 1);
    String result = text;
    delete[] text;
    return result;
  }
  size_t getBytesLength(const char *key) {
    int length = get(key, PT_BLOB, nullptr, 0);
    return length < 0 ? 0 : length;
  }
  size_t getBytes(const char *key, void *value, size_t most) {
    size_t length = getBytesLength(key);
    if (length == 0 || value == nullptr || length > most) return 0;
    return get(key, PT_BLOB, value, length);
  }

private:
  bool isOpen() {
    if (!open_) __remark("begin() of Preferences is missing before this.");
    return open_;
  }
  bool mayWrite() { return isOpen() && !readOnly_; }
  size_t put(const char *key, int type, const void *from, size_t count) { return mayWrite() && __flashPut(name_.c_str(), key, type, from, count) ? count : 0; }
  int get(const char *key, int type, void *to, size_t count) { return isOpen() ? __flashGet(name_.c_str(), key, type, to, count) : -1; }
  String name_;
  bool open_ = false, readOnly_ = false;
};
