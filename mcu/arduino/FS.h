// SPDX-License-Identifier: GPL-3.0-or-later
// Files and folders. The card itself finds them, see SdCard in devices/src/storage.cpp.
#include <Print.h>
#include <SPI.h>
#include <__text.h>

#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"

enum SeekMode { SeekSet = 0, SeekCur = 1, SeekEnd = 2 };

// How the program talks to the card.
class __Card {
public:
  enum What { Stat, Read, Write, Create, Remove, MakeFolder, Rename, Next, Info };
  enum Result { Done, Missing, Full, Exists, WrongKind, BadName, NotEmpty, NoCard };

  bool begin(int cs, SPIClass *spi, uint32_t clock) {
    cs_ = cs;
    spi_ = spi;
    clock_ = clock;
    spi_->begin();
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    ready_ = command(0, 0, 0x95) == 1 && command(8, 0x1AA, 0x87) <= 1;
    for (int i = 0; ready_ && i < 100; i++) {
      command(55, 0, 0xFF);
      if (command(41, 0x40000000, 0xFF) == 0) return true;
      delay(10);
    }
    return ready_ = false;
  }
  void end() { ready_ = false; }
  bool isReady() {
    if (!ready_) __remark("The SD card is not ready: SD.begin() is missing before this, or it was not successful.");
    return ready_;
  }

  // Sends what to do with a file, and puts the answer into `to`. count() says how long it was.
  Result ask(What what, const char *name, uint32_t number = 0, const uint8_t *data = nullptr, size_t size = 0, uint8_t *to = nullptr, size_t most = 0) {
    count_ = 0;
    if (!isReady()) return NoCard;
    size_t length = strlen(name);
    if (length > 255) return BadName;
    uint8_t head[270];
    uint32_t all = 1 + length + 4 + size;
    head[0] = 0x80 | what;
    head[1] = all >> 16;
    head[2] = all >> 8;
    head[3] = all;
    head[4] = length;
    memcpy(head + 5, name, length);
    for (int i = 0; i < 4; i++) head[5 + length + i] = number >> (24 - 8 * i);
    select();
    spi_->writeBytes(head, 9 + length);
    if (size > 0) spi_->writeBytes(data, size);
    uint8_t back[5]; // the answer begins one byte later
    spi_->transferBytes(nullptr, back, 5);
    if (back[1] == 0xFE) {
      count_ = back[3] << 8 | back[4];
      if (count_ > most) count_ = most;
      if (count_ > 0) spi_->transferBytes(nullptr, to, count_);
    }
    release();
    Result result = back[1] == 0xFE ? (Result)back[2] : NoCard;
    if (result == Full) __remark("The SD card is full, so this was not written.");
    if (result == BadName && name[0] != '/') __remark((String("The name \"") + name + "\" needs a / at its front: \"/" + name + "\".").c_str());
    if (result == NoCard) __remark("The SD card does not answer any more. After it was without supply it needs SD.begin() again.");
    return result;
  }
  size_t count() { return count_; }
  static uint32_t number(const uint8_t *at) { return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | at[2] << 8 | at[3]; }

private:
  void select() {
    spi_->beginTransaction(SPISettings(clock_, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
  }
  void release() {
    digitalWrite(cs_, HIGH);
    spi_->endTransaction();
  }
  int command(uint8_t which, uint32_t value, uint8_t check) {
    uint8_t out[6];
    uint8_t in[8];
    out[0] = 0x40 | which;
    for (int i = 0; i < 4; i++) out[1 + i] = value >> (24 - 8 * i);
    out[5] = check;
    select();
    spi_->writeBytes(out, 6);
    spi_->transferBytes(nullptr, in, 8);
    release();
    for (int i = 0; i < 8; i++)
      if (!(in[i] & 0x80)) return in[i];
    return 0xFF;
  }
  SPIClass *spi_ = nullptr;
  int cs_ = -1;
  uint32_t clock_ = 4000000;
  size_t count_ = 0;
  bool ready_ = false;
};

class File : public Print {
public:
  using Print::write;
  File() { }
  File(__Card *card, const String &name, const char *mode, uint32_t size) : card_(card), name_(name), size_(size) {
    reads_ = mode[0] == 'r' || strchr(mode, '+') != nullptr;
    writes_ = mode[0] != 'r' || strchr(mode, '+') != nullptr;
    appends_ = mode[0] == 'a';
    if (appends_) at_ = size_;
  }
  File(__Card *card, const String &name) : card_(card), name_(name), isFolder_(true) { }

  operator bool() const { return card_ != nullptr; }
  void close() { card_ = nullptr; }
  void flush() { } // all is on the card already
  const char *path() const { return name_.c_str(); }
  const char *name() const { return name_.c_str() + (name_.length() > 1 ? name_.lastIndexOf('/') + 1 : 0); }
  bool isDirectory() const { return isFolder_; }
  size_t size() const { return size_; }
  size_t position() const { return at_; }
  uint32_t getLastWrite() { return 0; }
  bool setBufferSize(size_t size) { return true; }

  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t *from, size_t count) override {
    if (!card_ || !writes_) return 0;
    if (appends_) at_ = 0xFFFFFFFF;
    size_t done = 0;
    while (done < count) {
      size_t part = min(count - done, 4096);
      uint8_t size[4];
      if (card_->ask(__Card::Write, name_.c_str(), at_, from + done, part, size, 4) != __Card::Done) break;
      size_ = __Card::number(size);
      at_ = appends_ ? size_ : at_ + part;
      done += part;
    }
    if (appends_) at_ = size_;
    have_ = 0;
    return done;
  }

  int available() { return card_ && at_ < size_ ? size_ - at_ : 0; }
  int peek() { return fill() ? buffer_[at_ - from_] : -1; }
  int read() { return fill() ? buffer_[at_++ - from_] : -1; }
  size_t read(uint8_t *to, size_t count) {
    if (!card_ || !reads_) return 0;
    size_t done = 0;
    while (done < count && at_ < size_) {
      size_t part = min(count - done, 4096);
      size_t got = load(to + done, part);
      if (got == 0) break;
      at_ += got;
      done += got;
    }
    return done;
  }
  size_t readBytes(char *to, size_t count) { return read((uint8_t *)to, count); }
  size_t readBytes(uint8_t *to, size_t count) { return read(to, count); }
  bool seek(uint32_t place, SeekMode mode = SeekSet) {
    uint32_t to = mode == SeekSet ? place : mode == SeekCur ? at_ + place : size_ + place;
    if (!card_ || to > size_) return false;
    at_ = to;
    return true;
  }
  String readString() {
    String text;
    while (fill()) text += (char)read();
    return text;
  }
  String readStringUntil(char end) {
    String text;
    while (fill()) {
      char next = read();
      if (next == end) break;
      text += next;
    }
    return text;
  }
  size_t readBytesUntil(char end, char *to, size_t count) {
    size_t done = 0;
    while (done < count && fill()) {
      char next = read();
      if (next == end) break;
      to[done++] = next;
    }
    return done;
  }
  long parseInt() { return numberText(false).toInt(); }
  float parseFloat() { return numberText(true).toFloat(); }

  File openNextFile(const char *mode = FILE_READ) {
    if (!card_ || !isFolder_) return File();
    uint8_t back[261];
    if (card_->ask(__Card::Next, name_.c_str(), next_, nullptr, 0, back, 260) != __Card::Done) return File();
    next_++;
    back[card_->count()] = 0;
    String full = (const char *)back + 5;
    return back[0] ? File(card_, full) : File(card_, full, mode, __Card::number(back + 1));
  }
  void rewindDirectory() { next_ = 0; }

private:
  size_t load(uint8_t *to, size_t count) {
    uint8_t wanted[2];
    wanted[0] = count >> 8;
    wanted[1] = count;
    card_->ask(__Card::Read, name_.c_str(), at_, wanted, 2, to, count);
    return card_->count();
  }
  // The next byte is in the buffer after this, if there is one.
  bool fill() {
    if (!card_ || !reads_ || at_ >= size_) return false;
    if (have_ > 0 && at_ >= from_ && at_ < from_ + have_) return true;
    from_ = at_;
    have_ = load(buffer_, sizeof(buffer_));
    return have_ > 0;
  }
  String numberText(bool point) {
    String text;
    while (fill()) {
      char next = peek();
      bool fits = isDigit(next) || (next == '-' && text.length() == 0) || (point && next == '.' && text.length() > 0);
      if (fits) text += next;
      else if (text.length() > 0 && text != "-") break;
      else text = "";
      at_++;
    }
    return text;
  }
  __Card *card_ = nullptr;
  String name_;
  uint32_t at_ = 0, size_ = 0, from_ = 0, have_ = 0, next_ = 0;
  bool reads_ = false, writes_ = false, appends_ = false, isFolder_ = false;
  uint8_t buffer_[64];
};

class FS {
public:
  File open(const char *name, const char *mode = FILE_READ, bool create = false) {
    uint8_t back[5];
    __Card::Result result = card_.ask(__Card::Stat, name, 0, nullptr, 0, back, 5);
    if (result == __Card::Done && back[0]) return File(&card_, name);
    bool isNew = result == __Card::Missing && mode[0] != 'r';
    if (name[0] != '/') isNew = true; // to say why it is not possible
    if (isNew && create) makeFolders(name);
    if (isNew || (result == __Card::Done && mode[0] == 'w')) {
      result = card_.ask(__Card::Create, name);
      if (result == __Card::Missing) __remark((String("The folder of \"") + name + "\" does not exist. Make it before with mkdir().").c_str());
      return result == __Card::Done ? File(&card_, name, mode, 0) : File();
    }
    return result == __Card::Done ? File(&card_, name, mode, __Card::number(back + 1)) : File();
  }
  File open(const String &name, const char *mode = FILE_READ, bool create = false) { return open(name.c_str(), mode, create); }
  bool exists(const char *name) {
    uint8_t back[5];
    return card_.ask(__Card::Stat, name, 0, nullptr, 0, back, 5) == __Card::Done;
  }
  bool exists(const String &name) { return exists(name.c_str()); }
  bool remove(const char *name) { return card_.ask(__Card::Remove, name) == __Card::Done; }
  bool remove(const String &name) { return remove(name.c_str()); }
  bool rmdir(const char *name) { return card_.ask(__Card::Remove, name, 1) == __Card::Done; }
  bool rmdir(const String &name) { return rmdir(name.c_str()); }
  bool mkdir(const char *name) {
    __Card::Result result = card_.ask(__Card::MakeFolder, name);
    return result == __Card::Done || result == __Card::Exists;
  }
  bool mkdir(const String &name) { return mkdir(name.c_str()); }
  bool rename(const char *from, const char *to) { return card_.ask(__Card::Rename, from, 0, (const uint8_t *)to, strlen(to)) == __Card::Done; }
  bool rename(const String &from, const String &to) { return rename(from.c_str(), to.c_str()); }

protected:
  void makeFolders(const String &name) {
    for (int at = name.indexOf('/', 1); at > 0; at = name.indexOf('/', at + 1)) mkdir(name.substring(0, at));
  }
  __Card card_;
};
