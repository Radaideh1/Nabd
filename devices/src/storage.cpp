// SPDX-License-Identifier: GPL-3.0-or-later
// An SD card and a flash chip, both on SPI.
#include "devices/files.h"
#include "spi.h"

#include <utility>

namespace devices {
namespace {

std::uint32_t numberAt(std::span<const std::uint8_t> bytes, std::size_t at, int count = 4) { // the high byte first
  std::uint32_t v = 0;
  for (int i = 0; i < count; ++i) v = v << 8 | (at + static_cast<std::size_t>(i) < bytes.size() ? bytes[at + static_cast<std::size_t>(i)] : 0u);
  return v;
}

// A card starts with the usual commands CMD0, CMD8, CMD55 with ACMD41, and CMD58. A real
// one then gives sectors of 512 bytes, in which a library finds the files. No program
// sees that, so this one understands commands of our own (SD.h) for whole files:
//   0x80 + what to do, length (3 bytes), then: length of the name, name, a number (4), data
// and answers: 0xFE, Files::Result, length (2 bytes), data.
class SdCard final : public SpiBytes {
public:
  SdCard() : SpiBytes({2, 4, 3, 5}) {}
  double fastest(const World &) const override { return 25e6; }
  std::vector<std::uint8_t> memory() const override { return files_.bytes(); }
  void remember(std::span<const std::uint8_t> bytes) override { files_ = Files::from(bytes); }

private:
  enum What : std::uint8_t { Stat, Read, Write, Create, Remove, MakeFolder, Rename, Next, Info };
  static constexpr std::size_t kMostAtOnce = 4096;

  void begin(const World &) override { in_.clear(), out_.clear(), at_ = 0; }
  std::uint8_t take(const World &, std::uint8_t byte) override {
    if (in_.empty() && (byte < 0x40 || byte >= 0xC0)) return at_ < out_.size() ? out_[at_++] : 0xFF;
    in_.push_back(byte);
    if (in_[0] < 0x80) {
      if (in_.size() == 6) command();
    } else if (in_.size() >= 4) {
      const std::size_t length = numberAt(in_, 1, 3);
      if (length > kMostAtOnce + Files::kLongestName + 5) in_.clear();
      else if (in_.size() == 4 + length) request();
    }
    return 0xFF;
  }

  void answer(std::vector<std::uint8_t> bytes) { in_.clear(), out_ = std::move(bytes), at_ = 0; }
  void command() {
    const int which = in_[0] & 63;
    const bool wasNext = std::exchange(isNext_, which == 55);
    const std::uint8_t state = isReady_ ? 0 : 1;
    if (which == 0) return isAwake_ = true, isReady_ = false, answer({1});
    if (!isAwake_) return answer({});
    if (which == 8) return answer({state, 0, 0, in_[3], in_[4]});
    if (which == 55) return answer({state});
    if (which == 41 && wasNext) return isReady_ = true, answer({0});
    if (which == 58) return answer({state, 0xC0, 0xFF, 0x80, 0});
    answer({static_cast<std::uint8_t>(state | 4)}); // unknown
  }

  void request() {
    if (!isReady_) return answer({});
    const std::span<const std::uint8_t> all(in_);
    const What what = static_cast<What>(in_[0] & 0x3F);
    const std::size_t length = in_.size() > 4 ? in_[4] : 0, place = 5 + length;
    if (in_.size() < place + 4) return answer({});
    const std::string name(all.begin() + 5, all.begin() + static_cast<std::ptrdiff_t>(place));
    const std::uint32_t number = numberAt(in_, place);
    const std::span<const std::uint8_t> data = all.subspan(place + 4);
    using Result = Files::Result;
    Result result = Result::Done;
    std::vector<std::uint8_t> back;
    const auto put = [&back](std::size_t v) {
      for (int shift = 24; shift >= 0; shift -= 8) back.push_back(static_cast<std::uint8_t>(v >> shift & 0xFF));
    };
    const Files::Entry *entry = files_.find(name);
    const auto describe = [&](const Files::Entry &e) { back.push_back(e.isFolder ? 1 : 0), put(e.data.size()); };
    switch (what) {
    case Stat:
      if (entry) describe(*entry);
      else result = Result::Missing;
      break;
    case Read:
      if (!entry || entry->isFolder) result = entry ? Result::WrongKind : Result::Missing;
      else if (number < entry->data.size()) {
        const std::size_t count = std::min<std::size_t>({numberAt(data, 0, 2), kMostAtOnce, entry->data.size() - number});
        back.assign(entry->data.begin() + number, entry->data.begin() + static_cast<std::ptrdiff_t>(number + count));
      }
      break;
    case Write:
      result = files_.write(name, number, data);
      if (entry) put(entry->data.size());
      break;
    case Create: result = files_.create(name); break;
    case Remove: result = files_.remove(name, number != 0); break;
    case MakeFolder: result = files_.makeFolder(name); break;
    case Rename: result = files_.rename(name, std::string(data.begin(), data.end())); break;
    case Next: {
      const std::vector<std::string> names = files_.in(name);
      if (number >= names.size()) result = Result::Missing;
      else describe(*files_.find(names[number])), back.insert(back.end(), names[number].begin(), names[number].end());
      break;
    }
    case Info: put(Files::kCapacity), put(files_.used()); break;
    default: return answer({});
    }
    std::vector<std::uint8_t> full{0xFE, static_cast<std::uint8_t>(result), static_cast<std::uint8_t>(back.size() >> 8), static_cast<std::uint8_t>(back.size() & 0xFF)};
    full.insert(full.end(), back.begin(), back.end());
    answer(std::move(full));
  }

  Files files_;
  std::vector<std::uint8_t> in_, out_;
  std::size_t at_ = 0; // in out_
  bool isAwake_ = false, isReady_ = false, isNext_ = false;
};

// 1 MB in pages of 256 bytes. Writing can only make a 0 of a 1; erasing makes a whole
// sector 1 again. Both need the command "write enable" before, and begin when CS rises.
class W25q80 final : public SpiBytes {
public:
  W25q80() : SpiBytes({5, 4, 3, 2}) {}
  double fastest(const World &) const override { return 80e6; }
  std::vector<std::uint8_t> memory() const override {
    const auto end = std::find_if(bytes_.rbegin(), bytes_.rend(), [](std::uint8_t b) { return b != 0xFF; });
    return {bytes_.begin(), end.base()};
  }
  void remember(std::span<const std::uint8_t> all) override {
    std::fill(bytes_.begin(), bytes_.end(), std::uint8_t{0xFF});
    std::copy_n(all.begin(), std::min<std::size_t>(all.size(), kBytes), bytes_.begin());
  }

private:
  static constexpr std::uint32_t kBytes = 1024 * 1024;

  void begin(const World &) override { count_ = 0, page_.clear(); }
  std::uint8_t take(const World &w, std::uint8_t byte) override {
    const std::size_t n = count_++;
    if (n == 0) command_ = byte, place_ = 0;
    const bool busy = w.now < ready_;
    if (busy && command_ != 0x05) return 0xFF;
    if (sleeps_ && command_ != 0xAB) return 0xFF;
    const auto ofThree = [n](std::uint8_t a, std::uint8_t b, std::uint8_t c) { return n % 3 == 0 ? a : n % 3 == 1 ? b : c; };
    switch (command_) {
    case 0x05: return static_cast<std::uint8_t>((busy ? 1 : 0) | (mayWrite_ ? 2 : 0));
    case 0x35: return 0;
    case 0x9F: return ofThree(0xEF, 0x40, 0x14);
    case 0x90: return n < 3 ? 0xFF : n % 2 == 1 ? 0xEF : 0x13;
    case 0xAB: return n < 3 ? 0xFF : 0x13;
    case 0x4B: return n < 4 || n > 11 ? 0xFF : static_cast<std::uint8_t>(0xD1 + n);
    default: break;
    }
    if (n >= 1 && n <= 3) place_ = (place_ << 8 | byte) & 0xFFFFFF;
    const bool reads = command_ == 0x03 || command_ == 0x0B;
    if (reads && n >= (command_ == 0x03 ? 3u : 4u)) return bytes_[place_++ % kBytes];
    if (command_ == 0x02 && n > 3) page_.push_back(byte);
    return 0xFF;
  }
  void release(const World &w) override {
    if (w.now < ready_ || count_ == 0) return;
    if (command_ == 0xAB) sleeps_ = false;
    if (sleeps_) return;
    if (command_ == 0xB9) sleeps_ = true;
    if (command_ == 0x06 || command_ == 0x04) return void(mayWrite_ = command_ == 0x06);
    if (!mayWrite_) return;
    const auto erase = [&](std::uint32_t size, int milliseconds) {
      const std::uint32_t from = place_ % kBytes / size * size;
      std::fill_n(bytes_.begin() + from, size, std::uint8_t{0xFF});
      ready_ = w.now + milliseconds * kMillisecond, mayWrite_ = false;
    };
    if (command_ == 0x02 && !page_.empty()) {
      const std::uint32_t page = place_ % kBytes & ~255u;
      for (std::size_t i = page_.size() > 256 ? page_.size() - 256 : 0; i < page_.size(); ++i) bytes_[page | ((place_ + i) & 255)] &= page_[i];
      ready_ = w.now + 700 * kMicrosecond, mayWrite_ = false;
    }
    if (command_ == 0xC7 || command_ == 0x60) erase(kBytes, 2000);
    if (count_ < 4) return;
    if (command_ == 0x20) erase(4096, 45);
    if (command_ == 0x52) erase(32768, 120);
    if (command_ == 0xD8) erase(65536, 150);
  }

  std::vector<std::uint8_t> bytes_ = std::vector<std::uint8_t>(kBytes, 0xFF), page_;
  std::size_t count_ = 0;
  std::uint8_t command_ = 0;
  std::uint32_t place_ = 0;
  bool mayWrite_ = false, sleeps_ = false;
  Nanoseconds ready_ = 0;
};

} // namespace

std::unique_ptr<Device> makeSdCard(std::uint64_t) { return std::make_unique<SdCard>(); }
std::unique_ptr<Device> makeW25q80(std::uint64_t) { return std::make_unique<W25q80>(); }

} // namespace devices
