// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcu/machine.h"

#include "code.h"
#include "format.h"
#include "library.h"
#include "uart.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <span>
#include <utility>

namespace mcu {
namespace {

// About what an ESP32 with 240 MHz needs. The time of real programs depends on
// the compiler, so nothing should rely on it to be exact.
constexpr Nanoseconds kInstruction = 20;
constexpr Nanoseconds kLoop = 1000; // between two calls of loop()
constexpr Nanoseconds kNever = std::numeric_limits<Nanoseconds>::max();
constexpr Nanoseconds kMicrosecond = 1000, kMillisecond = 1'000'000, kSecond = 1'000'000'000;

constexpr std::size_t kCells = 4096, kTaskCells = 1024; // of the stack of values
constexpr std::uint32_t kLeastStack = 512; // bytes of a task
constexpr Nanoseconds kShare = 2000; // so long one core goes on until the other one does
constexpr Nanoseconds kWatchdog = 5 * INT64_C(1'000'000'000);
constexpr std::size_t kTasks = 64, kAlarms = 64;
constexpr std::uint32_t kFrameExtra = 16; // bytes that each call needs
constexpr std::size_t kSerialBuffer = 128, kSerialInput = 4096;
constexpr std::uint32_t kHeapBytes = 280'000; // for new, malloc() and texts
constexpr std::uint32_t kBlockExtra = 8;  // bytes that each piece of it needs
constexpr std::size_t kTextMemory = 200 * 1024;
constexpr int kAdcBits = 12;
constexpr double kLedcClock = 80e6;
constexpr std::size_t kTalkBytes = 256; // of a message, to show it
constexpr std::size_t kTalks = 1000; // that nobody asked for yet

struct Fault {
  std::string text = {};
};

bool inRange(int c, char from, char to) { return c >= from && c <= to; }
bool isLetter(int c) { return inRange(c, 'a', 'z') || inRange(c, 'A', 'Z'); }
bool isDigit(int c) { return inRange(c, '0', '9'); }
bool isSpace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
int upper(int c) { return inRange(c, 'a', 'z') ? c - 32 : c; }
int lower(int c) { return inRange(c, 'A', 'Z') ? c + 32 : c; }

std::int64_t fit(std::int64_t v, Form form) {
  switch (form) {
  case Form::Bool: return v != 0;
  case Form::I8: return static_cast<std::int8_t>(v);
  case Form::Char:
  case Form::U8: return static_cast<std::uint8_t>(v);
  case Form::I16: return static_cast<std::int16_t>(v);
  case Form::U16: return static_cast<std::uint16_t>(v);
  case Form::I32: return static_cast<std::int32_t>(v);
  case Form::U32:
  case Form::Address:
  case Form::Text: return static_cast<std::uint32_t>(v);
  default: return v;
  }
}

// Too large numbers become the largest one, as the processor does it.
std::int64_t toWhole(double v, Form form) {
  if (std::isnan(v)) return 0;
  switch (form) {
  case Form::I64: return v >= 9223372036854775807.0 ? INT64_MAX : v <= -9223372036854775808.0 ? INT64_MIN : static_cast<std::int64_t>(v);
  case Form::U64: return static_cast<std::int64_t>(v >= 18446744073709551615.0 ? UINT64_MAX : v <= 0 ? 0 : static_cast<std::uint64_t>(v));
  case Form::U32: return static_cast<std::int64_t>(std::clamp(v, 0.0, 4294967295.0));
  default: return fit(static_cast<std::int64_t>(std::clamp(v, -2147483648.0, 2147483647.0)), form);
  }
}

std::int64_t wrap(std::uint64_t v) { return static_cast<std::int64_t>(v); }
std::uint64_t bits(std::int64_t v) { return static_cast<std::uint64_t>(v); }

// What the program waits for.
struct Wait {
  enum class Kind : std::uint8_t { None, Time, Pulse, Port, ReadString, ReadUntil, ReadWhole, ReadReal, Take, Put, Notice, Wake } kind = Kind::None;
  Nanoseconds until = 0;
  int pin = 0, phase = 0; // the number of a port, or of a pulse: before it, until it starts, until it ends
  bool level = false;
  Nanoseconds start = 0;
  char end = 0;
  // Of tasks: how to take or put (`phase`), at which queue, and where the value is.
  std::uint32_t queue = 0, place = 0;
  bool isBusy = false; // the processor does nothing else during it
  bool keepsCore() const { return isBusy || (kind >= Kind::Pulse && kind <= Kind::ReadReal && kind != Kind::Port); }
};
// A function that is called beside the program.
struct Call {
  std::uint32_t function = 0; // see code.h
  std::int64_t value = 0;
  bool hasValue = false;
  bool operator==(const Call &) const = default;
};

} // namespace

struct Machine::State {
  State(std::shared_ptr<const Program> p, const Board &b) : program(std::move(p)), board(b) {
    int most = 0;
    for (const Gpio &g : board.pins) most = std::max(most, g.number);
    pins.resize(static_cast<std::size_t>(most) + 1);
    for (const Gpio &g : board.pins) pins[static_cast<std::size_t>(g.number)].gpio = &g;
    begin();
  }

  struct Frame {
    std::uint32_t back; // instruction
    std::uint32_t base; // address
    bool interrupt;
    bool isTask = false; // the function that a task began with
  };
  struct Pin {
    const Gpio *gpio = nullptr;
    PinState state;
    bool latch = false; // what digitalWrite() said last
    bool level = false; // from outside
    bool floating = false;
    bool isPulsed = false; // belongs to analogWrite(), ledc or tone()
    int channel = -1;   // of ledc
    Nanoseconds toneEnds = kNever; // or the next edge for a servo
    Nanoseconds servoPeriod = 0, servoWidth = 0, servoStart = 0; // no servo if 0
    Call handler = {}; // of its interrupt
    int edge = 0;
  };
  struct Timer {
    double frequency = 0;
    int bits = 0;
  };

  std::shared_ptr<const Program> program = {};
  const Board &board;

  Nanoseconds time = 0, boot = 0;
  std::vector<std::uint8_t> memory = {};
  std::uint32_t stackStart = 0; // address
  std::vector<Cell> cells = std::vector<Cell>(kCells);
  std::size_t top = 0;
  std::vector<Frame> frames = {};
  std::uint32_t ip = 0, base = 0, frameEnd = 0, stackEnd = 0;
  std::uint32_t current = 0; // the instruction that is executed

  // What new and malloc() gave, by the address. It lies behind the stack.
  struct Block {
    std::uint32_t size;
    bool isManaged; // cleared away once nothing points to it: closures and what a vector holds
    bool isUsed = false;
  };
  std::map<std::uint32_t, Block> blocks = {};
  std::map<std::uint32_t, std::uint32_t> gaps = {}; // between them: address and size
  std::set<std::uint32_t> givenBack = {};
  std::uint32_t heapStart = 0, heapBytes = 0, managedBytes = 0, managedLimit = 0;

  std::vector<std::string> texts = {};
  std::vector<std::uint32_t> freeTexts = {};
  std::size_t textBytes = 0, textLimit = 0;

  std::vector<Pin> pins = {};
  bool changed = false; // a pin, not yet told
  Color color;
  Nanoseconds toneEnds = kNever; // the first one
  std::array<Timer, 8> timers{};
  std::array<std::int64_t, 16> duties{};
  // --- Sleep ---
  int power = 0; // 0: awake, 1: light sleep, 2: deep sleep
  std::int64_t wakeAfter = 0; // microseconds; 0: no timer
  int wakeGpio = -1, wakeCause = 0;
  bool wakeLevel = false;
  std::vector<std::uint8_t> retained; // RTC_DATA_ATTR over a deep sleep

  bool byPin = false; // ledcWrite() takes a pin, since version 3 of the ESP32 package
  int writeBits = 8, readBits = kAdcBits;
  double writeFrequency = 1000;

  Wait wait, interrupted;
  bool inInterrupt = false, interruptsOn = true;
  std::vector<Call> pending = {}; // functions of interrupts

  // --- Tasks of FreeRTOS. The first one runs setup() and loop(). ---
  struct Task {
    std::uint32_t handle = 0; // the address of its stack
    std::string name = {};
    std::int64_t priority = 1, level = 1; // level: with that of a task that waits for it
    int core = -1, on = 0;                // -1: any; on: where it is now
    bool isSuspended = false, isRunning = false, isWarned = false;
    std::uint64_t turn = 0, went = 0; // the smallest one comes next
    Nanoseconds waited = 0;           // when it did so last
    std::uint32_t notice = 0;
    bool isNoticed = false;
    // Of the one that runs now, these are in the machine itself.
    std::vector<Cell> cells = {};
    std::size_t top = 0;
    std::vector<Frame> frames = {};
    std::uint32_t ip = 0, base = 0, frameEnd = 0, stackEnd = 0, current = 0;
    Wait wait = {};
  };
  std::vector<std::unique_ptr<Task>> tasks = {};
  Task *task = nullptr; // the one that runs
  std::uint64_t turns = 0;
  Nanoseconds lastTick = 0;
  int shared = 1; // cores that work now
  bool reschedule = false; // another task could go on now
  int critical = 0;

  // Also semaphores, whose items have no bytes. The items are in the memory of the program.
  struct Queue {
    enum class Kind : std::uint8_t { Values, Semaphore, Mutex, Recursive } kind = Kind::Values;
    std::uint32_t capacity = 0, itemSize = 0, first = 0, count = 0;
    Task *holder = nullptr; // of a mutex
    int depth = 0;
  };
  std::map<std::uint32_t, Queue> queues = {}; // by the address

  struct Alarm {
    Call call = {};
    Nanoseconds next = kNever, period = 0; // 0: only once
    bool isUsed = false;
  };
  std::vector<Alarm> alarms = {};
  Nanoseconds alarmNext = kNever;
  int asking = -1;
  enum class Question : std::uint8_t { Level, Millivolts, Touch } question = Question::Level;
  std::array<std::pair<int, int>, 2> buses; // SDA and SCL, or -1 before Wire.begin()
  std::optional<Transfer> transfer = {};
  std::uint32_t transferTo = 0; // where its answer goes
  int transferPort = 0;
  std::int64_t transferClock = 0;
  std::string lightsNote = {}; // if there are none
  std::vector<Talk> talks = {}; // of these and of the ports

  // Serial1, Serial2 and those of SoftwareSerial. Number 0 is Serial itself, which
  // goes over the USB.
  struct Port {
    Uart uart;
    int rx = -1, tx = -1;
  };
  std::array<Port, 7> ports;
  Nanoseconds portNext = kNever; // the first moment at which one of them does something
  unsigned opened = 0;
  struct SpiPins {
    int sck = -1, miso = -1, mosi = -1;
  };
  std::array<SpiPins, 2> spis;

  bool serialOn = false;
  double byteTime = 0;
  Nanoseconds serialFree = 0, serialTimeout = kSecond;
  std::string output = {}, input = {};
  std::uint64_t randomState = 1;

  Flash flash = {}; // stays in begin()

  std::optional<Message> error = {};
  std::vector<Message> notes = {};
  std::set<std::string> noted;

  // --- Start ---

  Radio *radio = nullptr;

  void begin() {
    boot = time;
    if (radio) radio->number(time, Radio::What::Reset, 0, 0);
    memory.clear();
    memory.reserve(program->memory.size() + kStackBytes + kHeapBytes); // so that it never moves
    memory.assign(program->memory.begin(), program->memory.end());
    stackStart = kFirstAddress + static_cast<std::uint32_t>(memory.size());
    memory.resize(memory.size() + kStackBytes);
    heapStart = kFirstAddress + static_cast<std::uint32_t>(memory.size());
    blocks.clear(), givenBack.clear();
    gaps = {{heapStart, kHeapBytes}};
    heapBytes = managedBytes = 0, managedLimit = 32 * 1024;
    tasks.clear(), queues.clear(), alarms.clear();
    alarmNext = kNever, critical = 0, shared = 1, turns = 0, lastTick = 0;
    tasks.push_back(std::make_unique<Task>());
    task = tasks[0].get();
    task->handle = stackStart, task->name = "loopTask", task->core = task->on = board.cores - 1, task->waited = time;
    if (cells.size() != kCells) cells.assign(kCells, {});
    stackEnd = stackStart + kStackBytes;
    top = 0;
    frames.clear();
    ip = program->procedures[0].start;
    base = stackStart;
    frameEnd = base + program->procedures[0].frame;
    texts.clear(), freeTexts.clear();
    textBytes = 0, textLimit = 32 * 1024;
    timers = {}, duties = {}, color = {};
    byPin = false;
    writeBits = 8, readBits = kAdcBits, writeFrequency = 1000;
    wait = {}, inInterrupt = false, interruptsOn = true;
    pending.clear();
    asking = -1;
    buses.fill({-1, -1});
    transfer.reset();
    for (Port &p : ports) p = {};
    portNext = kNever;
    spis = {};
    serialOn = false, serialFree = time, serialTimeout = kSecond;
    randomState = 1;
    pinsOff();
  }

  void pinsOff() {
    for (Pin &p : pins) {
      const bool level = p.level, floating = p.floating;
      const Gpio *gpio = p.gpio;
      if (p.state != PinState{}) changed = true;
      p = {};
      p.gpio = gpio, p.level = level, p.floating = floating;
    }
    toneEnds = kNever;
  }

  // Of the program, also if it happens in a library, whose lines are 0.
  int line() const {
    int line = program->lines[current];
    for (std::size_t i = frames.size(); line == 0 && i-- > 0;)
      if (frames[i].back > 0) line = program->lines[frames[i].back - 1];
    return line;
  }
  Message message(std::string text) const {
    const int at = line();
    return {at % kFileStep, std::move(text), at >= kFileStep ? program->files[static_cast<std::size_t>(at / kFileStep) - 1] : std::string()};
  }
  void note(std::string text) {
    if (notes.size() < 20 && noted.insert(text).second) notes.push_back(message(std::move(text)));
  }

  // --- Flash memory ---

  bool isFlashName(const std::string &name) {
    if (name.size() > Flash::kLongestName) note("The name \"" + name + "\" is too long. Preferences take up to 15 letters.");
    return !name.empty() && name.size() <= Flash::kLongestName;
  }
  bool fitsInFlash(std::size_t entries, std::size_t instead = 0) {
    const bool fits = flash.used() + entries <= Flash::kEntries + instead;
    if (!fits) note("The flash memory for Preferences and EEPROM is full. Remove something with remove() or clear(), or use an SD card.");
    return fits;
  }
  const Flash::Value *flashValue(const std::string &space, const std::string &key) const {
    const auto found = flash.spaces.find(space);
    if (found == flash.spaces.end()) return nullptr;
    const auto value = found->second.find(key);
    return value == found->second.end() ? nullptr : &value->second;
  }

  // --- Memory ---

  [[noreturn]] static void badAddress(std::uint32_t a) {
    if (a < kFirstAddress) throw Fault{"This pointer points to nothing."};
    throw Fault{"This place is outside of the memory. Is an index too large, or was a pointer moved too far?"};
  }
  const std::uint8_t *at(std::uint32_t a, std::size_t bytes) const {
    if (a < kFirstAddress || a - kFirstAddress > memory.size() || memory.size() - (a - kFirstAddress) < bytes) badAddress(a);
    return memory.data() + (a - kFirstAddress);
  }
  std::uint8_t *toWrite(std::uint32_t a, std::size_t bytes) {
    const std::uint8_t *place = at(a, bytes);
    if (bytes > 0 && ((a + bytes > program->firstText && a < stackStart) || a < kFirstAddress + 8)) throw Fault{"A text in quotes cannot be changed. Copy it into an array, for example: char text[] = \"abc\";"};
    return const_cast<std::uint8_t *>(place);
  }

  template <typename T> static T get(const std::uint8_t *p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
  }
  static Cell read(const std::uint8_t *p, Form form) {
    Cell c;
    switch (form) {
    case Form::Bool:
    case Form::Char:
    case Form::U8: c.whole = *p; break;
    case Form::I8: c.whole = static_cast<std::int8_t>(*p); break;
    case Form::I16: c.whole = get<std::int16_t>(p); break;
    case Form::U16: c.whole = get<std::uint16_t>(p); break;
    case Form::I32: c.whole = get<std::int32_t>(p); break;
    case Form::Text: c.whole = std::max(get<std::uint32_t>(p), kFirstAddress); break; // 0 is the empty one
    case Form::U32:
    case Form::Address: c.whole = get<std::uint32_t>(p); break;
    case Form::F32: c.real = static_cast<double>(get<float>(p)); break;
    default: c.whole = get<std::int64_t>(p);
    }
    return c;
  }
  static void write(std::uint8_t *p, Form form, Cell c) {
    if (form == Form::F32) {
      const float f = static_cast<float>(c.real);
      std::memcpy(p, &f, sizeof f);
    } else {
      std::memcpy(p, &c.whole, sizeOf(form)); // the lowest byte is first
    }
  }

  static bool isText(std::uint32_t a) { return (a & kTextBit) != 0; }
  std::string_view content(std::uint32_t a) const {
    const std::uint32_t number = (a & ~kTextBit) >> kTextShift, offset = a & kMaxText;
    if (number >= texts.size() || offset > texts[number].size()) badAddress(a);
    return std::string_view(texts[number]).substr(offset);
  }
  // To read only, also from a String.
  const std::uint8_t *bytesAt(std::uint32_t a, std::size_t bytes) const {
    if (!isText(a)) return at(a, bytes);
    const std::string_view text = content(a);
    if (bytes > text.size() + 1) badAddress(a);
    return reinterpret_cast<const std::uint8_t *>(text.data());
  }
  Cell load(std::uint32_t a, Form form) const {
    if (!isText(a)) return read(at(a, sizeOf(form)), form);
    const std::string_view text = content(a);
    std::array<std::uint8_t, 8> bytes{};
    for (std::size_t i = 0; i < sizeOf(form) && i < text.size(); ++i) bytes[i] = static_cast<std::uint8_t>(text[i]);
    return read(bytes.data(), form);
  }
  void store(std::uint32_t a, Form form, Cell c) {
    if (isText(a)) throw Fault{"The characters of a String cannot be changed through a pointer. Use setCharAt()."};
    write(toWrite(a, sizeOf(form)), form, c);
  }
  static std::uint32_t moved(std::uint32_t a, std::int64_t by) {
    const std::int64_t to = static_cast<std::int64_t>(a) + by;
    if (isText(a) ? (to >> kTextShift) != (static_cast<std::int64_t>(a) >> kTextShift) : to < 0 || to >= static_cast<std::int64_t>(kTextBit)) throw Fault{"This place is outside of the memory. Is an index too large, or was a pointer moved too far?"};
    return static_cast<std::uint32_t>(to);
  }

  // --- Texts ---

  std::string textAt(std::uint32_t a) const {
    if (a == 0) return {};
    if (isText(a)) return std::string(content(a));
    const std::uint8_t *start = at(a, 1);
    const std::size_t most = memory.size() - static_cast<std::size_t>(start - memory.data());
    const void *end = std::memchr(start, 0, most);
    if (!end) badAddress(kFirstAddress);
    return {reinterpret_cast<const char *>(start), static_cast<std::size_t>(static_cast<const std::uint8_t *>(end) - start)};
  }

  std::uint32_t newText(std::string text) {
    if (text.empty()) return kFirstAddress;
    if (text.size() > kMaxText) throw Fault{"A String can have at most 4095 characters in the simulator."};
    if (textBytes > textLimit) collect();
    std::uint32_t number = 0;
    if (freeTexts.empty()) {
      number = static_cast<std::uint32_t>(texts.size());
      texts.emplace_back();
    } else {
      number = freeTexts.back();
      freeTexts.pop_back();
    }
    textBytes += text.size() + 16;
    texts[number] = std::move(text);
    return kTextBit | number << kTextShift;
  }

  // --- Memory while the program runs ---

  // 0 if there is no room. The new memory is 0 everywhere.
  std::uint32_t allocate(std::uint64_t bytes, bool isManaged) {
    const std::uint64_t room = (std::max<std::uint64_t>(bytes, 1) + 7) / 8 * 8 + kBlockExtra;
    if (isManaged && managedBytes > managedLimit) collect();
    const auto fits = [&] { return heapBytes + textBytes + room <= kHeapBytes; };
    const auto find = [&] { return std::find_if(gaps.begin(), gaps.end(), [&](const auto &gap) { return gap.second >= room; }); };
    auto gap = fits() ? find() : gaps.end();
    if (gap == gaps.end()) {
      collect();
      gap = fits() ? find() : gaps.end();
    }
    if (gap == gaps.end()) return 0;
    const auto size = static_cast<std::uint32_t>(room);
    const std::uint32_t start = gap->first, rest = gap->second - size;
    gaps.erase(gap);
    if (rest > 0) gaps.emplace(start + size, rest);
    const std::size_t end = start - kFirstAddress + size;
    if (memory.size() < end) memory.resize(end);
    std::memset(memory.data() + (start - kFirstAddress), 0, size);
    heapBytes += size;
    if (isManaged) managedBytes += size;
    blocks.insert_or_assign(start, Block{size, isManaged});
    if (!givenBack.empty()) givenBack.erase(givenBack.lower_bound(start), givenBack.lower_bound(start + size));
    return start;
  }
  void release(std::map<std::uint32_t, Block>::iterator block) {
    std::uint32_t start = block->first, size = block->second.size;
    heapBytes -= size;
    if (block->second.isManaged) managedBytes -= size;
    blocks.erase(block);
    if (const auto next = gaps.find(start + size); next != gaps.end()) size += next->second, gaps.erase(next);
    if (auto before = gaps.lower_bound(start); before != gaps.begin() && (--before, before->first + before->second == start)) before->second += size;
    else gaps.emplace(start, size);
  }
  void giveBack(std::uint32_t a) {
    if (a == 0) return;
    const auto block = blocks.find(a);
    if (block == blocks.end() || block->second.isManaged) throw Fault{givenBack.contains(a) ? "This memory was given back already." : "This was not made with new or malloc(), so it cannot be given back."};
    release(block);
    givenBack.insert(a);
  }

  // Finds the texts and the blocks that are still in use: everything that looks like
  // the address of one counts.
  void collect() {
    std::vector<bool> used(texts.size());
    std::vector<std::pair<std::uint32_t, std::uint32_t>> found; // blocks to look through
    const std::uint32_t heapEnd = heapStart + kHeapBytes;
    const auto look = [&](std::uint32_t a) {
      if (isText(a)) {
        if (const std::uint32_t number = (a & ~kTextBit) >> kTextShift; number < used.size()) used[number] = true;
      } else if (a >= heapStart && a <= heapEnd) {
        auto block = blocks.upper_bound(a);
        if (block == blocks.begin()) return;
        --block;
        if (a - block->first > block->second.size || std::exchange(block->second.isUsed, true)) return;
        found.emplace_back(block->first, block->second.size);
      }
    };
    const auto scan = [&](std::size_t from, std::size_t to) {
      for (std::size_t i = from; i + 4 <= to; i += 4) look(get<std::uint32_t>(memory.data() + i));
    };
    scan(0, program->firstText - kFirstAddress);
    // The stacks of the other tasks are blocks, which all count.
    scan(stackStart - kFirstAddress, (task == tasks[0].get() ? frameEnd : tasks[0]->frameEnd) - kFirstAddress);
    const auto lookAt = [&](const std::vector<Cell> &values, std::size_t count) {
      for (std::size_t i = 0; i < count; ++i)
        if (values[i].whole > 0 && values[i].whole <= UINT32_MAX) look(static_cast<std::uint32_t>(values[i].whole));
    };
    lookAt(cells, top);
    for (const auto &t : tasks)
      if (t.get() != task) lookAt(t->cells, t->top);
    const auto lookFor = [&](const Call &call) {
      look(call.function);
      if (call.hasValue && call.value > 0 && call.value <= UINT32_MAX) look(static_cast<std::uint32_t>(call.value));
    };
    for (const Pin &p : pins) lookFor(p.handler);
    for (const Call &call : pending) lookFor(call);
    for (const Alarm &alarm : alarms) lookFor(alarm.call);
    for (auto &[start, block] : blocks)
      if (!block.isManaged && !std::exchange(block.isUsed, true)) found.emplace_back(start, block.size);
    while (!found.empty()) {
      const auto [start, size] = found.back();
      found.pop_back();
      scan(start - kFirstAddress, start - kFirstAddress + size);
    }
    for (auto it = blocks.begin(); it != blocks.end();) {
      const auto block = it++;
      if (!std::exchange(block->second.isUsed, false)) release(block);
    }
    managedLimit = std::max<std::uint32_t>(32 * 1024, 2 * managedBytes);
    freeTexts.clear();
    textBytes = 0;
    for (std::size_t i = texts.size(); i-- > 0;) {
      if (used[i]) textBytes += texts[i].size() + 16;
      else texts[i] = std::string(), freeTexts.push_back(static_cast<std::uint32_t>(i));
    }
    if (textBytes > kTextMemory) throw Fault{"The memory is full of texts."};
    textLimit = std::max<std::size_t>(32 * 1024, 2 * textBytes);
  }

  // --- Stack ---

  void push(std::int64_t v) { cells[top++].whole = v; }
  void pushReal(double v) { cells[top++].real = v; }

  void enter(std::uint32_t number, bool interrupt) {
    const Procedure &p = program->procedures[number];
    const std::size_t count = p.parameters.size();
    const std::uint32_t start = frameEnd + kFrameExtra;
    if (top + p.depth + 4 > cells.size() || start + p.frame > stackEnd) {
      if (task != tasks[0].get()) throw Fault{"The stack of the task " + task->name + " is full. Give it more bytes in xTaskCreate(), or smaller arrays."};
      throw Fault{"The memory for calls is full. Does a function call itself without an end, or does it have a very large array?"};
    }
    top -= count;
    for (std::size_t i = 0; i < count; ++i) {
      const Procedure::Parameter &parameter = p.parameters[i];
      std::uint8_t *to = memory.data() + (start + parameter.offset - kFirstAddress);
      const Cell c = cells[top + i];
      if (parameter.form == Form::None) std::memmove(to, at(static_cast<std::uint32_t>(c.whole), parameter.bytes), parameter.bytes);
      else write(to, parameter.form, c);
    }
    frames.push_back({ip, base, interrupt});
    base = start;
    frameEnd = start + p.frame;
    ip = p.start;
  }
  // One that is a value: the number of a function, or the address of a closure. Its
  // `count` values are on the stack above `place`, which belongs to the function itself.
  void enterValue(std::size_t place, std::size_t count, bool interrupt) {
    const auto value = static_cast<std::uint32_t>(cells[place].whole);
    if (value == 0) throw Fault{"This function is not set. Give the variable a function before it is called."};
    std::uint32_t number = value;
    if (value >= kFirstAddress) {
      number = isText(value) ? 0 : get<std::uint32_t>(at(value, kClosureHead));
      cells[place].whole = value + kClosureHead;
      ++count;
    } else {
      std::copy(cells.begin() + static_cast<std::ptrdiff_t>(place) + 1, cells.begin() + static_cast<std::ptrdiff_t>(top), cells.begin() + static_cast<std::ptrdiff_t>(place));
      --top;
    }
    if (number == 0 || number >= program->procedures.size() || program->procedures[number].parameters.size() != count) throw Fault{"This is not a function. Did something else change the variable?"};
    enter(number, interrupt);
  }
  // The class of the object says which function it is.
  std::uint32_t virtualOf(const Instruction &i) const {
    const Cell &object = cells[top - 1 - static_cast<std::size_t>(i.value % 256)];
    const auto a = static_cast<std::uint32_t>(object.whole);
    if (isText(a)) badAddress(kFirstAddress);
    const auto id = get<std::uint32_t>(at(a + static_cast<std::uint32_t>(i.value / 256), 4));
    if (id == 0 || id >= program->classes.size() || i.count >= program->classes[id].size()) throw Fault{"There is no object here with this function. Was it made with new, and does it still exist?"};
    const std::uint32_t number = program->classes[id][i.count];
    if (number == 0) throw Fault{"This function is = 0 in the class that calls it."};
    return number;
  }
  void leave() { // of a function
    const Frame frame = frames.back();
    if (frame.isTask) throw Fault{"The function of the task " + task->name + " came to its end. It needs a loop without an end, or vTaskDelete(NULL) as its last line."};
    frames.pop_back();
    frameEnd = base - kFrameExtra;
    base = frame.base;
    ip = frame.back;
    if (frame.interrupt) wait = std::exchange(interrupted, {}), inInterrupt = false;
  }

  // --- Pins ---

  void change(Pin &p, const PinState &state) {
    if (p.state == state) return;
    p.state = state;
    changed = true;
  }
  static std::string name(std::int64_t number) { return "GPIO " + std::to_string(number); }
  Pin *find(std::int64_t number) {
    if (number >= 0 && number < static_cast<std::int64_t>(pins.size()) && pins[static_cast<std::size_t>(number)].gpio) return &pins[static_cast<std::size_t>(number)];
    if (number == board.colorNumber) note("LED_BUILTIN is an RGB LED on this board. It works with digitalWrite() and rgbLedWrite() only.");
    else if (number >= board.flash.first && number <= board.flash.last) note(name(number) + " cannot be used: it belongs to the flash memory of the board.");
    else note("The board has no " + name(number) + ".");
    return nullptr;
  }
  Pin *findOutput(std::int64_t number) {
    Pin *p = find(number);
    if (p && !p->gpio->output) return note(name(number) + " can only be an input. Use another pin."), nullptr;
    return p;
  }
  void drive(Pin &p, bool high) { change(p, {PinState::Mode::Output, high ? board.volts : 0.0, 0, 0}); }
  // Colours for LEDs, over this pin.
  void sendLights(std::int64_t number, std::vector<std::uint8_t> bytes) {
    lightsNote.clear();
    Pin *p = findOutput(number);
    if (!p) return;
    endPulses(*p);
    drive(*p, false);
    Transfer next;
    next.isLights = true;
    next.mosi = transferPort = static_cast<int>(number);
    next.out = std::move(bytes);
    transfer = std::move(next);
  }
  void endPulses(Pin &p) {
    p.isPulsed = false;
    p.channel = -1;
    p.servoPeriod = 0;
    if (std::exchange(p.toneEnds, kNever) != kNever) findTone();
  }
  void findTone() {
    toneEnds = kNever;
    for (const Pin &p : pins) toneEnds = std::min(toneEnds, p.toneEnds);
  }
  void pulse(Pin &p, double frequency, double duty) {
    p.isPulsed = true;
    if (duty <= 0 || frequency <= 0) drive(p, false);
    else if (duty >= 1) drive(p, true);
    else change(p, {PinState::Mode::Pulses, board.volts, frequency, duty});
  }

  // Pulses for a servo. A new length counts from the next pulse on.
  bool servo(std::int64_t number, std::int64_t microseconds, std::int64_t hertz) {
    Pin *p = findOutput(number);
    if (!p) return false;
    if (microseconds < 0) return endPulses(*p), drive(*p, false), true;
    p->servoWidth = microseconds * kMicrosecond;
    const bool runs = p->servoPeriod > 0;
    const Nanoseconds period = kSecond / std::clamp<std::int64_t>(hertz, 10, 300);
    if (!runs) endPulses(*p);
    p->servoPeriod = period;
    if (runs) return true;
    p->isPulsed = true;
    drive(*p, false);
    p->toneEnds = time + period; // so that write() after attach() counts from the start
    findTone();
    return true;
  }
  void servoEdge(Pin &p) {
    const bool rises = p.state.volts <= 0;
    if (rises) p.servoStart = p.toneEnds;
    drive(p, rises);
    p.toneEnds = p.servoStart + (rises ? p.servoWidth : p.servoPeriod);
    findTone();
  }

  void pinMode(std::int64_t number, std::int64_t mode) {
    if (number == board.colorNumber) return; // it needs none
    const bool isOutput = mode == 3 || mode == 2;
    Pin *p = isOutput ? findOutput(number) : find(number);
    if (!p) return;
    endPulses(*p);
    for (int i = 1; i < static_cast<int>(ports.size()); ++i)
      if (Port &port = ports[static_cast<std::size_t>(i)]; port.uart.isOpen() && (number == port.rx || number == port.tx)) {
        note("pinMode(" + std::to_string(number) + ") takes this pin away from " + portName(i) + ". Leave it out: begin() sets both pins.");
        (number == port.rx ? port.rx : port.tx) = -1;
      }
    if (isOutput) return drive(*p, p->latch);
    PinState state{PinState::Mode::Input};
    if (mode == 5 || mode == 9) {
      if (p->gpio->pulls) state.mode = mode == 5 ? PinState::Mode::PullUp : PinState::Mode::PullDown;
      else note(name(number) + " has no resistor inside for " + (mode == 5 ? "INPUT_PULLUP" : "INPUT_PULLDOWN") + ". Use one in the circuit.");
    } else if (mode != 1) {
      note("pinMode() knows INPUT, OUTPUT, INPUT_PULLUP and INPUT_PULLDOWN.");
    }
    change(*p, state);
  }

  void digitalWrite(std::int64_t number, bool high) {
    if (number == board.colorNumber) {
      constexpr std::uint8_t kBright = 64; // RGB_BRIGHTNESS
      color = high ? Color{kBright, kBright, kBright} : Color{};
      return;
    }
    Pin *p = findOutput(number);
    if (!p) return;
    p->latch = high;
    if (p->isPulsed) note(name(number) + " is used by " + (std::any_of(ports.begin(), ports.end(), [&](const Port &port) { return port.tx == number; }) ? "a serial port" : "analogWrite(), ledc or tone()") + ". Call pinMode(" + std::to_string(number) + ", OUTPUT) before digitalWrite().");
    else if (p->state.mode != PinState::Mode::Output) note("pinMode(" + std::to_string(number) + ", OUTPUT) is missing, so digitalWrite() does nothing at this pin.");
    else drive(*p, high);
  }

  bool digitalRead(std::int64_t number) {
    Pin *p = find(number);
    if (!p) return false;
    if (p->state.mode == PinState::Mode::Off) {
      note("pinMode(" + std::to_string(number) + ", INPUT) is missing for digitalRead().");
      change(*p, {PinState::Mode::Input});
    }
    if (p->state.mode == PinState::Mode::Output) return p->state.volts > board.volts / 2;
    if (p->floating) {
      if (p->state.mode == PinState::Mode::PullUp || p->state.mode == PinState::Mode::PullDown) return p->state.mode == PinState::Mode::PullUp;
      note("Nothing decides the level of " + name(number) + ", so a real one would change at random. Use INPUT_PULLUP or a resistor.");
    }
    return p->level;
  }

  Timer &timerOf(int channel) { return timers[static_cast<std::size_t>(channel / 8 * 4 + channel / 2 % 4)]; }
  double dutyOf(int channel) {
    const Timer &t = timerOf(channel);
    if (t.bits <= 0) return 0;
    const double full = std::pow(2.0, t.bits), v = static_cast<double>(duties[static_cast<std::size_t>(channel)]);
    return v >= full - 1 && t.bits > 1 ? 1 : std::min(1.0, v / full);
  }
  void showChannels() {
    for (Pin &p : pins)
      if (p.channel >= 0) pulse(p, timerOf(p.channel).frequency, dutyOf(p.channel));
  }
  bool setTimer(int channel, double frequency, std::int64_t resolution) {
    if (resolution < 1 || resolution > 20 || frequency <= 0 || frequency * std::pow(2.0, static_cast<double>(resolution)) > kLedcClock) {
      note("This frequency is not possible with this resolution. The frequency times 2 to the power of the bits must stay below 80 MHz.");
      return false;
    }
    timerOf(channel) = {frequency, static_cast<int>(resolution)};
    return true;
  }
  bool isChannel(std::int64_t channel) {
    if (channel >= 0 && channel < board.channels) return true;
    note("ledc has the channels 0 to " + std::to_string(board.channels - 1) + " on this board.");
    return false;
  }
  // The channel that belongs to the first value of ledcWrite().
  int channelOf(std::int64_t number) {
    if (!byPin) return isChannel(number) ? static_cast<int>(number) : -1;
    const Pin *p = find(number);
    if (p && p->channel < 0) note("ledcAttach() is missing for " + name(number) + ".");
    return p ? p->channel : -1;
  }
  int freeChannel(std::int64_t number) {
    std::array<bool, 16> used{};
    for (const Pin &p : pins)
      if (p.channel >= 0) used[static_cast<std::size_t>(p.channel)] = true;
    // One with a timer of its own first.
    for (std::size_t i = 0; i < static_cast<std::size_t>(board.channels); i += 2)
      if (!used[i] && !used[i + 1]) return static_cast<int>(i);
    note("There are no more channels for " + name(number) + ".");
    return -1;
  }

  void analogWrite(std::int64_t number, std::int64_t value) {
    Pin *p = findOutput(number);
    if (!p) return;
    const double full = std::pow(2.0, writeBits);
    if (value < 0 || static_cast<double>(value) >= full) note("analogWrite() takes values from 0 to " + std::to_string(static_cast<int>(full) - 1) + ".");
    endPulses(*p);
    const double v = static_cast<double>(value);
    pulse(*p, writeFrequency, v >= full - 1 ? 1 : std::max(0.0, v / full));
  }

  // --- Serial ---

  void send(const std::string &text) {
    if (!serialOn) return note("Serial.begin(115200) is missing in setup(), so nothing is sent.");
    output += text;
    serialFree = std::max(serialFree, time) + static_cast<Nanoseconds>(byteTime * static_cast<double>(text.size()));
    if (const Nanoseconds full = static_cast<Nanoseconds>(byteTime * static_cast<double>(kSerialBuffer)); serialFree > time + full) sleep(serialFree - full - time, false);
  }

  // Finishes a Serial.read...() if everything is there, or if the time is over.
  bool finishRead(bool late) {
    using Kind = Wait::Kind;
    std::size_t start = 0, end = 0;
    if (wait.kind == Kind::ReadString) {
      if (!late) return false;
      const std::string text = std::exchange(input, {});
      wait = {};
      push(newText(text.substr(0, text.find('\0'))));
      return true;
    }
    if (wait.kind == Kind::ReadUntil) {
      end = input.find(wait.end);
      if (end == std::string::npos && !late) return false;
      const std::string text = input.substr(0, end);
      input.erase(0, end == std::string::npos ? end : end + 1);
      wait = {};
      push(newText(text));
      return true;
    }
    const bool real = wait.kind == Kind::ReadReal;
    while (start < input.size() && !isDigit(input[start]) && !(input[start] == '-' && start + 1 < input.size() && isDigit(input[start + 1]))) ++start;
    end = start + (start < input.size() && input[start] == '-' ? 1 : 0);
    bool point = false;
    while (end < input.size() && (isDigit(input[end]) || (real && !point && input[end] == '.'))) point = point || input[end] == '.', ++end;
    if ((start == input.size() || end == input.size()) && !late) return false;
    const std::string number = input.substr(start, end - start);
    input.erase(0, end);
    wait = {};
    real ? pushReal(realIn(number)) : push(wholeIn(number));
    return true;
  }

  // --- The other serial ports ---

  static std::string portName(int i) { return i < 3 ? "Serial" + std::to_string(i) : "SoftwareSerial"; }
  Port *findPort(std::int64_t number) { return number > 0 && number < static_cast<std::int64_t>(ports.size()) && ports[static_cast<std::size_t>(number)].uart.isOpen() ? &ports[static_cast<std::size_t>(number)] : nullptr; }
  std::string &inputOf(std::int64_t number) { return number == 0 ? input : ports[static_cast<std::size_t>(std::clamp<std::int64_t>(number, 1, static_cast<std::int64_t>(ports.size()) - 1))].uart.input; }

  bool openPort(std::int64_t number, std::int64_t baud, std::int64_t form, std::int64_t rx, std::int64_t tx) {
    const int i = static_cast<int>(number);
    if (number < 1 || number >= static_cast<std::int64_t>(ports.size())) return note("There are no more serial ports."), false;
    if (number < 3 && number >= board.ports) return note("This board has no " + portName(i) + ". Use Serial1 with any two pins."), false;
    if (baud <= 0) return note(portName(i) + ".begin() needs a speed, for example 9600."), false;
    if (number < 3 && rx < 0) rx = board.constant(number == 1 ? "RX1" : "RX2");
    if (number < 3 && tx < 0) tx = board.constant(number == 1 ? "TX1" : "TX2");
    Pin *const in = rx >= 0 ? find(rx) : nullptr, *const out = tx >= 0 ? findOutput(tx) : nullptr;
    if ((rx >= 0 && !in) || (tx >= 0 && !out)) return false;
    if (in && in == out) return note(portName(i) + " needs two different pins for RX and TX."), false;
    Port &port = ports[static_cast<std::size_t>(i)];
    closePort(port);
    if (in) endPulses(*in), change(*in, {in->gpio->pulls ? PinState::Mode::PullUp : PinState::Mode::Input});
    if (out) endPulses(*out), out->isPulsed = true, drive(*out, true);
    port.rx = static_cast<int>(rx), port.tx = static_cast<int>(tx);
    port.uart.open(static_cast<double>(baud), static_cast<std::uint32_t>(form), !in || in->level);
    ++opened;
    return true;
  }
  void closePort(Port &port) {
    if (!port.uart.isOpen()) return;
    const std::size_t size = port.uart.most;
    for (const int number : {port.rx, port.tx})
      if (Pin *p = number >= 0 ? find(number) : nullptr) endPulses(*p), change(*p, {});
    port = {};
    port.uart.most = size;
    findPortNext();
  }
  void findPortNext() {
    portNext = kNever;
    for (const Port &port : ports) portNext = std::min(portNext, port.uart.next());
  }
  // Does what one of them has to do now.
  void proceedPorts() {
    for (std::size_t i = 1; i < ports.size(); ++i) {
      Port &port = ports[i];
      if (port.uart.next() > time) continue;
      port.uart.proceed();
      if (port.tx >= 0) drive(pins[static_cast<std::size_t>(port.tx)], port.uart.high());
      tellPort(static_cast<int>(i));
    }
    findPortNext();
  }
  // Tells what happened at a port.
  void tellPort(int i) {
    Uart &uart = ports[static_cast<std::size_t>(i)].uart;
    using Event = Uart::Event::Kind;
    for (const Uart::Event &e : std::exchange(uart.events, {})) {
      if (e.kind != Event::Short) {
        Talk talk{Talk::Bus::Uart, i, e.start, e.end};
        (e.kind == Event::Sends ? talk.out : talk.in).push_back(e.byte);
        talk.good = e.kind == Event::Sends || e.kind == Event::Got;
        add(std::move(talk));
      }
      if (e.kind == Event::GotWrong || e.kind == Event::Short) note(portName(i) + " receives something that does not fit " + std::to_string(std::llround(uart.baud())) + " baud. Both sides need the same speed.");
      if (e.kind == Event::Lost) note(portName(i) + " has room for " + std::to_string(uart.most) + " bytes that the program did not read yet. More came, and they are lost. Read them more often.");
    }
  }
  void add(Talk talk) {
    for (std::size_t i = talks.size(), last = i > 4 ? i - 4 : 0; i-- > last;) // both directions can go on at once
      if (join(talks[i], talk)) return;
    if (talks.size() >= kTalks) talks.erase(talks.begin(), talks.begin() + kTalks / 4);
    talks.push_back(std::move(talk));
  }

  // --- Time ---

  void sleep(Nanoseconds duration, bool isBusy = true) {
    wait = {};
    wait.kind = Wait::Kind::Time;
    wait.until = time + duration;
    wait.isBusy = isBusy;
  }
  Nanoseconds nextEvent() const { return std::min({toneEnds, portNext, alarmNext}); }

  // --- Tasks ---

  void exchange(Task &t) {
    std::swap(t.cells, cells), std::swap(t.top, top), std::swap(t.frames, frames);
    std::swap(t.ip, ip), std::swap(t.base, base), std::swap(t.frameEnd, frameEnd), std::swap(t.stackEnd, stackEnd), std::swap(t.current, current);
    std::swap(t.wait, wait);
  }
  void switchTo(Task &t) {
    if (&t == task) return;
    exchange(*task);
    exchange(t);
    task = &t;
  }
  const Wait &waitOf(const Task &t) const { return &t == task ? wait : t.wait; }

  Task &findTask(std::uint32_t handle) {
    if (handle == 0) return *task;
    const auto it = std::find_if(tasks.begin(), tasks.end(), [&](const auto &t) { return t->handle == handle; });
    if (it == tasks.end()) throw Fault{"There is no such task. Was it created, and is it still there?"};
    return **it;
  }
  Queue &findQueue(std::uint32_t handle) {
    const auto it = queues.find(handle);
    if (it == queues.end()) throw Fault{"This queue or semaphore was not created. Call xQueueCreate() or xSemaphoreCreateMutex() before it is used."};
    return it->second;
  }

  bool createTask(std::uint32_t function, std::string name, std::int64_t bytes, std::int64_t value, std::int64_t priority, std::uint32_t handleAt, std::int64_t core) {
    if (tasks.size() >= kTasks) throw Fault{"These are too many tasks. Is one created again and again?"};
    if (core >= 0 && core < 2 && core >= board.cores) note("This board has only one core, number 0. The task " + name + " runs there.");
    const std::uint32_t stack = allocate(std::max<std::uint64_t>(bits(bytes), kLeastStack), false);
    if (stack == 0) return note("There is no memory for the task " + name + "."), false;
    if (handleAt != 0) store(handleAt, Form::Address, Cell{stack});
    tasks.push_back(std::make_unique<Task>());
    Task &made = *tasks.back(), &old = *task;
    made.handle = stack, made.name = std::move(name), made.priority = made.level = std::clamp<std::int64_t>(priority, 0, 24);
    made.core = core >= 0 && core < 2 ? static_cast<int>(std::min<std::int64_t>(core, board.cores - 1)) : board.cores == 1 ? 0 : -1;
    made.waited = time, made.turn = ++turns;
    made.cells.resize(kTaskCells);
    made.base = made.frameEnd = stack, made.stackEnd = stack + blocks.at(stack).size, made.current = current;
    switchTo(made);
    push(function), push(value);
    enterValue(0, 1, false);
    frames.back().isTask = true;
    switchTo(old);
    reschedule = true;
    return true;
  }
  void endTask(Task &t) {
    reschedule = true;
    for (auto &[address, queue] : queues)
      if (queue.holder == &t) queue.holder = nullptr;
    if (&t == tasks[0].get()) return void(t.isSuspended = true);
    if (&t == task) switchTo(*tasks[0]);
    if (const auto block = blocks.find(t.handle); block != blocks.end()) release(block);
    tasks.erase(std::find_if(tasks.begin(), tasks.end(), [&](const auto &one) { return one.get() == &t; }));
  }

  // Waits so many ticks at most, or not at all.
  void block(Wait next, std::int64_t ticks) {
    next.until = ticks == UINT32_MAX ? kNever : tickAfter(ticks);
    const bool isNow = ticks == 0 || isOver(next, *task);
    if (!isNow && inInterrupt) note("The function of an interrupt cannot wait. Use the functions that end with FromISR there.");
    wait = next;
    if (isNow || inInterrupt) finishWait();
  }
  Nanoseconds tickAfter(std::int64_t ticks) const { return boot + ((time - boot) / kMillisecond + ticks) * kMillisecond; }

  bool isOver(const Wait &w, const Task &t) {
    using Kind = Wait::Kind;
    if (w.kind == Kind::None) return false;
    if (time >= w.until) return true;
    if (w.kind == Kind::Wake) {
      const Pin *p = w.pin >= 0 ? find(w.pin) : nullptr;
      return p && p->level == w.level;
    }
    if (w.kind == Kind::Port) return !inputOf(w.pin).empty();
    if (w.kind == Kind::Notice) return w.phase == 0 ? t.isNoticed : t.notice != 0;
    if (w.kind != Kind::Take && w.kind != Kind::Put) return false;
    const auto it = queues.find(w.queue);
    return it == queues.end() || (w.kind == Kind::Take ? it->second.count > 0 : it->second.count < it->second.capacity);
  }
  // Of the task that runs: gives the result.
  void finishWait() {
    using Kind = Wait::Kind;
    const Wait w = wait;
    if (w.kind == Kind::Wake) wakeCause = time >= w.until ? 4 : 2;
    if (w.kind == Kind::Pulse) return endPulse(0);
    if (w.kind >= Kind::ReadString && w.kind <= Kind::ReadReal) return void(finishRead(true));
    wait = {};
    if (w.kind == Kind::Port) push(!inputOf(w.pin).empty());
    if (w.kind == Kind::Take) push(take(w));
    if (w.kind == Kind::Put) push(put(w));
    if (w.kind == Kind::Notice && w.phase == 0) { // xTaskNotifyWait()
      if (w.place != 0) store(w.place, Form::U32, Cell{task->notice});
      const bool was = std::exchange(task->isNoticed, false);
      if (was) task->notice &= ~w.queue;
      push(was);
    } else if (w.kind == Kind::Notice) { // ulTaskNotifyTake()
      push(task->notice);
      task->isNoticed = false;
      if (task->notice != 0) task->notice = w.phase == 2 ? 0 : task->notice - 1;
    }
  }
  bool take(const Wait &w) {
    Queue &q = findQueue(w.queue);
    if (q.count == 0) return false;
    const std::uint32_t item = w.queue + q.first * q.itemSize;
    if (q.itemSize > 0) std::memmove(toWrite(w.place, q.itemSize), at(item, q.itemSize), q.itemSize);
    if (w.phase == 1) return true; // it stays there
    q.first = (q.first + 1) % q.capacity;
    --q.count;
    if (q.kind >= Queue::Kind::Mutex) q.holder = task, q.depth = 1;
    reschedule = true;
    return true;
  }
  bool put(const Wait &w) {
    Queue &q = findQueue(w.queue);
    if (q.kind >= Queue::Kind::Mutex && q.count == 0) {
      if (q.holder != task) return note("Only the task that took a mutex can give it back. Use xSemaphoreCreateBinary() to wake another task."), false;
      if (--q.depth > 0) return true;
      q.holder = nullptr;
    }
    if (w.phase == 2) q.count = std::min(q.count, q.capacity - 1);
    if (q.count == q.capacity) return false;
    if (w.phase == 1) q.first = (q.first + q.capacity - 1) % q.capacity;
    const std::uint32_t item = w.queue + (w.phase == 1 ? q.first : (q.first + q.count) % q.capacity) * q.itemSize;
    if (q.itemSize > 0) std::memmove(toWrite(item, q.itemSize), at(w.place, q.itemSize), q.itemSize);
    ++q.count;
    reschedule = true;
    return true;
  }

  // Finds the task that goes on now, and makes `until` the time at which to look
  // again. False if all of them wait until then.
  bool choose(Nanoseconds &until) {
    using Kind = Wait::Kind;
    if (const Nanoseconds tick = (time - boot) / kMillisecond; tick != lastTick) {
      lastTick = tick;
      for (const auto &t : tasks)
        if (t->isRunning) t->turn = ++turns;
    }
    const auto before = [](const Task &a, const Task &b) { return a.level != b.level ? a.level > b.level : a.turn < b.turn; };
    for (;;) {
      Task *next = nullptr;
      for (const auto &t : tasks)
        if (!t->isSuspended && isOver(waitOf(*t), *t) && (!next || before(*t, *next))) next = t.get();
      if (!next) break;
      switchTo(*next);
      if (!wait.keepsCore()) next->waited = time, next->turn = ++turns;
      finishWait();
    }
    for (const auto &t : tasks) t->level = t->priority, t->isRunning = false;
    for (const auto &t : tasks)
      if (const Wait &w = waitOf(*t); w.kind == Kind::Take && !t->isSuspended)
        if (const auto q = queues.find(w.queue); q != queues.end() && q->second.holder) q->second.holder->level = std::max(q->second.holder->level, t->level);

    std::array<bool, 2> isTaken{};
    const auto isReady = [&](const Task &t) { return !t.isSuspended && (waitOf(t).kind == Kind::None || waitOf(t).keepsCore()); };
    Task *pick = nullptr;
    shared = 0;
    for (int core = 0; core < board.cores; ++core) {
      Task *best = nullptr;
      for (const auto &t : tasks)
        if (!t->isRunning && isReady(*t) && (t->core < 0 || !isTaken[static_cast<std::size_t>(t->core)]) && (!best || before(*t, *best))) best = t.get();
      if (!best) break;
      best->isRunning = true;
      if (best->core >= 0) isTaken[static_cast<std::size_t>(best->on = best->core)] = true;
      if (waitOf(*best).kind != Kind::None) continue;
      ++shared;
      if (!pick || best->went < pick->went) pick = best;
    }
    for (const auto &t : tasks) {
      if (t->isRunning && t->core < 0) t->on = isTaken[0] ? 1 : 0, isTaken[static_cast<std::size_t>(t->on)] = true;
      if (!t->isRunning && isReady(*t)) until = std::min(until, tickAfter(1));
      if (!t->isSuspended && waitOf(*t).kind != Kind::None) until = std::min(until, waitOf(*t).until);
    }
    if (!pick) return false;
    if (shared == 2) until = std::min(until, time + kShare);
    pick->went = ++turns;
    switchTo(*pick);
    if (pick->on == 0 && pick != tasks[0].get() && !pick->isWarned && time - pick->waited > kWatchdog) {
      pick->isWarned = true;
      note("The task " + pick->name + " never waits, so a real board reports an error after 5 seconds (task watchdog). Put vTaskDelay(1) into its loop.");
    }
    return true;
  }

  // --- Alarms: what timers are made of ---

  void findAlarmNext() {
    alarmNext = kNever;
    for (const Alarm &alarm : alarms) alarmNext = std::min(alarmNext, alarm.next);
  }
  void proceedAlarms() {
    for (Alarm &alarm : alarms) {
      if (alarm.next > time) continue;
      callLater(alarm.call);
      alarm.next = alarm.period > 0 ? std::max(alarm.next + alarm.period, time + 1) : kNever;
    }
    findAlarmNext();
  }
  void callLater(const Call &call) {
    if (std::find(pending.begin(), pending.end(), call) == pending.end()) pending.push_back(call);
  }

  void pulseChanged(bool high) {
    if (wait.phase == 0 && high != wait.level) wait.phase = 1;
    else if (wait.phase == 1 && high == wait.level) wait.phase = 2, wait.start = time;
    else if (wait.phase == 2 && high != wait.level) endPulse((time - wait.start) / kMicrosecond);
  }
  void endPulse(Nanoseconds microseconds) {
    wait = {};
    push(microseconds);
  }

  // --- The program ---

  std::uint64_t randomNumber() {
    randomState += 0x9E3779B97F4A7C15u; // splitmix64
    std::uint64_t z = randomState;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
  }

  bool interruptWaits() const { return !pending.empty() && interruptsOn && !inInterrupt; }
  // Not between the end of a function and the copy of the struct that it returned.
  static bool mayInterrupt(Op op) { return op == Op::Jump || op == Op::JumpIfZero || op == Op::JumpIfNot || op == Op::Call || op == Op::CallValue || op == Op::CallVirtual || op == Op::Library || op == Op::Repeat; }

  // Until one of: the time, no instructions left, the program waits, a pin
  // changed, or a question.
  void execute(Nanoseconds until, std::uint64_t &budget);
  void library(const Instruction &i);
  void textFunction(Lib id, Cell *a, int given);

  Stop run(Nanoseconds until, std::uint64_t budget) {
    try {
      for (;;) {
        if (std::exchange(changed, false)) return Stop::Pin;
        if (error) return Stop::Ended;
        if (asking >= 0) return Stop::Voltage;
        if (transfer) return Stop::Bus;
        if (time >= toneEnds) {
          for (Pin &p : pins)
            if (time < p.toneEnds) continue;
            else if (p.servoPeriod > 0) servoEdge(p);
            else endPulses(p), drive(p, false);
          continue;
        }
        if (time >= portNext) {
          proceedPorts();
          continue;
        }
        if (time >= alarmNext) {
          proceedAlarms();
          continue;
        }
        if (interruptWaits() && (wait.kind != Wait::Kind::None || task->isSuspended || mayInterrupt(program->code[ip].op))) {
          const Call handler = pending.front();
          pending.erase(pending.begin());
          interrupted = std::exchange(wait, {});
          inInterrupt = true;
          push(handler.function);
          if (handler.hasValue) push(handler.value);
          enterValue(top - (handler.hasValue ? 2 : 1), handler.hasValue ? 1 : 0, true);
          continue;
        }
        Nanoseconds edge = nextEvent();
        reschedule = false;
        shared = 1;
        if ((tasks.size() > 1 || task->isSuspended) && !inInterrupt && (interruptsOn || wait.kind != Wait::Kind::None)) {
          if (!choose(edge)) {
            if (edge >= until) return time = std::max(time, until), Stop::Time;
            time = edge;
            continue;
          }
        } else if (wait.kind != Wait::Kind::None) {
          if (isOver(wait, *task)) {
            finishWait();
            continue;
          }
          const Nanoseconds next = std::min(wait.until, edge);
          if (next >= until) return time = std::max(time, until), Stop::Time;
          time = next;
          continue;
        }
        if (time >= until) return Stop::Time;
        if (budget == 0) return Stop::Budget;
        if (interruptWaits()) {
          std::uint64_t one = 1;
          execute(kNever, one);
          --budget;
        } else {
          execute(std::min(until, edge), budget);
        }
      }
    } catch (const Fault &fault) {
      error = message(fault.text);
      pinsOff();
      changed = false;
      return Stop::Ended;
    }
  }
};

void Machine::State::execute(Nanoseconds until, std::uint64_t &budget) {
  const Instruction *const code = program->code.data();
  std::uint8_t *const frame = memory.data() - kFirstAddress;
  Cell *s = cells.data() + top; // the next free place
  std::uint32_t at_ = ip;
  std::uint64_t left = budget;
  Nanoseconds now = time;
  const Nanoseconds step = kInstruction / shared; // two cores do twice as much in the same time
  // Everything else sees these through the members.
  const auto save = [&] { top = static_cast<std::size_t>(s - cells.data()), ip = at_, time = now, budget = left; };
  const auto address = [&](const Cell &c) { return static_cast<std::uint32_t>(c.whole); };
  const auto mistake = [&](std::string text) {
    save();
    current = at_ - 1;
    throw Fault{std::move(text)};
  };
  try {
    while (now < until && left > 0) {
      const Instruction &i = code[at_++];
      now += step;
      --left;
      switch (i.op) {
      case Op::Whole: (s++)->whole = i.value; break;
      case Op::Constant: *s++ = program->constants[static_cast<std::size_t>(i.value)]; break;
      case Op::Local: (s++)->whole = base + static_cast<std::uint32_t>(i.value); break;
      case Op::Load: s[-1] = load(address(s[-1]), i.form); break;
      case Op::LoadLocal: *s++ = read(frame + base + i.value, i.form); break;
      case Op::LoadStatic: *s++ = read(frame + i.value, i.form); break;
      case Op::Store: s -= 2, store(address(s[0]), i.form, s[1]); break;
      case Op::StoreKeep: --s, store(address(s[-1]), i.form, s[0]), s[-1] = s[0]; break;
      case Op::StoreLocal: write(frame + base + i.value, i.form, *--s); break;
      case Op::StoreStatic: write(frame + i.value, i.form, *--s); break;
      case Op::Copy: {
        s -= 2;
        const auto bytes = static_cast<std::size_t>(i.value);
        std::memmove(toWrite(address(s[0]), bytes), at(address(s[1]), bytes), bytes);
        break;
      }
      case Op::Clear: --s, std::memset(toWrite(address(s[0]), static_cast<std::size_t>(i.value)), 0, static_cast<std::size_t>(i.value)); break;
      case Op::Duplicate: s[0] = s[-1], ++s; break;
      case Op::Drop: --s; break;
      case Op::Swap: std::swap(s[-1], s[-2]); break;
      case Op::Offset: s[-1].whole = wrap(bits(s[-1].whole) + bits(i.value)); break;
      case Op::Element: {
        --s;
        const std::int64_t index = s[0].whole;
        if (index > INT32_MAX || index < INT32_MIN) mistake("The index " + std::to_string(index) + " is far too large.");
        s[-1].whole = moved(address(s[-1]), index * i.value);
        break;
      }
      case Op::Bound:
        if (bits(s[-1].whole) >= bits(i.value))
          mistake("The index " + std::to_string(s[-1].whole) + " is outside of the array. It has " + std::to_string(i.value) + (i.value == 1 ? " place: 0." : " places: 0 to " + std::to_string(i.value - 1) + "."));
        break;
      case Op::Add: --s, s[-1].whole = wrap(bits(s[-1].whole) + bits(s[0].whole)); break;
      case Op::Subtract: --s, s[-1].whole = wrap(bits(s[-1].whole) - bits(s[0].whole)); break;
      case Op::Multiply: --s, s[-1].whole = wrap(bits(s[-1].whole) * bits(s[0].whole)); break;
      case Op::Divide:
      case Op::Modulo:
        --s;
        if (s[0].whole == 0) mistake("This divides by zero.");
        if (s[0].whole == -1) s[-1].whole = i.op == Op::Divide ? wrap(0 - bits(s[-1].whole)) : 0;
        else s[-1].whole = i.op == Op::Divide ? s[-1].whole / s[0].whole : s[-1].whole % s[0].whole;
        break;
      case Op::DivideU:
      case Op::ModuloU:
        --s;
        if (s[0].whole == 0) mistake("This divides by zero.");
        s[-1].whole = wrap(i.op == Op::DivideU ? bits(s[-1].whole) / bits(s[0].whole) : bits(s[-1].whole) % bits(s[0].whole));
        break;
      case Op::And: --s, s[-1].whole &= s[0].whole; break;
      case Op::Or: --s, s[-1].whole |= s[0].whole; break;
      case Op::Xor: --s, s[-1].whole ^= s[0].whole; break;
      case Op::Left: --s, s[-1].whole = bits(s[0].whole) > 63 ? 0 : wrap(bits(s[-1].whole) << s[0].whole); break;
      case Op::Right: --s, s[-1].whole >>= std::min<std::uint64_t>(bits(s[0].whole), 63); break;
      case Op::RightU: --s, s[-1].whole = bits(s[0].whole) > 63 ? 0 : wrap(bits(s[-1].whole) >> s[0].whole); break;
      case Op::Negate: s[-1].whole = wrap(0 - bits(s[-1].whole)); break;
      case Op::Invert: s[-1].whole = ~s[-1].whole; break;
      case Op::Fit: s[-1].whole = fit(s[-1].whole, i.form); break;
      case Op::Equal: --s, s[-1].whole = s[-1].whole == s[0].whole; break;
      case Op::NotEqual: --s, s[-1].whole = s[-1].whole != s[0].whole; break;
      case Op::Less: --s, s[-1].whole = s[-1].whole < s[0].whole; break;
      case Op::LessEqual: --s, s[-1].whole = s[-1].whole <= s[0].whole; break;
      case Op::LessU: --s, s[-1].whole = bits(s[-1].whole) < bits(s[0].whole); break;
      case Op::LessEqualU: --s, s[-1].whole = bits(s[-1].whole) <= bits(s[0].whole); break;
      case Op::Not: s[-1].whole = s[-1].whole == 0; break;
      case Op::AddD: --s, s[-1].real += s[0].real; break;
      case Op::SubtractD: --s, s[-1].real -= s[0].real; break;
      case Op::MultiplyD: --s, s[-1].real *= s[0].real; break;
      case Op::DivideD: --s, s[-1].real /= s[0].real; break;
      case Op::NegateD: s[-1].real = -s[-1].real; break;
      case Op::EqualD: --s, s[-1].whole = s[-1].real == s[0].real; break;
      case Op::NotEqualD: --s, s[-1].whole = s[-1].real != s[0].real; break;
      case Op::LessD: --s, s[-1].whole = s[-1].real < s[0].real; break;
      case Op::LessEqualD: --s, s[-1].whole = s[-1].real <= s[0].real; break;
      case Op::Single: s[-1].real = static_cast<double>(static_cast<float>(s[-1].real)); break;
      case Op::ToReal: s[-1].real = static_cast<double>(s[-1].whole); break;
      case Op::ToRealU: s[-1].real = static_cast<double>(bits(s[-1].whole)); break;
      case Op::ToWhole: s[-1].whole = toWhole(s[-1].real, i.form); break;
      case Op::IsTrueD: s[-1].whole = s[-1].real != 0; break;
      case Op::Jump: at_ = static_cast<std::uint32_t>(i.value); break;
      case Op::JumpIfZero:
        if ((--s)->whole == 0) at_ = static_cast<std::uint32_t>(i.value);
        break;
      case Op::JumpIfNot:
        if ((--s)->whole != 0) at_ = static_cast<std::uint32_t>(i.value);
        break;
      case Op::Call:
        save();
        enter(static_cast<std::uint32_t>(i.value), false);
        s = cells.data() + top, at_ = ip;
        break;
      case Op::CallValue:
        save();
        enterValue(top - 1 - i.count, i.count, false);
        s = cells.data() + top, at_ = ip;
        break;
      case Op::CallVirtual:
        save();
        enter(virtualOf(i), false);
        s = cells.data() + top, at_ = ip;
        break;
      case Op::Return: {
        const bool wasInterrupt = inInterrupt;
        save();
        leave();
        at_ = ip;
        if (wasInterrupt && !inInterrupt) return;
        break;
      }
      case Op::Library: {
        save();
        current = at_ - 1;
        library(i);
        if (changed || asking >= 0 || transfer || wait.kind != Wait::Kind::None || !pending.empty() || reschedule) return;
        s = cells.data() + top, at_ = ip, now = time;
        break;
      }
      case Op::Woke: {
        std::size_t at = 0;
        for (const auto &[from, bytes] : program->kept) {
          if (at + bytes > retained.size()) break;
          std::copy_n(retained.begin() + at, bytes, memory.begin() + (from - kFirstAddress));
          at += bytes;
        }
        break;
      }
      case Op::Repeat:
        if (now + kLoop < until) {
          now += kLoop;
          break;
        }
        save(); // something happens during this time
        sleep(kLoop);
        return;
      }
    }
  } catch (const Fault &) {
    current = at_ > 0 ? at_ - 1 : 0;
    throw;
  }
  save();
}

void Machine::State::library(const Instruction &i) {
  using Kind = Wait::Kind;
  const auto id = static_cast<Lib>(i.value);
  const int given = static_cast<int>(i.form);
  const Nanoseconds cost = timeOf(id);
  // A short one goes on at once, but not past the next change of a pin.
  const bool isShort = cost < kMicrosecond && time + cost < nextEvent();
  if (isShort) time += cost;
  top -= i.count;
  Cell *a = cells.data() + top;
  const auto whole = [&a](int n) { return a[n].whole; };
  const auto real = [&a](int n) { return a[n].real; };
  const auto character = [&a](int n) { return static_cast<int>(a[n].whole); };
  const auto address = [&a](int n) { return static_cast<std::uint32_t>(a[n].whole); };

  switch (id) {
  case Lib::PinMode: pinMode(whole(0), whole(1)); break;
  case Lib::DigitalWrite: digitalWrite(whole(0), whole(1) != 0); break;
  case Lib::DigitalRead: push(digitalRead(whole(0))); break;
  case Lib::AnalogRead:
  case Lib::AnalogReadMilliVolts: {
    const std::int64_t number = whole(0);
    Pin *p = find(number);
    if (p && !p->gpio->analog) note(name(number) + " cannot measure voltages. analogRead() works at GPIO " + board.list(&Gpio::analog) + "."), p = nullptr;
    if (!p) {
      push(0);
      break;
    }
    endPulses(*p);
    if (p->state.mode != PinState::Mode::Input) change(*p, {PinState::Mode::Input});
    asking = static_cast<int>(number);
    question = id == Lib::AnalogReadMilliVolts ? Question::Millivolts : Question::Level;
    return;
  }
  case Lib::AnalogWrite: analogWrite(whole(0), whole(1)); break;
  case Lib::AnalogWriteResolution: writeBits = static_cast<int>(std::clamp<std::int64_t>(whole(given > 1 ? 1 : 0), 1, 16)); break;
  case Lib::AnalogWriteFrequency: writeFrequency = std::clamp(static_cast<double>(whole(given > 1 ? 1 : 0)), 1.0, 40e6); break;
  case Lib::AnalogReadResolution:
    if (whole(0) < 1 || whole(0) > 16) note("analogReadResolution() takes 1 to 16 bits.");
    readBits = static_cast<int>(std::clamp<std::int64_t>(whole(0), 1, 16));
    break;
  case Lib::DacWrite: {
    const std::int64_t number = whole(0);
    Pin *p = find(number);
    if (p && !p->gpio->dac) {
      const std::string pinsWithDac = board.list(&Gpio::dac);
      note(pinsWithDac.empty() ? "This board has no DAC for dacWrite(). Use analogWrite()." : "dacWrite() works only at GPIO " + pinsWithDac + ".");
      p = nullptr;
    }
    if (!p) break;
    if (whole(1) < 0 || whole(1) > 255) note("dacWrite() takes values from 0 to 255.");
    endPulses(*p);
    p->isPulsed = true;
    change(*p, {PinState::Mode::Output, board.volts * static_cast<double>(std::clamp<std::int64_t>(whole(1), 0, 255)) / 255});
    break;
  }
  case Lib::ColorWrite: {
    const auto level = [&](int n) { return static_cast<std::uint8_t>(std::clamp<std::int64_t>(whole(n), 0, 255)); };
    if (board.colorPin >= 0 && (whole(0) == board.colorNumber || whole(0) == board.colorPin)) color = {level(1), level(2), level(3)};
    if (board.colorPin >= 0 && whole(0) == board.colorNumber) break;
    sendLights(whole(0), {level(2), level(1), level(3)}); // green comes first
    if (whole(0) != board.colorPin) lightsNote = (board.colorPin >= 0 ? "There is no RGB LED at GPIO " + std::to_string(whole(0)) + ". That of the board is RGB_BUILTIN." : "This board has no RGB LED for rgbLedWrite().");
    break;
  }
  case Lib::Lights: { // pin, bytes, their number
    const auto count = static_cast<std::size_t>(std::clamp<std::int64_t>(whole(2), 0, 65536));
    if (count == 0) break;
    const std::uint8_t *from = bytesAt(address(1), count);
    std::vector<std::uint8_t> bytes(from, from + count);
    const bool isOwn = board.colorPin >= 0 && (whole(0) == board.colorNumber || whole(0) == board.colorPin);
    if (isOwn && count >= 3) color = {bytes[1], bytes[0], bytes[2]};
    if (isOwn && whole(0) == board.colorNumber) break;
    sendLights(whole(0), std::move(bytes));
    if (!isOwn) lightsNote = "No LEDs are connected to GPIO " + std::to_string(whole(0)) + ". Their DIN belongs there, directly or with a resistor of up to 4.7 k\u03A9.";
    break;
  }
  case Lib::LedcSetup: {
    const bool ok = isChannel(whole(0)) && setTimer(static_cast<int>(whole(0)), static_cast<double>(whole(1)), whole(2));
    const double frequency = ok ? static_cast<double>(whole(1)) : 0;
    if (ok) showChannels();
    pushReal(frequency);
    break;
  }
  case Lib::LedcAttachPin: {
    Pin *p = findOutput(whole(0));
    if (!p || !isChannel(whole(1))) break;
    endPulses(*p);
    p->channel = static_cast<int>(whole(1));
    if (timerOf(p->channel).bits == 0) note("ledcSetup() is missing for channel " + std::to_string(p->channel) + ".");
    showChannels();
    break;
  }
  case Lib::LedcAttach: {
    const std::int64_t number = whole(0), frequency = whole(1), resolution = whole(2);
    Pin *p = findOutput(number);
    byPin = true;
    if (p) endPulses(*p);
    const int channel = p ? freeChannel(number) : -1;
    const bool ok = channel >= 0 && setTimer(channel, static_cast<double>(frequency), resolution);
    if (ok) {
      p->channel = channel;
      duties[static_cast<std::size_t>(channel)] = 0;
      showChannels();
    }
    push(ok);
    break;
  }
  case Lib::LedcWrite:
    if (const int channel = channelOf(whole(0)); channel >= 0) {
      const Timer &t = timerOf(channel);
      if (t.bits > 0 && whole(1) > (INT64_C(1) << t.bits)) note("ledcWrite() takes values from 0 to " + std::to_string((INT64_C(1) << t.bits) - 1) + " with " + std::to_string(t.bits) + " bits.");
      duties[static_cast<std::size_t>(channel)] = whole(1);
      showChannels();
    }
    break;
  case Lib::LedcDetach:
    if (Pin *p = find(whole(0)); p && p->channel >= 0) endPulses(*p), change(*p, {});
    break;
  case Lib::LedcWriteTone: {
    const std::int64_t frequency = whole(1);
    if (const int channel = channelOf(whole(0)); channel >= 0) {
      if (frequency > 0 && setTimer(channel, static_cast<double>(frequency), 10)) duties[static_cast<std::size_t>(channel)] = 512;
      if (frequency == 0) duties[static_cast<std::size_t>(channel)] = 0;
      showChannels();
    }
    pushReal(static_cast<double>(frequency));
    break;
  }
  case Lib::Tone:
    if (Pin *p = findOutput(whole(0))) {
      endPulses(*p);
      pulse(*p, static_cast<double>(whole(1)), whole(1) > 0 ? 0.5 : 0);
      if (whole(2) > 0 && whole(1) > 0) p->toneEnds = time + whole(2) * kMillisecond, findTone();
    }
    break;
  case Lib::NoTone:
    if (Pin *p = findOutput(whole(0)); p && p->isPulsed) endPulses(*p), drive(*p, false);
    break;

  case Lib::Servo: push(servo(whole(0), whole(1), whole(2))); break;

  case Lib::Delay:
    if (inInterrupt) note("delay() must not be used in the function of an interrupt.");
    return sleep(whole(0) * kMillisecond, false);
  case Lib::DelayMicroseconds: return sleep(whole(0) * kMicrosecond);
  case Lib::Yield: break;
  case Lib::Millis: push(static_cast<std::uint32_t>((time - boot) / kMillisecond)); break;
  case Lib::Micros: push(static_cast<std::uint32_t>((time - boot) / kMicrosecond)); break;
  case Lib::PulseIn: {
    const std::int64_t number = whole(0);
    const bool level = whole(1) != 0;
    const std::int64_t timeout = given > 2 ? whole(2) : 1'000'000;
    if (!find(number)) {
      push(0);
      break;
    }
    const bool high = digitalRead(number);
    wait = {Kind::Pulse, time + timeout * kMicrosecond, static_cast<int>(number), high == level ? 0 : 1, level};
    return;
  }
  case Lib::TouchRead: {
    const std::int64_t number = whole(0);
    Pin *p = find(number);
    if (p && std::find(board.touch.begin(), board.touch.end(), number) == board.touch.end()) {
      note(board.touch.empty() ? "This board cannot feel a touch. touchRead() needs an ESP32, ESP32-S2 or ESP32-S3." : name(number) + " cannot feel a touch. touchRead() works at GPIO " + Board::list({board.touch.begin(), board.touch.end()}) + ".");
      p = nullptr;
    }
    if (!p) {
      push(0);
      break;
    }
    endPulses(*p);
    if (p->state.mode != PinState::Mode::Input) change(*p, {PinState::Mode::Input});
    asking = static_cast<int>(number);
    question = Question::Touch;
    return;
  }

  case Lib::TaskCreate: push(createTask(address(0), textAt(address(1)), whole(2), whole(3), whole(4), address(5), whole(6))); break;
  case Lib::TaskChange: {
    Task &t = findTask(address(0));
    reschedule = true;
    if (whole(1) == 0) t.priority = std::clamp<std::int64_t>(whole(2), 0, 24);
    else if (whole(1) == 2) t.isSuspended = false;
    else if (inInterrupt && &t == task) note("The function of an interrupt cannot stop the task that it interrupts.");
    else if (whole(1) == 1) t.isSuspended = true;
    else return endTask(t);
    return;
  }
  case Lib::TaskInfo: {
    const Task &t = findTask(address(0));
    push(whole(1) == 0 ? t.priority : whole(1) == 1 ? t.on : whole(1) == 2 ? static_cast<std::int64_t>(tasks.size()) : t.handle);
    break;
  }
  case Lib::TaskName: push(newText(findTask(address(0)).name)); break;
  case Lib::TaskDelay:
    if (inInterrupt) note("vTaskDelay() must not be used in the function of an interrupt.");
    sleep(whole(0) == 0 ? 0 : tickAfter(whole(0)) - time, false);
    return;
  case Lib::Critical:
    critical = std::max(0, critical + (whole(0) != 0 ? 1 : -1));
    interruptsOn = critical == 0;
    break;
  case Lib::Notify: {
    if (address(0) == 0) throw Fault{"There is no such task. Was it created, and is it still there?"};
    Task &t = findTask(address(0));
    const auto value = address(1);
    const std::int64_t action = whole(2);
    if (action == 4 && t.isNoticed) {
      push(0);
      break;
    }
    if (action == 1) t.notice |= value;
    if (action == 2) ++t.notice;
    if (action >= 3) t.notice = value;
    t.isNoticed = reschedule = true;
    push(1);
    break;
  }
  case Lib::NotifyTake: block({.kind = Kind::Notice, .phase = whole(0) != 0 ? 2 : 1}, whole(1)); break;
  case Lib::NotifyWait:
    if (!task->isNoticed) task->notice &= ~address(0);
    block({.kind = Kind::Notice, .queue = address(1), .place = address(2)}, whole(3));
    break;
  case Lib::QueueCreate: {
    const std::uint64_t bytes = bits(whole(0)) * bits(whole(1));
    if (whole(0) == 0) throw Fault{"A queue needs a length of at least 1."};
    const std::uint32_t made = bytes > kHeapBytes ? 0 : allocate(bytes, false);
    if (made != 0) queues[made] = {static_cast<Queue::Kind>(whole(2) & 3), address(0), address(1), 0, std::min(address(3), address(0))};
    push(made);
    break;
  }
  case Lib::QueueDelete:
    findQueue(address(0));
    queues.erase(address(0));
    giveBack(address(0));
    reschedule = true;
    break;
  case Lib::QueuePut:
    findQueue(address(0));
    if (const Wait w{.kind = Kind::Put, .phase = static_cast<int>(whole(2)), .queue = address(0), .place = address(1)}; w.phase == 2) push(put(w));
    else block(w, whole(3));
    break;
  case Lib::QueueTake: {
    Queue &q = findQueue(address(0));
    if (q.kind >= Queue::Kind::Mutex && q.holder == task && q.count == 0) {
      if (q.kind == Queue::Kind::Recursive) {
        ++q.depth;
        push(1);
        break;
      }
      note("The task " + task->name + " has this mutex already and waits for itself. Is xSemaphoreGive() missing?");
    }
    block({.kind = Kind::Take, .phase = static_cast<int>(whole(2)), .queue = address(0), .place = address(1)}, whole(3));
    break;
  }
  case Lib::QueueInfo: {
    Queue &q = findQueue(address(0));
    push(whole(1) == 0 ? q.count : q.capacity - q.count);
    if (whole(1) == 2) q.count = 0, reschedule = true;
    break;
  }

  case Lib::Alarm: { // number or -1, function, value, nanoseconds, again and again, period if it is another one
    std::int64_t number = whole(0);
    if (number < 0 || number >= static_cast<std::int64_t>(alarms.size())) {
      const auto unused = std::find_if(alarms.begin(), alarms.end(), [](const Alarm &alarm) { return !alarm.isUsed; });
      number = unused - alarms.begin();
      if (alarms.size() >= kAlarms && unused == alarms.end()) throw Fault{"These are too many timers. Is one made again and again?"};
      if (unused == alarms.end()) alarms.emplace_back();
    }
    const Nanoseconds first = std::max<std::int64_t>(whole(3), kMicrosecond), period = whole(5) > 0 ? std::max<std::int64_t>(whole(5), kMicrosecond) : whole(4) != 0 ? first : 0;
    alarms[static_cast<std::size_t>(number)] = {{address(1), whole(2), true}, time + first, period, true};
    findAlarmNext();
    push(number);
    break;
  }
  case Lib::AlarmStop:
  case Lib::AlarmDelete:
    if (whole(0) >= 0 && whole(0) < static_cast<std::int64_t>(alarms.size())) {
      Alarm &alarm = alarms[static_cast<std::size_t>(whole(0))];
      std::erase(pending, alarm.call);
      alarm.next = kNever;
      if (id == Lib::AlarmDelete) alarm = {};
      findAlarmNext();
    }
    break;
  case Lib::Nanoseconds: push(time - boot); break;

  case Lib::AttachInterrupt:
  case Lib::AttachInterruptArg:
    if (Pin *p = find(whole(0))) {
      const bool hasValue = id == Lib::AttachInterruptArg;
      const std::int64_t mode = whole(hasValue ? 3 : 2);
      if (mode == 4 || mode == 5) note("ONLOW and ONHIGH act like FALLING and RISING in the simulator.");
      p->handler = {address(1), hasValue ? whole(2) : 0, hasValue};
      p->edge = mode == 4 ? 2 : mode == 5 ? 1 : static_cast<int>(mode & 3);
      if (p->state.mode == PinState::Mode::Off) change(*p, {PinState::Mode::Input});
    }
    break;
  case Lib::DetachInterrupt:
    if (Pin *p = find(whole(0))) p->handler = {}, p->edge = 0;
    break;
  case Lib::NoInterrupts: interruptsOn = false; break;
  case Lib::Interrupts: interruptsOn = true; break;

  case Lib::Random: {
    const std::int64_t from = whole(0), to = whole(1);
    push(from >= to ? from : from + static_cast<std::int64_t>(randomNumber() % static_cast<std::uint64_t>(to - from)));
    break;
  }
  case Lib::RandomSeed: randomState = bits(whole(0)); break;
  case Lib::Map: {
    const std::int64_t run = whole(2) - whole(1);
    if (run == 0) note("map() needs two different numbers for the range of the value."), push(-1);
    else push(fit((whole(0) - whole(1)) * (whole(4) - whole(3)) / run + whole(3), Form::I32));
    break;
  }
  case Lib::Bit: push(bits(whole(0)) > 31 ? 0 : static_cast<std::int64_t>(UINT64_C(1) << whole(0))); break;
  case Lib::BitRead: push(bits(whole(1)) > 31 ? 0 : whole(0) >> whole(1) & 1); break;
  case Lib::BitSet: {
    const std::uint64_t mask = bits(whole(1)) > 63 ? 0 : UINT64_C(1) << whole(1), v = bits(whole(0));
    push(wrap(whole(2) == 0 ? v & ~mask : whole(2) == 1 ? v | mask : v ^ mask));
    break;
  }
  case Lib::LowByte: push(whole(0) & 0xFF); break;
  case Lib::HighByte: push(whole(0) >> 8 & 0xFF); break;

  case Lib::Power: pushReal(std::pow(real(0), real(1))); break;
  case Lib::Root: pushReal(std::sqrt(real(0))); break;
  case Lib::Sine: pushReal(std::sin(real(0))); break;
  case Lib::Cosine: pushReal(std::cos(real(0))); break;
  case Lib::Tangent: pushReal(std::tan(real(0))); break;
  case Lib::ArcSine: pushReal(std::asin(real(0))); break;
  case Lib::ArcCosine: pushReal(std::acos(real(0))); break;
  case Lib::ArcTangent: pushReal(std::atan(real(0))); break;
  case Lib::ArcTangent2: pushReal(std::atan2(real(0), real(1))); break;
  case Lib::Exponential: pushReal(std::exp(real(0))); break;
  case Lib::Logarithm: pushReal(std::log(real(0))); break;
  case Lib::Logarithm10: pushReal(std::log10(real(0))); break;
  case Lib::Floor: pushReal(std::floor(real(0))); break;
  case Lib::Ceiling: pushReal(std::ceil(real(0))); break;
  case Lib::Round: pushReal(std::round(real(0))); break;
  case Lib::Truncate: pushReal(std::trunc(real(0))); break;
  case Lib::Remainder: pushReal(std::fmod(real(0), real(1))); break;
  case Lib::Hypotenuse: pushReal(std::hypot(real(0), real(1))); break;
  case Lib::IsNan: push(std::isnan(real(0))); break;
  case Lib::IsInfinite: push(std::isinf(real(0))); break;
  case Lib::AbsWhole: push(whole(0) < 0 ? wrap(0 - bits(whole(0))) : whole(0)); break;
  case Lib::AbsReal: pushReal(std::fabs(real(0))); break;
  case Lib::MinWhole: push(std::min(whole(0), whole(1))); break;
  case Lib::MaxWhole: push(std::max(whole(0), whole(1))); break;
  case Lib::MinReal: pushReal(std::fmin(real(0), real(1))); break;
  case Lib::MaxReal: pushReal(std::fmax(real(0), real(1))); break;

  case Lib::IsDigit: push(isDigit(character(0))); break;
  case Lib::IsLetter: push(isLetter(character(0))); break;
  case Lib::IsLetterOrDigit: push(isLetter(character(0)) || isDigit(character(0))); break;
  case Lib::IsSpace: push(isSpace(character(0))); break;
  case Lib::IsUpper: push(inRange(character(0), 'A', 'Z')); break;
  case Lib::IsLower: push(inRange(character(0), 'a', 'z')); break;
  case Lib::IsPunctuation: push(character(0) > 32 && character(0) < 127 && !isLetter(character(0)) && !isDigit(character(0))); break;
  case Lib::IsHexDigit: push(isDigit(character(0)) || inRange(lower(character(0)), 'a', 'f')); break;
  case Lib::ToUpper: push(upper(character(0))); break;
  case Lib::ToLower: push(lower(character(0))); break;

  case Lib::SerialBegin:
    if (whole(0) <= 0) {
      note("Serial.begin() needs a speed, for example 115200.");
      break;
    }
    serialOn = true;
    byteTime = 10e9 / static_cast<double>(whole(0));
    break;
  case Lib::SerialEnd: serialOn = false; break;
  case Lib::SerialReady: push(1); break;
  case Lib::SerialAvailable: push(static_cast<std::int64_t>(serialOn ? input.size() : 0)); break;
  case Lib::SerialPeek:
  case Lib::SerialRead:
    push(input.empty() || !serialOn ? -1 : static_cast<std::int64_t>(static_cast<std::uint8_t>(input[0])));
    if (id == Lib::SerialRead && serialOn && !input.empty()) input.erase(0, 1);
    break;
  case Lib::SerialWrite:
    send(std::string(1, static_cast<char>(whole(0))));
    push(1);
    return;
  case Lib::SerialWriteMany: {
    const std::size_t count = static_cast<std::size_t>(whole(1));
    if (count > 0) send(std::string(reinterpret_cast<const char *>(bytesAt(address(0), count)), count));
    push(static_cast<std::int64_t>(count));
    return;
  }
  case Lib::SerialFlush:
    if (serialFree > time) return sleep(serialFree - time);
    break;
  case Lib::SerialTimeout: serialTimeout = whole(0) * kMillisecond; break;
  case Lib::SerialReadString:
  case Lib::SerialReadUntil:
  case Lib::SerialParseInt:
  case Lib::SerialParseFloat:
    wait = {id == Lib::SerialReadString ? Kind::ReadString : id == Lib::SerialReadUntil ? Kind::ReadUntil : id == Lib::SerialParseInt ? Kind::ReadWhole : Kind::ReadReal, time + serialTimeout};
    if (id == Lib::SerialReadUntil) wait.end = static_cast<char>(whole(0));
    finishRead(false);
    return;
  case Lib::PrintWhole: return send(printed(whole(0), i.form, static_cast<int>(std::clamp<std::int64_t>(whole(1), 0, 99))));
  case Lib::PrintReal: return send(printed(real(0), static_cast<int>(std::clamp<std::int64_t>(whole(1), 0, 99))));
  case Lib::PrintText: return send(textAt(static_cast<std::uint32_t>(whole(0))));
  case Lib::PrintCharacter: return send(std::string(1, static_cast<char>(whole(0))));
  case Lib::PrintLine: return send("\r\n");
  case Lib::PrintFormat:
  case Lib::FormatText:
  case Lib::FormatTo:
  case Lib::FormatToN: {
    const int first = id == Lib::PrintFormat || id == Lib::FormatText ? 0 : id == Lib::FormatTo ? 1 : 2, last = i.count - 1;
    const std::string result = formatted(textAt(static_cast<std::uint32_t>(whole(first))), program->kinds[static_cast<std::size_t>(whole(last))],
                                         std::span<const Cell>(a + first + 1, a + last), [this](std::uint32_t at_) { return textAt(at_); }, [this](std::string text) { note(std::move(text)); });
    if (id == Lib::FormatText) return push(newText(result));
    const auto to = static_cast<std::uint32_t>(whole(0));
    const std::int64_t size = id == Lib::FormatToN ? whole(1) : static_cast<std::int64_t>(result.size()) + 1;
    if (id != Lib::PrintFormat && size > 0) {
      if (isText(to)) throw Fault{"The characters of a String cannot be changed through a pointer."};
      const std::size_t count = std::min(result.size(), static_cast<std::size_t>(size) - 1);
      std::uint8_t *place = toWrite(to, count + 1);
      std::memcpy(place, result.data(), count);
      place[count] = 0;
    }
    push(static_cast<std::int64_t>(result.size()));
    if (id == Lib::PrintFormat) send(result);
    return;
  }
  case Lib::WireBegin: {
    const std::int64_t bus = whole(0);
    if (bus < 0 || bus >= board.buses) {
      note("This board has only one bus for I\u00B2C: Wire.");
      push(0);
      break;
    }
    const std::int64_t sda = whole(1) >= 0 ? whole(1) : bus == 0 ? board.constant("SDA") : -1, scl = whole(2) >= 0 ? whole(2) : bus == 0 ? board.constant("SCL") : -1;
    if (sda < 0 || scl < 0) {
      note("Wire1 has no usual pins: write Wire1.begin(sda, scl).");
      push(0);
      break;
    }
    Pin *const data = find(sda), *const clock = find(scl);
    if (!data || !clock || !data->gpio->output || !clock->gpio->output || data == clock) {
      note("I\u00B2C needs two pins that can be outputs.");
      push(0);
      break;
    }
    buses[static_cast<std::size_t>(bus)] = {static_cast<int>(sda), static_cast<int>(scl)};
    for (Pin *p : {data, clock}) endPulses(*p), change(*p, {PinState::Mode::PullUp});
    push(1);
    break;
  }
  case Lib::SpiBegin: {
    const std::int64_t bus = whole(0);
    if (bus < 0 || bus > 1) {
      note("This board has no such bus for SPI.");
      push(0);
      break;
    }
    const std::int64_t sck = whole(1) >= 0 ? whole(1) : board.constant("SCK"), miso = whole(2) >= 0 ? whole(2) : board.constant("MISO"), mosi = whole(3) >= 0 ? whole(3) : board.constant("MOSI");
    Pin *const clock = findOutput(sck), *const in = find(miso), *const out = findOutput(mosi);
    if (!clock || !in || !out || clock == in || clock == out || in == out) {
      if (clock && in && out) note("SPI needs three different pins for SCK, MISO and MOSI.");
      push(0);
      break;
    }
    spis[static_cast<std::size_t>(bus)] = {static_cast<int>(sck), static_cast<int>(miso), static_cast<int>(mosi)};
    for (Pin *p : {clock, out}) endPulses(*p), drive(*p, false);
    endPulses(*in), change(*in, {PinState::Mode::Input});
    push(1);
    break;
  }
  case Lib::SpiEnd:
    if (whole(0) >= 0 && whole(0) <= 1) {
      SpiPins &all = spis[static_cast<std::size_t>(whole(0))];
      for (const int number : {all.sck, all.miso, all.mosi})
        if (Pin *p = number >= 0 ? find(number) : nullptr) change(*p, {});
      all = {};
    }
    break;
  case Lib::SpiRepeat: // bus, clock, mode, order, pattern, its size, how often
  case Lib::SpiExchange: { // bus, clock, mode, order, out, in, count; without out it sends 0xFF
    const std::int64_t bus = whole(0);
    const bool repeats = id == Lib::SpiRepeat;
    const auto size = static_cast<std::size_t>(repeats ? std::clamp<std::int64_t>(whole(5), 0, 64) : 1);
    const auto count = size * static_cast<std::size_t>(std::clamp<std::int64_t>(whole(6), 0, 65536 * 4));
    const std::uint32_t to = repeats ? 0 : address(5);
    if (count == 0) break;
    if (bus < 0 || bus > 1 || spis[static_cast<std::size_t>(bus)].sck < 0) {
      note("SPI.begin() is missing before this.");
      if (to != 0) std::memset(toWrite(to, count), 0, count);
      break;
    }
    const SpiPins &all = spis[static_cast<std::size_t>(bus)];
    Transfer next;
    if (address(4) == 0) {
      next.out.assign(count, 0xFF);
    } else if (repeats) {
      const std::uint8_t *from = bytesAt(address(4), size);
      next.out.reserve(count);
      while (next.out.size() < count) next.out.insert(next.out.end(), from, from + size);
    } else {
      const std::uint8_t *from = bytesAt(address(4), count);
      next.out.assign(from, from + count);
    }
    next.in = to != 0 ? count : 0;
    next.isSpi = true;
    next.sck = all.sck, next.miso = all.miso, next.mosi = all.mosi;
    transferClock = std::clamp<std::int64_t>(whole(1), 1000, 80'000'000);
    next.hertz = static_cast<double>(transferClock);
    next.mode = static_cast<int>(whole(2) & 3);
    next.lowFirst = whole(3) == 0;
    transferTo = to;
    if (to != 0) toWrite(to, count);
    transferPort = static_cast<int>(bus);
    transfer = std::move(next);
    return;
  }

  case Lib::FlashOpen: { // name, only to read
    const std::string name = textAt(address(0));
    const bool there = flash.spaces.contains(name);
    if (!there && whole(1) == 0 && isFlashName(name) && fitsInFlash(1)) flash.spaces[name];
    push(flash.spaces.contains(name));
    break;
  }
  case Lib::FlashPut: { // space, name, kind, from, count
    const std::string key = textAt(address(1));
    const auto count = static_cast<std::size_t>(whole(4));
    const auto from = address(3);
    if (count > Flash::kEntries * 32) {
      push(fitsInFlash(Flash::kEntries));
      break;
    }
    Flash::Value value{static_cast<Flash::Kind>(whole(2)), {}};
    if (isText(from)) {
      const std::string text = textAt(from);
      value.bytes.assign(text.begin(), text.end());
      value.bytes.resize(count);
    } else if (count > 0) {
      const std::uint8_t *bytes = at(from, count);
      value.bytes.assign(bytes, bytes + count);
    }
    Flash::Space &space = flash.spaces[textAt(address(0))];
    const auto old = space.find(key);
    const bool good = isFlashName(key) && fitsInFlash(Flash::entriesOf(value), old == space.end() ? 0 : Flash::entriesOf(old->second));
    if (good) space.insert_or_assign(key, std::move(value));
    push(good);
    break;
  }
  case Lib::FlashGet: { // space, name, kind, to, count: the length, or -1
    const Flash::Value *value = flashValue(textAt(address(0)), textAt(address(1)));
    if (value && static_cast<std::int64_t>(value->kind) != whole(2)) {
      note("\"" + textAt(address(1)) + "\" was saved as another kind of value, so it cannot be read here. Use the functions that belong together, such as putInt() and getInt().");
      value = nullptr;
    }
    if (value)
      if (const std::size_t count = std::min(value->bytes.size(), static_cast<std::size_t>(whole(4))); count > 0) std::memcpy(toWrite(address(3), count), value->bytes.data(), count);
    push(value ? static_cast<std::int64_t>(value->bytes.size()) : -1);
    break;
  }
  case Lib::FlashType: {
    const Flash::Value *value = flashValue(textAt(address(0)), textAt(address(1)));
    push(value ? static_cast<std::int64_t>(value->kind) : -1);
    break;
  }
  case Lib::FlashRemove: { // space, name or "" for all
    const auto space = flash.spaces.find(textAt(address(0)));
    const std::string key = textAt(address(1));
    const bool there = space != flash.spaces.end();
    if (there && key.empty()) space->second.clear();
    push(there && (key.empty() || space->second.erase(key) > 0));
    break;
  }
  case Lib::FlashFree: push(static_cast<std::int64_t>(Flash::kEntries - flash.used())); break;
  case Lib::Remark: note(textAt(address(0))); break;

  case Lib::Net: push(radio ? radio->number(time, static_cast<Radio::What>(whole(0)), whole(1), whole(2)) : whole(0) == static_cast<int>(Radio::What::UnixTime) || whole(0) == static_cast<int>(Radio::What::Delivered) ? -1 : 0); break;
  case Lib::NetText: push(radio ? radio->number(time, static_cast<Radio::What>(whole(0)), textAt(address(1)), textAt(address(2))) : 0); break;
  case Lib::NetString: push(newText(radio ? radio->text(time, static_cast<Radio::What>(whole(0)), whole(1)) : std::string())); break;
  case Lib::NetSend: { // socket, from, count: how many were taken
    const std::size_t count = static_cast<std::size_t>(whole(2));
    const std::string bytes = count > 0 ? std::string(reinterpret_cast<const char *>(bytesAt(address(1), count)), count) : std::string();
    push(radio ? static_cast<std::int64_t>(radio->send(time, static_cast<int>(whole(0)), bytes)) : 0);
    break;
  }
  case Lib::NetRead: { // socket, to, count, whether it stays
    const std::size_t count = static_cast<std::size_t>(whole(2));
    std::uint8_t *to = count > 0 ? toWrite(address(1), count) : nullptr;
    const std::string bytes = radio && count > 0 ? radio->read(time, static_cast<int>(whole(0)), count, whole(3) != 0) : std::string();
    if (!bytes.empty()) std::memcpy(to, bytes.data(), bytes.size());
    push(static_cast<std::int64_t>(bytes.size()));
    break;
  }
  case Lib::NetFrame: { // address of six bytes, from, count
    const std::uint8_t *six = bytesAt(address(0), 6);
    std::uint64_t to = 0;
    for (int k = 0; k < 6; ++k) to = to << 8 | six[k];
    const std::size_t count = static_cast<std::size_t>(whole(2));
    push(radio && count > 0 && count <= 250 && radio->shout(time, to, std::string(reinterpret_cast<const char *>(bytesAt(address(1), count)), count)));
    break;
  }
  case Lib::NetTake: { // sender, receiver, place for 250 bytes: how many, or -1
    std::uint8_t *from = toWrite(address(0), 6), *to = toWrite(address(1), 6), *data = toWrite(address(2), 250);
    const std::optional<Radio::Frame> frame = radio ? radio->frame(time) : std::nullopt;
    if (frame) {
      for (int k = 0; k < 6; ++k) from[k] = static_cast<std::uint8_t>(frame->from >> (40 - 8 * k)), to[k] = static_cast<std::uint8_t>(frame->to >> (40 - 8 * k));
      std::memcpy(data, frame->bytes.data(), std::min<std::size_t>(frame->bytes.size(), 250));
    }
    push(frame ? static_cast<std::int64_t>(frame->bytes.size()) : -1);
    break;
  }

  case Lib::UartBegin: push(openPort(whole(0), whole(1), whole(2), whole(3), whole(4))); break;
  case Lib::UartEnd:
    if (Port *port = findPort(whole(0))) closePort(*port);
    break;
  case Lib::UartWrite:
    if (whole(0) == 0) return send(std::string(1, static_cast<char>(whole(1))));
    if (Port *port = findPort(whole(0))) {
      port->uart.send(static_cast<std::uint8_t>(whole(1) & 0xFF), time);
      if (port->tx >= 0) drive(pins[static_cast<std::size_t>(port->tx)], port->uart.high());
      tellPort(static_cast<int>(whole(0)));
      findPortNext();
      if (port->uart.isFull()) return sleep(std::max<Nanoseconds>(port->uart.roomAt() - time, 0));
    } else {
      note(portName(static_cast<int>(whole(0))) + ".begin(9600) is missing in setup(), so nothing is sent.");
    }
    break;
  case Lib::UartCount: push(static_cast<std::int64_t>(whole(0) == 0 && !serialOn ? 0 : inputOf(whole(0)).size())); break;
  case Lib::UartRead: {
    std::string &from = inputOf(whole(0));
    push(from.empty() ? -1 : static_cast<std::int64_t>(static_cast<std::uint8_t>(from[0])));
    if (!from.empty() && whole(1) == 0) from.erase(0, 1);
    break;
  }
  case Lib::UartWait:
    if (inputOf(whole(0)).empty()) wait = {Kind::Port, time + whole(1) * kMillisecond, static_cast<int>(whole(0))};
    else push(1);
    return;
  case Lib::UartFlush: {
    const Port *port = findPort(whole(0));
    if (const Nanoseconds end = whole(0) == 0 ? serialFree : port ? port->uart.emptyAt() : 0; end > time) return sleep(end - time, false);
    break;
  }
  case Lib::UartSize:
    if (whole(0) > 0 && whole(0) < static_cast<std::int64_t>(ports.size())) ports[static_cast<std::size_t>(whole(0))].uart.most = static_cast<std::size_t>(std::clamp<std::int64_t>(whole(1), 1, 65536));
    break;

  case Lib::WireExchange: {
    const std::int64_t bus = whole(0);
    if (bus < 0 || bus > 1 || buses[static_cast<std::size_t>(bus)].first < 0) {
      note("Wire.begin() is missing before this.");
      push(-4);
      break;
    }
    const auto count = [&](int n) { return static_cast<std::size_t>(std::clamp<std::int64_t>(whole(n), 0, 128)); };
    Transfer next{buses[static_cast<std::size_t>(bus)].first, buses[static_cast<std::size_t>(bus)].second, static_cast<int>(whole(2) & 0x7F), {}, count(6), whole(7) != 0};
    if (const std::size_t bytes = count(4); bytes > 0) {
      const std::uint8_t *from = at(static_cast<std::uint32_t>(whole(3)), bytes);
      next.out.assign(from, from + bytes);
    }
    transferTo = static_cast<std::uint32_t>(whole(5));
    if (next.in > 0) toWrite(transferTo, next.in);
    transferClock = std::clamp<std::int64_t>(whole(1), 1000, 1'000'000);
    transferPort = static_cast<int>(bus);
    transfer = std::move(next);
    return;
  }
  case Lib::SleepTimer: wakeAfter = whole(0); break;
  case Lib::SleepPin: wakeGpio = static_cast<int>(whole(0)), wakeLevel = whole(1) != 0; break;
  case Lib::SleepStart: {
    const bool deep = whole(0) != 0;
    power = deep ? 2 : 1;
    if (deep) {
      // The pins let go; the one that wakes keeps its pull.
      Pin *const wake = wakeGpio >= 0 ? find(wakeGpio) : nullptr;
      std::optional<Pin> kept;
      if (wake) kept = *wake;
      pinsOff();
      if (wake) *wake = *kept;
      changed = true;
      if (radio) radio->number(time, Radio::What::Reset, 0, 0);
    }
    changed = true;
    wait = {};
    wait.kind = Wait::Kind::Wake;
    wait.until = wakeAfter > 0 ? time + wakeAfter * 1000 : kNever;
    wait.pin = wakeGpio, wait.level = wakeLevel;
    return;
  }
  case Lib::SleepDone:
    power = 0;
    changed = true;
    if (whole(0) == 0) break;
    retained.clear();
    for (const auto &[from, bytes] : program->kept) retained.insert(retained.end(), memory.begin() + (from - kFirstAddress), memory.begin() + (from - kFirstAddress + bytes));
    begin();
    return;
  case Lib::SleepCause: push(wakeCause); break;
  case Lib::Restart:
    retained.clear(), wakeCause = 0, wakeAfter = 0, wakeGpio = -1;
    begin();
    return;
  case Lib::FreeHeap: push(static_cast<std::int64_t>(kHeapBytes - std::min<std::size_t>(heapBytes + textBytes, kHeapBytes))); break;
  case Lib::New:
  case Lib::Storage: {
    if (whole(0) < 0) throw Fault{"new needs a number of elements that is not below 0."};
    const std::uint32_t a_ = allocate(std::min(bits(whole(0)), bits(kHeapBytes) + 1) * bits(whole(1)), id == Lib::Storage);
    if (a_ == 0) throw Fault{id == Lib::Storage ? "The memory is full." : "The memory is full. Is something made with new again and again, and never given back with delete?"};
    push(a_);
    break;
  }
  case Lib::Allocate: push(allocate(bits(whole(0)), false)); break;
  case Lib::AllocateClear: push(allocate(std::min(bits(whole(0)), bits(kHeapBytes) + 1) * std::min(bits(whole(1)), bits(kHeapBytes) + 1), false)); break;
  case Lib::Reallocate: {
    const std::uint32_t old = address(0), next = allocate(bits(whole(1)), false);
    if (old != 0 && next != 0) {
      const auto block = blocks.find(old);
      if (block != blocks.end()) std::memcpy(memory.data() + (next - kFirstAddress), memory.data() + (old - kFirstAddress), std::min<std::size_t>(block->second.size - kBlockExtra, static_cast<std::size_t>(whole(1))));
      giveBack(old);
    }
    push(next);
    break;
  }
  case Lib::Delete: giveBack(address(0)); break;
  case Lib::Closure: { // object, function, bytes
    const auto size = static_cast<std::uint32_t>(whole(2));
    const std::uint32_t a_ = allocate(size + kClosureHead, true);
    if (a_ == 0) throw Fault{"The memory is full."};
    std::uint8_t *to = memory.data() + (a_ - kFirstAddress);
    const auto number = static_cast<std::uint32_t>(whole(1));
    std::memcpy(to, &number, sizeof number);
    std::memcpy(to + kClosureHead, at(address(0), size), size);
    push(a_);
    break;
  }
  case Lib::CheckIndex:
    if (whole(0) < 0 || whole(0) >= whole(1)) {
      const std::string what = textAt(address(2)), count = std::to_string(whole(1));
      throw Fault{"The index " + std::to_string(whole(0)) + " is outside of the " + what + ". It has " + (whole(1) == 0 ? "no places." : whole(1) == 1 ? "1 place: 0." : count + " places: 0 to " + std::to_string(whole(1) - 1) + ".")};
    }
    break;
  case Lib::Fail: throw Fault{textAt(address(0))};
  default: textFunction(id, a, given);
  }
  if (!isShort && wait.kind == Kind::None) sleep(cost);
}

void Machine::State::textFunction(Lib id, Cell *a, int given) {
  const auto whole = [&a](int n) { return a[n].whole; };
  const auto text = [&](int n) { return textAt(static_cast<std::uint32_t>(a[n].whole)); };
  const auto place = [&](int n) {
    const auto to = static_cast<std::uint32_t>(a[n].whole);
    if (isText(to)) throw Fault{"The characters of a String cannot be changed through a pointer."};
    return to;
  };
  const auto put = [&](std::uint32_t to, const std::string &s, std::size_t most) { // with the 0 at the end
    const std::size_t count = std::min(s.size(), most);
    std::uint8_t *at_ = toWrite(to, count + 1);
    std::memcpy(at_, s.data(), count);
    at_[count] = 0;
  };
  const auto order = [](std::string_view x, std::string_view y) {
    const int c = x.compare(y);
    return c < 0 ? -1 : c > 0 ? 1 : 0;
  };
  const auto lowered = [](std::string s) {
    for (char &c : s) c = static_cast<char>(lower(c));
    return s;
  };
  // Of those that change a String.
  const auto variable = [&] { return static_cast<std::uint32_t>(a[0].whole); };
  const auto old = [&] { return textAt(static_cast<std::uint32_t>(load(variable(), Form::Text).whole)); };
  const auto change = [&](std::string s) {
    const std::uint32_t to = variable();
    Cell c;
    c.whole = newText(std::move(s));
    store(to, Form::Text, c);
  };
  const auto found = [](std::size_t at_) { return at_ == std::string::npos ? std::int64_t{-1} : static_cast<std::int64_t>(at_); };

  switch (id) {
  case Lib::TextLength:
  case Lib::Length: push(static_cast<std::int64_t>(text(0).size())); break;
  case Lib::TextCompare: push(order(text(0), text(1))); break;
  case Lib::TextCompareN: push(order(text(0).substr(0, static_cast<std::size_t>(whole(2))), text(1).substr(0, static_cast<std::size_t>(whole(2))))); break;
  case Lib::TextCopy: put(place(0), text(1), std::string::npos), push(whole(0)); break;
  case Lib::TextCopyN: {
    std::string s = text(1);
    if (whole(2) > static_cast<std::int64_t>(memory.size())) badAddress(kFirstAddress);
    s.resize(static_cast<std::size_t>(whole(2)));
    std::memcpy(toWrite(place(0), s.size()), s.data(), s.size());
    push(whole(0));
    break;
  }
  case Lib::TextAppend: put(place(0) + static_cast<std::uint32_t>(text(0).size()), text(1), std::string::npos), push(whole(0)); break;
  case Lib::TextToInt:
  case Lib::ToInt: push(wholeIn(text(0))); break;
  case Lib::TextToFloat:
  case Lib::ToFloat: pushReal(realIn(text(0))); break;
  case Lib::MemorySet: std::memset(toWrite(place(0), static_cast<std::size_t>(whole(2))), static_cast<int>(whole(1) & 0xFF), static_cast<std::size_t>(whole(2))), push(whole(0)); break;
  case Lib::MemoryCopy: {
    const auto count = static_cast<std::size_t>(whole(2));
    const auto from = static_cast<std::uint32_t>(whole(1));
    if (isText(from)) {
      std::string s = text(1);
      if (count > s.size() + 1) badAddress(kFirstAddress);
      s.push_back('\0');
      std::memcpy(toWrite(place(0), count), s.data(), count);
    } else {
      std::memmove(toWrite(place(0), count), at(from, count), count);
    }
    push(whole(0));
    break;
  }

  // The values stay where the search for unused texts sees them until the new one is made.
  case Lib::Join: push(newText(text(0) + text(1))); break;
  case Lib::SameText:
  case Lib::Equals: push(text(0) == text(1)); break;
  case Lib::OrderText: push(order(text(0), text(1))); break;
  case Lib::EqualsIgnoreCase: push(lowered(text(0)) == lowered(text(1))); break;
  case Lib::FromWhole: push(newText(lowered(printed(whole(0), static_cast<Form>(given), static_cast<int>(std::clamp<std::int64_t>(whole(1), 0, 99)))))); break;
  case Lib::FromReal: push(newText(printed(a[0].real, static_cast<int>(std::clamp<std::int64_t>(whole(1), 0, 99))))); break;
  case Lib::FromCharacter: push(whole(0) == 0 ? kFirstAddress : newText(std::string(1, static_cast<char>(whole(0))))); break;
  case Lib::FromText: {
    // One that nobody can change does not have to be copied.
    const auto from = static_cast<std::uint32_t>(whole(0));
    const bool fixed = isText(from) || (from >= program->firstText && from < stackStart) || from == kFirstAddress;
    push(fixed ? from : newText(textAt(from)));
    break;
  }
  case Lib::CharacterAt: {
    const std::string s = text(0);
    push(whole(1) >= 0 && whole(1) < static_cast<std::int64_t>(s.size()) ? static_cast<std::uint8_t>(s[static_cast<std::size_t>(whole(1))]) : 0);
    break;
  }
  case Lib::Part: {
    const std::string s = text(0);
    const auto size = static_cast<std::int64_t>(s.size());
    std::int64_t from = whole(1), to = given > 1 ? whole(2) : size;
    if (from > to) std::swap(from, to);
    from = std::min(from, size), to = std::min(to, size);
    push(newText(s.substr(static_cast<std::size_t>(from), static_cast<std::size_t>(to - from))));
    break;
  }
  case Lib::IndexOf: push(whole(2) < 0 ? -1 : found(text(0).find(text(1), static_cast<std::size_t>(whole(2))))); break;
  case Lib::LastIndexOf: push(whole(2) < 0 ? -1 : found(text(0).rfind(text(1), static_cast<std::size_t>(whole(2))))); break;
  case Lib::StartsWith: {
    const std::string s = text(0);
    push(whole(2) >= 0 && whole(2) <= static_cast<std::int64_t>(s.size()) && std::string_view(s).substr(static_cast<std::size_t>(whole(2))).starts_with(text(1)));
    break;
  }
  case Lib::EndsWith: push(text(0).ends_with(text(1))); break;
  case Lib::ToCharArray:
    if (whole(2) > 0) put(place(1), text(0), static_cast<std::size_t>(whole(2)) - 1);
    break;

  case Lib::SetCharacter:
    if (std::string s = old(); whole(1) >= 0 && whole(1) < static_cast<std::int64_t>(s.size())) {
      s[static_cast<std::size_t>(whole(1))] = static_cast<char>(whole(2));
      change(std::move(s));
    }
    break;
  case Lib::MakeUpper:
  case Lib::MakeLower: {
    std::string s = old();
    for (char &c : s) c = static_cast<char>(id == Lib::MakeUpper ? upper(c) : lower(c));
    change(std::move(s));
    break;
  }
  case Lib::Trim: {
    std::string s = old();
    while (!s.empty() && isSpace(s.back())) s.pop_back();
    std::size_t start = 0;
    while (start < s.size() && isSpace(s[start])) ++start;
    change(s.substr(start));
    break;
  }
  case Lib::Replace: {
    const std::string s = old(), what = text(1), with = text(2);
    if (what.empty()) break;
    std::string result;
    std::size_t from = 0;
    for (std::size_t at_ = s.find(what); at_ != std::string::npos; at_ = s.find(what, from)) {
      result.append(s, from, at_ - from) += with;
      from = at_ + what.size();
      if (result.size() > kMaxText) break;
    }
    change(result.append(s, from));
    break;
  }
  case Lib::Remove: {
    std::string s = old();
    if (whole(1) < static_cast<std::int64_t>(s.size())) s.erase(static_cast<std::size_t>(whole(1)), given > 1 ? static_cast<std::size_t>(whole(2)) : std::string::npos);
    change(std::move(s));
    break;
  }
  case Lib::Reserve: push(1); break;
  default: throw Fault{"This function is not available in the simulator yet."};
  }
}

Machine::Machine(std::shared_ptr<const Program> program, const Board &board) : state_(std::make_unique<State>(std::move(program), board)) {}
Machine::~Machine() = default;
Machine::Machine(Machine &&) noexcept = default;
Machine &Machine::operator=(Machine &&) noexcept = default;

Machine::Stop Machine::run(Nanoseconds until, std::uint64_t instructions) { return state_->run(until, instructions); }
Nanoseconds Machine::time() const { return state_->time; }
Nanoseconds Machine::sleepsUntil() const {
  const State &s = *state_;
  if (s.error) return kNever;
  if (s.interruptWaits() || s.asking >= 0 || s.transfer) return s.time;
  Nanoseconds next = s.nextEvent();
  for (const auto &t : s.tasks) {
    const Wait &w = s.waitOf(*t);
    if (t->isSuspended && !(s.inInterrupt && t.get() == s.task)) continue;
    if (w.kind == Wait::Kind::None || state_->isOver(w, *t)) return s.time;
    next = std::min(next, w.until);
  }
  return std::max(s.time, next);
}

const Board &Machine::board() const { return state_->board; }
int Machine::sleeping() const { return state_->power; }

const PinState &Machine::pin(int number) const {
  static const PinState kNone;
  return number >= 0 && static_cast<std::size_t>(number) < state_->pins.size() ? state_->pins[static_cast<std::size_t>(number)].state : kNone;
}

Machine::Color Machine::color() const { return state_->color; }

void Machine::setLevel(int number, bool high, std::optional<Nanoseconds> since) {
  State &s = *state_;
  if (number < 0 || static_cast<std::size_t>(number) >= s.pins.size()) return;
  State::Pin &p = s.pins[static_cast<std::size_t>(number)];
  if (p.level == high || s.error) return;
  p.level = high;
  for (std::size_t i = 1; i < s.ports.size(); ++i)
    if (State::Port &port = s.ports[i]; port.uart.isOpen() && port.rx == number) {
      port.uart.wire(high, std::min(since.value_or(s.time), s.time));
      s.tellPort(static_cast<int>(i));
      s.findPortNext();
    }
  if (p.handler.function != 0 && (p.edge & (high ? 1 : 2)) != 0) s.callLater(p.handler);
  State::Task &old = *s.task;
  for (const auto &t : s.tasks) {
    if (t.get() == &old || t->wait.kind != Wait::Kind::Pulse || t->wait.pin != number) continue;
    s.switchTo(*t);
    s.pulseChanged(high);
    s.switchTo(old);
  }
  if (s.wait.kind == Wait::Kind::Pulse && s.wait.pin == number) s.pulseChanged(high);
  else if (s.inInterrupt && s.interrupted.kind == Wait::Kind::Pulse && s.interrupted.pin == number) {
    // The answer comes when the interrupt is over, so only its phase can go on.
    Wait &w = s.interrupted;
    if (w.phase == 0 && high != w.level) w.phase = 1;
    else if (w.phase == 1 && high == w.level) w.phase = 2, w.start = s.time;
  }
}

int Machine::voltagePin() const { return state_->asking; }
void Machine::setFloating(int number, bool floating) {
  if (number >= 0 && static_cast<std::size_t>(number) < state_->pins.size()) state_->pins[static_cast<std::size_t>(number)].floating = floating;
}
void Machine::answer(std::optional<double> measured) {
  State &s = *state_;
  if (s.asking < 0) return;
  if (!measured && s.question != State::Question::Touch) s.note("Nothing decides the voltage at " + State::name(s.asking) + ". analogRead() gives 0 here, and any number in a real circuit.");
  const double volts = measured.value_or(0);
  s.asking = -1;
  const double most = (1 << kAdcBits) - 1;
  const auto raw = static_cast<std::int64_t>(std::clamp(std::round(volts / s.board.volts * most), 0.0, most));
  if (s.question == State::Question::Touch) { // a finger, or here something that is connected
    s.push(s.board.touchRises ? (measured ? 120'000 : 20'000) : (measured ? 8 : 70));
    return s.sleep(timeOf(Lib::TouchRead));
  }
  if (s.question == State::Question::Millivolts) s.push(static_cast<std::int64_t>(std::clamp(std::round(volts * 1000), 0.0, s.board.volts * 1000)));
  else s.push(s.readBits <= kAdcBits ? raw >> (kAdcBits - s.readBits) : raw << (s.readBits - kAdcBits));
  s.sleep(timeOf(Lib::AnalogRead));
}

const Transfer *Machine::transfer() const { return state_->transfer ? &*state_->transfer : nullptr; }
void Machine::answer(const Reply &reply) {
  State &s = *state_;
  if (!s.transfer) return;
  const Transfer done = std::move(*s.transfer);
  s.transfer.reset();
  if (!reply.note.empty()) s.note(reply.note);
  using Kind = Reply::Kind;
  if (done.isLights && reply.kind == Kind::NoAnswer && reply.note.empty() && !s.lightsNote.empty()) s.note(s.lightsNote);
  Talk talk{done.isLights ? Talk::Bus::Lights : done.isSpi ? Talk::Bus::Spi : Talk::Bus::I2c, s.transferPort, s.time, s.time, done.isSpi || done.isLights ? -1 : done.address, {}, {}, 0, reply.kind == Kind::Done};
  const std::size_t kept = std::min(done.out.size(), kTalkBytes); // a picture has many thousands of them
  talk.out.assign(done.out.begin(), done.out.begin() + static_cast<std::ptrdiff_t>(kept));
  talk.more = done.out.size() - kept;
  if (reply.kind == Kind::Done && (!done.isSpi || done.in > 0)) talk.in.assign(reply.in.begin(), reply.in.begin() + static_cast<std::ptrdiff_t>(std::min(reply.in.size(), kTalkBytes)));
  const auto finish = [&](Nanoseconds duration) {
    talk.end = s.time + duration;
    s.add(std::move(talk));
    s.sleep(duration, false);
  };
  // Three colours with 8 bits of 1.25 us, and a pause that tells the LEDs to show them.
  if (done.isLights) return finish(static_cast<std::int64_t>(done.out.size()) * 10 * kMicrosecond + 50 * kMicrosecond);
  if (done.isSpi) {
    const std::size_t count = std::min(done.in, reply.in.size());
    if (count > 0) std::memcpy(s.toWrite(s.transferTo, count), reply.in.data(), count);
    return finish(8 * static_cast<std::int64_t>(done.out.size()) * kSecond / s.transferClock + kMicrosecond);
  }
  std::int64_t bits = 11; // start, address and stop
  if (reply.kind == Kind::Done) {
    const std::size_t count = std::min(done.in, reply.in.size());
    if (count > 0) std::memcpy(s.toWrite(s.transferTo, count), reply.in.data(), count);
    s.push(static_cast<std::int64_t>(count));
    bits += 9 * static_cast<std::int64_t>(done.out.size() + count);
  } else {
    s.push(reply.kind == Kind::NoAnswer ? -2 : reply.kind == Kind::Refused ? -3 : -5);
    if (reply.kind == Kind::Refused) bits += 9 * static_cast<std::int64_t>(reply.taken + 1);
  }
  finish(reply.kind == Kind::Stuck ? 50 * kMillisecond : bits * kSecond / s.transferClock);
}

std::string Machine::takeOutput() { return std::exchange(state_->output, {}); }
void Machine::receive(const std::string &text) {
  State &s = *state_;
  if (s.error) return;
  s.input += text;
  if (s.input.size() > kSerialInput) s.input.resize(kSerialInput);
  using Kind = Wait::Kind;
  State::Task &old = *s.task;
  for (const auto &t : s.tasks) {
    s.switchTo(*t);
    if (s.wait.kind >= Kind::ReadString && s.wait.kind <= Kind::ReadReal) s.wait.until = s.time + s.serialTimeout, s.finishRead(false);
  }
  s.switchTo(old);
}

std::vector<Machine::Port> Machine::ports() const {
  std::vector<Port> open;
  for (std::size_t i = 1; i < state_->ports.size(); ++i)
    if (const State::Port &p = state_->ports[i]; p.uart.isOpen()) open.push_back({static_cast<int>(i), p.rx, p.tx, p.uart.baud()});
  return open;
}
unsigned Machine::opened() const { return state_->opened; }
std::vector<Talk> Machine::takeTalks() { return std::exchange(state_->talks, {}); }
Flash &Machine::flash() { return state_->flash; }
void Machine::setRadio(Radio *radio) { state_->radio = radio; }
bool Machine::usesRadio() const {
  const std::vector<Instruction> &code = state_->program->code;
  return std::any_of(code.begin(), code.end(), [](const Instruction &i) { return i.op == Op::Library && i.value >= static_cast<int>(Lib::Net) && i.value <= static_cast<int>(Lib::NetTake); });
}
void Machine::remark(std::string text) { state_->note(std::move(text)); }

const std::optional<Message> &Machine::error() const { return state_->error; }
const std::vector<Message> &Machine::notes() const { return state_->notes; }

} // namespace mcu
