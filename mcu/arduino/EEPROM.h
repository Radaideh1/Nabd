// SPDX-License-Identifier: GPL-3.0-or-later
// An ESP32 has no EEPROM. As in its own library, the places are in the memory of the
// program, and commit() writes them into the flash memory.

class EEPROMClass {
public:
  bool begin(size_t size) {
    if (size == 0 || size > 4000) return false;
    end_();
    data_ = new uint8_t[size];
    size_ = size;
    memset(data_, 0xFF, size);
    int saved = __flashOpen("eeprom", true) ? __flashGet("eeprom", "eeprom", 9, nullptr, 0) : -1;
    if (saved > 0) __flashGet("eeprom", "eeprom", 9, data_, min((size_t)saved, size));
    return true;
  }
  void end() {
    commit();
    end_();
  }
  bool commit() {
    if (!isOpen()) return false;
    if (!changed_) return true;
    if (!__flashOpen("eeprom", false) || !__flashPut("eeprom", "eeprom", 9, data_, size_)) return false;
    changed_ = false;
    return true;
  }
  uint16_t length() { return size_; }
  uint8_t *getDataPtr() {
    changed_ = true;
    return data_;
  }

  uint8_t read(int address) { return has(address, 1) ? data_[address] : 0; }
  void write(int address, uint8_t value) {
    if (!has(address, 1) || data_[address] == value) return;
    data_[address] = value;
    changed_ = true;
  }
  void update(int address, uint8_t value) { write(address, value); }
  uint8_t operator[](int address) { return read(address); }

  template <class T> T &get(int address, T &value) {
    if (has(address, sizeof(T))) memcpy(&value, data_ + address, sizeof(T));
    return value;
  }
  template <class T> const T &put(int address, const T &value) {
    if (has(address, sizeof(T))) {
      memcpy(data_ + address, &value, sizeof(T));
      changed_ = true;
    }
    return value;
  }

  int8_t readChar(int address) { return (int8_t)read(address); }
  uint8_t readUChar(int address) { return read(address); }
  uint8_t readByte(int address) { return read(address); }
  bool readBool(int address) { return read(address) != 0; }
  int16_t readShort(int address) {
    int16_t value = 0;
    return get(address, value);
  }
  uint16_t readUShort(int address) {
    uint16_t value = 0;
    return get(address, value);
  }
  int32_t readInt(int address) {
    int32_t value = 0;
    return get(address, value);
  }
  uint32_t readUInt(int address) {
    uint32_t value = 0;
    return get(address, value);
  }
  int32_t readLong(int address) { return readInt(address); }
  uint32_t readULong(int address) { return readUInt(address); }
  float readFloat(int address) {
    float value = 0;
    return get(address, value);
  }
  double readDouble(int address) {
    double value = 0;
    return get(address, value);
  }
  String readString(int address) {
    String text;
    for (int i = address; i < (int)size_ && data_[i] != 0; i++) text += (char)data_[i];
    return text;
  }

  size_t writeChar(int address, int8_t value) { return set(address, value); }
  size_t writeUChar(int address, uint8_t value) { return set(address, value); }
  size_t writeByte(int address, uint8_t value) { return set(address, value); }
  size_t writeBool(int address, bool value) { return set(address, value); }
  size_t writeShort(int address, int16_t value) { return set(address, value); }
  size_t writeUShort(int address, uint16_t value) { return set(address, value); }
  size_t writeInt(int address, int32_t value) { return set(address, value); }
  size_t writeUInt(int address, uint32_t value) { return set(address, value); }
  size_t writeLong(int address, int32_t value) { return set(address, value); }
  size_t writeULong(int address, uint32_t value) { return set(address, value); }
  size_t writeFloat(int address, float value) { return set(address, value); }
  size_t writeDouble(int address, double value) { return set(address, value); }
  size_t writeString(int address, const char *text) {
    size_t count = strlen(text) + 1;
    if (!has(address, count)) return 0;
    memcpy(data_ + address, text, count);
    changed_ = true;
    return count - 1;
  }
  size_t writeString(int address, String text) { return writeString(address, text.c_str()); }

private:
  template <class T> size_t set(int address, T value) {
    if (!has(address, sizeof(T))) return 0;
    put(address, value);
    return sizeof(T);
  }
  bool isOpen() {
    if (size_ == 0) __remark("EEPROM.begin(size) is missing in setup(). An ESP32 needs it before it can read or write.");
    return size_ > 0;
  }
  bool has(int address, size_t count) {
    if (!isOpen()) return false;
    if (address >= 0 && address + count <= size_) return true;
    __remark(__format("EEPROM has no place %d. EEPROM.begin(%u) gives the places 0 to %u.", address < 0 || address >= (int)size_ ? address : (int)size_, (unsigned int)size_, (unsigned int)size_ - 1));
    return false;
  }
  void end_() {
    if (size_ > 0) delete[] data_;
    size_ = 0;
    changed_ = false;
  }
  uint8_t *data_ = nullptr;
  size_t size_ = 0;
  bool changed_ = false;
};

EEPROMClass EEPROM;
