// SPDX-License-Identifier: GPL-3.0-or-later
#include "lexer.h"
#include "arduino.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <map>
#include <set>
#include <utility>

namespace mcu {

void fail(int line, std::string text) {
  // Inside of the translation, names of the standard library are written std.name.
  for (std::size_t at = text.find("std."); at != std::string::npos; at = text.find("std.", at + 4))
    if (at + 4 < text.size() && text[at + 4] >= 'a' && text[at + 4] <= 'z') text.replace(at, 4, "std::");
  throw Mistake{{line, std::move(text)}};
}

namespace {

using Kind = Token::Kind;

constexpr std::size_t kMaxTokens = 1'000'000; // after macros, so that none can grow without end
constexpr int kMaxNesting = 100;              // of macros and #if

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isWord(char c) { return isLetter(c) || isDigit(c); }

// Longest first.
constexpr std::string_view kSigns[] = {"<<=", ">>=", "...", "::", "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "##",
                                       "+", "-", "*", "/", "%", "=", "<", ">", "!", "~", "&", "|", "^", "?", ":", ";", ",", ".", "(", ")", "[", "]", "{", "}", "#"};

constexpr std::string_view kHeaders[] = {"Arduino.h", "math.h", "cmath", "stdio.h", "cstdio", "stdlib.h", "cstdlib", "string.h", "cstring", "stdint.h", "cstdint", "stdbool.h", "limits.h", "climits", "WString.h", "functional", "FunctionalInterrupt.h", "freertos/FreeRTOS.h", "freertos/task.h", "freertos/queue.h", "freertos/semphr.h", "freertos/timers.h", "esp_timer.h", "esp_task_wdt.h", "pgmspace.h", "avr/pgmspace.h", "driver/timer.h"};

struct Macro {
  bool isFunction = false;
  std::vector<std::string> parameters = {};
  std::vector<Token> body = {};
};

class Lexer {
public:
  explicit Lexer(std::string_view source, int line = 1) : s_(source), line_(line) {}

  // One line at a time, because of the lines with #. A comment or a \ can join them.
  bool atEnd() const { return at_ >= s_.size(); }
  int line() const { return line_; }

  std::vector<Token> nextLine() {
    std::vector<Token> tokens;
    bool spaced = true;
    while (at_ < s_.size()) {
      const char c = s_[at_];
      if (c == '\n') {
        ++at_, ++line_;
        break;
      }
      if (c == '\\' && isLineEnd(at_ + 1)) {
        at_ = s_.find('\n', at_) + 1, ++line_;
      } else if (c == ' ' || (c >= '\t' && c <= '\r')) {
        ++at_, spaced = true;
      } else if (s_.substr(at_).starts_with("\xEF\xBB\xBF")) {
        at_ += 3; // mark at the start of some files
      } else if (s_.substr(at_).starts_with("//")) {
        at_ = std::min(s_.find('\n', at_), s_.size());
      } else if (s_.substr(at_).starts_with("/*")) {
        skipComment();
        spaced = true;
      } else {
        tokens.push_back(next());
        tokens.back().spaced = std::exchange(spaced, false);
      }
    }
    return tokens;
  }

private:
  bool isLineEnd(std::size_t i) const { return i < s_.size() && (s_[i] == '\n' || s_.substr(i).starts_with("\r\n")); }

  void skipComment() {
    const std::size_t end = s_.find("*/", at_ + 2);
    if (end == std::string_view::npos) fail(line_, "This comment never ends. It needs a */");
    line_ += static_cast<int>(std::count(s_.begin() + static_cast<std::ptrdiff_t>(at_), s_.begin() + static_cast<std::ptrdiff_t>(end), '\n'));
    at_ = end + 2;
  }

  Token next() {
    Token t;
    t.line = line_;
    const char c = s_[at_];
    if (s_.substr(at_).starts_with("R\"")) {
      t.kind = Kind::Text;
      t.text = raw();
      return t;
    }
    if (isLetter(c)) {
      const std::size_t start = at_;
      while (at_ < s_.size() && isWord(s_[at_])) ++at_;
      t.kind = Kind::Name;
      t.text = s_.substr(start, at_ - start);
      return t;
    }
    if (isDigit(c) || (c == '.' && at_ + 1 < s_.size() && isDigit(s_[at_ + 1]))) return number(t);
    if (c == '"') {
      t.kind = Kind::Text;
      t.text = quoted('"');
      return t;
    }
    if (c == '\'') {
      t.kind = Kind::Character;
      const std::string text = quoted('\'');
      if (text.size() != 1) fail(line_, text.empty() ? "There is no character between the quotes." : "Single quotes hold one character. A text needs double quotes: \"" + text + "\"");
      t.whole = static_cast<unsigned char>(text[0]);
      return t;
    }
    for (const std::string_view sign : kSigns)
      if (s_.substr(at_).starts_with(sign)) {
        at_ += sign.size();
        t.kind = Kind::Sign;
        t.text = sign;
        return t;
      }
    if (static_cast<unsigned char>(c) >= 0x80) fail(line_, "There is a character here that a program cannot have outside of a text or a comment.");
    fail(line_, std::string("The character ") + c + " does not belong here.");
  }

  Token number(Token t) {
    const auto startsWith = [this](char low) { return s_[at_] == '0' && at_ + 1 < s_.size() && (s_[at_ + 1] | 0x20) == low; };
    std::string digits;
    const auto take = [&](auto fits) {
      for (; at_ < s_.size() && (fits(s_[at_]) || (s_[at_] == '\'' && at_ + 1 < s_.size() && fits(s_[at_ + 1]))); ++at_)
        if (s_[at_] != '\'') digits += s_[at_];
    };
    int base = 10;
    if (startsWith('x')) {
      base = 16, at_ += 2;
      take([](char c) { return isDigit(c) || ((c | 0x20) >= 'a' && (c | 0x20) <= 'f'); });
    } else if (startsWith('b')) {
      base = 2, at_ += 2;
      take([](char c) { return c == '0' || c == '1'; });
    } else {
      take(isDigit);
      bool real = false;
      if (at_ < s_.size() && s_[at_] == '.') {
        real = true, digits += '.', ++at_;
        take(isDigit);
      }
      if (at_ < s_.size() && (s_[at_] | 0x20) == 'e') {
        const std::size_t sign = at_ + 1 < s_.size() && (s_[at_ + 1] == '+' || s_[at_ + 1] == '-') ? 2 : 1;
        if (at_ + sign < s_.size() && isDigit(s_[at_ + sign])) {
          real = true;
          digits += s_.substr(at_, sign);
          at_ += sign;
          take(isDigit);
        }
      }
      if (real) {
        t.kind = Kind::Real;
        if (digits.front() == '.') digits.insert(0, "0");
        if (std::from_chars(digits.data(), digits.data() + digits.size(), t.real).ec != std::errc{}) fail(line_, "The number " + digits + " is too large or too small.");
        if (at_ < s_.size() && (s_[at_] | 0x20) == 'f') t.isFloat = true, ++at_;
        if (at_ < s_.size() && isWord(s_[at_])) fail(line_, "This is not a number.");
        return t;
      }
      if (digits.size() > 1 && digits[0] == '0') base = 8;
    }
    t.kind = Kind::Whole;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), t.whole, base);
    if (error == std::errc::result_out_of_range) fail(line_, "The number " + digits + " is too large.");
    if (digits.empty() || end != digits.data() + digits.size()) fail(line_, base == 8 ? "A number that starts with 0 is octal and has only the digits 0 to 7. Leave out the 0." : "This is not a number.");
    int longs = 0;
    for (; at_ < s_.size() && isWord(s_[at_]); ++at_) {
      const char c = static_cast<char>(s_[at_] | 0x20);
      if (c == 'u' && !t.isUnsigned) t.isUnsigned = true;
      else if (c == 'l' && longs < 2) ++longs;
      else fail(line_, "This is not a number. A name must not start with a digit.");
    }
    t.isLong = longs == 2;
    // Decimal ones become longer when they do not fit, the others lose the sign first.
    if (base != 10 && t.whole > INT32_MAX && t.whole <= UINT32_MAX && !t.isLong) t.isUnsigned = true;
    return t;
  }

  std::string quoted(char quote) {
    std::string text;
    for (++at_;; ++at_) {
      if (at_ >= s_.size() || s_[at_] == '\n') fail(line_, quote == '"' ? "This text has no end. It needs a \" on the same line." : "The second ' is missing.");
      const char c = s_[at_];
      if (c == quote) {
        ++at_;
        return text;
      }
      if (c == '\\') text += escaped();
      else if (c != '\r') text += c;
    }
  }

  // R"name(any text over many lines)name"
  std::string raw() {
    const std::size_t open = s_.find('(', at_);
    if (open == std::string_view::npos || open - at_ > 18 || s_.substr(at_, open - at_).find_first_of(" \n\\)") != std::string_view::npos) fail(line_, "After R\" there has to be a bracket, as in R\"(text)\"");
    const std::string close = ")" + std::string(s_.substr(at_ + 2, open - at_ - 2)) + "\"";
    const std::size_t end = s_.find(close, open);
    if (end == std::string_view::npos) fail(line_, "This text has no end. It needs a " + close);
    std::string text;
    for (const char l : s_.substr(open + 1, end - open - 1))
      if (l != '\r') text += l;
    line_ += static_cast<int>(std::count(text.begin(), text.end(), '\n'));
    at_ = end + close.size();
    return text;
  }

  // At the \ before, at the last character after.
  char escaped() {
    if (++at_ >= s_.size()) fail(line_, "This text has no end.");
    const char c = s_[at_];
    constexpr std::string_view kNames = "ntr0abfv\\'\"?";
    constexpr std::string_view kValues("\n\t\r\0\a\b\f\v\\'\"?", 12);
    if (c == 'x' || (c >= '0' && c <= '7')) {
      const int base = c == 'x' ? 16 : 8;
      const std::size_t start = c == 'x' ? at_ + 1 : at_, most = c == 'x' ? 2 : 3;
      unsigned value = 0;
      const auto end = std::from_chars(s_.data() + start, s_.data() + std::min(s_.size(), start + most), value, base).ptr;
      if (end == s_.data() + start) fail(line_, "\\x needs a number, for example \\x41");
      at_ = static_cast<std::size_t>(end - s_.data()) - 1;
      return static_cast<char>(value);
    }
    const std::size_t i = kNames.find(c);
    if (i == std::string_view::npos) fail(line_, std::string("\\") + c + " has no meaning. A backslash itself is written \\\\");
    return kValues[i];
  }

  std::string_view s_;
  std::size_t at_ = 0;
  int line_ = 1;
};

class Preprocessor {
public:
  Preprocessor(std::string_view source, const Board &board, const Files &files) : source_(source), all_(source), files_(files) {
    for (const auto &[name, text] : files) all_ += "\n" + text;
    Token one;
    one.kind = Kind::Whole;
    one.whole = 1;
    for (const std::string_view name : board.macros) macros_[std::string(name)].body = {one};
    one.whole = 10819;
    macros_["ARDUINO"].body = {one};
    // Always the same moment, at which also the clocks begin.
    one.kind = Kind::Text;
    one.text = "Jan  1 2027", macros_["__DATE__"].body = {one};
    one.text = "12:00:00", macros_["__TIME__"].body = {one};
  }

  std::vector<Token> run() {
    // What a program can use without naming a library.
    constexpr std::pair<std::string_view, std::string_view> kWithout[] = {
        {"Serial1", "HardwareSerial.h"}, {"Serial2", "HardwareSerial.h"}, {"HardwareSerial", "HardwareSerial.h"}, {"Stream", "HardwareSerial.h"}, {"shiftOut", "__shift.h"}, {"shiftIn", "__shift.h"}};
    for (const auto &[word, header] : kWithout)
      if (mentions(word)) library(header);
    for (const std::string_view word : {"strchr", "strrchr", "strstr", "strtok", "strtok_r", "strncat", "strcasecmp", "strncasecmp", "memcmp", "strtol", "strtoul", "strtod", "strtof", "itoa", "utoa", "ltoa", "dtostrf", "strlcpy"})
      if (mentions(word)) library("__text.h");
    for (const std::string_view word : {"xTask", "vTask", "ulTask", "uxTask", "pcTask", "eTask", "taskYIELD", "taskENTER", "Queue", "Semaphore", "xTimer", "TimerHandle_t", "TaskHandle_t", "BaseType_t", "TickType_t", "portMUX", "portENTER", "portMAX_DELAY", "portTICK", "portYIELD", "xPortGetCoreID", "pdMS_TO_TICKS", "configMAX_PRIORITIES"})
      if (all_.find(word) != std::string_view::npos) library("__tasks.h");
    for (const std::string_view word : {"hw_timer_t", "esp_timer", "esp_err_t"})
      if (all_.find(word) != std::string_view::npos) library("__timers.h");
    for (const std::string_view word : {"pgm_read", "_P("})
      if (all_.find(word) != std::string_view::npos) library("__flash.h");
    for (const std::string_view word : {"configTime", "configTzTime", "getLocalTime", "struct tm", "time_t", "strftime", "localtime", "gmtime", "mktime"})
      if (all_.find(word) != std::string_view::npos) library("time.h");
    for (const std::string_view word : {"esp_sleep", "esp_deep_sleep", "esp_light_sleep", "ESP_SLEEP"})
      if (all_.find(word) != std::string_view::npos) library("esp_sleep.h");
    if (mentions("Print") && mentions("Serial")) library("HardwareSerial.h"); // so that Serial is an object that can be a Print &
    for (const std::string_view word : {"std::sort", "std::swap", "std::reverse", "std::fill", "std::find", "std::count", "std::min_element", "std::max_element"})
      if (all_.find(word) != std::string_view::npos) library("std/algorithm.h");
    for (const std::string_view word : {"std::pair", "std::make_pair"})
      if (all_.find(word) != std::string_view::npos) library("std/utility.h");
    Lexer lexer(source_);
    read(lexer, false);
    for (const std::string_view ending : {".ino", ".cpp", ".c"})
      for (const auto &[name, text] : files_)
        if (name.ends_with(ending)) file(name);
    Token end;
    end.line = out_.empty() || out_.back().line == 0 ? lexer.line() : out_.back().line;
    out_.push_back(end);
    return std::move(out_);
  }

private:
  // Whether the program has this word, also if only in a comment. Not if it makes one of its own with this name.
  bool mentions(std::string_view word) const {
    bool found = false;
    for (std::size_t at = all_.find(word); at != std::string_view::npos; at = all_.find(word, at + word.size())) {
      const std::size_t end = at + word.size();
      if ((at > 0 && isWord(all_[at - 1])) || (end < all_.size() && isWord(all_[end]))) continue;
      for (const std::string_view before : {"class ", "struct ", "void ", "byte ", "uint8_t "})
        if (std::string_view(all_).substr(0, at).ends_with(before)) return false;
      found = true;
    }
    return found;
  }
  // One of the program, once.
  bool file(const std::string &name) {
    const auto it = files_.find(name);
    if (it == files_.end()) return false;
    if (!included_.insert("/" + name).second) return true;
    const std::string folder = std::exchange(folder_, name.substr(0, name.rfind('/') + 1));
    Lexer lexer(it->second, static_cast<int>(std::distance(files_.begin(), it) + 1) * kFileStep + 1);
    read(lexer, false);
    folder_ = folder;
    return true;
  }
  bool library(std::string_view name) {
    const std::optional<std::string_view> source = arduinoSource(name);
    if (!source) return false;
    if (!included_.insert(std::string(name)).second) return true;
    Lexer lexer(*source);
    read(lexer, true);
    return true;
  }

  // The program, or one of our own libraries. Their lines have the number 0, so
  // that a message names the line of the program that led there.
  void read(Lexer &lexer, bool isLibrary) {
    const std::size_t conditions = conditions_.size();
    std::vector<Token> pending; // lines without #, in which a macro can go over several
    const auto flush = [&] {
      expand(pending, out_, {}, 0);
      pending.clear();
    };
    while (!lexer.atEnd()) {
      std::vector<Token> line = lexer.nextLine();
      if (isLibrary)
        for (Token &t : line) t.line = 0;
      if (!line.empty() && line[0].is("#")) {
        flush();
        directive(line);
      } else if (active()) {
        for (Token &t : line) pending.push_back(std::move(t));
      }
    }
    flush();
    if (conditions_.size() > conditions) fail(conditions_.back().line, "This #if has no #endif.");
  }

  struct Condition {
    int line;
    bool on, done; // done: one of its branches was taken, or none can be
  };
  bool active() const { return std::all_of(conditions_.begin(), conditions_.end(), [](const Condition &c) { return c.on; }); }

  void directive(const std::vector<Token> &line) {
    if (line.size() == 1) return;
    const Token &what = line[1];
    const auto nameAfter = [&]() -> const std::string & {
      if (line.size() < 3 || line[2].kind != Kind::Name) fail(what.line, "#" + what.text + " needs a name.");
      return line[2].text;
    };
    if (what.isName("ifdef") || what.isName("ifndef") || what.isName("if")) {
      if (conditions_.size() >= kMaxNesting) fail(what.line, "Too many #if inside of each other.");
      if (!active()) return conditions_.push_back({what.line, false, true});
      const bool on = what.text == "if" ? evaluate(line) : macros_.contains(nameAfter()) == (what.text == "ifdef");
      return conditions_.push_back({what.line, on, on});
    }
    if (what.isName("elif") || what.isName("else") || what.isName("endif")) {
      if (conditions_.empty()) fail(what.line, "#" + what.text + " has no #if before it.");
      Condition last = conditions_.back();
      conditions_.pop_back();
      if (what.text == "endif") return;
      last.on = !last.done && active() && (what.text == "else" || evaluate(line));
      last.done = last.done || last.on;
      return conditions_.push_back(last);
    }
    if (!active()) return;
    if (what.isName("include")) return include(line);
    if (what.isName("define")) return define(line, nameAfter());
    if (what.isName("undef")) return void(macros_.erase(nameAfter()));
    if (what.isName("pragma")) return;
    if (what.isName("error")) fail(what.line, "The program itself ends here with #error.");
    fail(what.line, "#" + what.text + " is unknown.");
  }

  void include(const std::vector<Token> &line) {
    std::string name;
    if (line.size() >= 3 && line[2].kind == Kind::Text) name = line[2].text;
    else
      for (std::size_t i = 3; i < line.size() && !line[i].is(">"); ++i) name += line[i].text;
    if (line.size() >= 3 && line[2].kind == Kind::Text && (file(folder_ + name) || file(name))) return;
    if (library(name) || library("std/" + name + ".h")) return;
    if (std::find(std::begin(kHeaders), std::end(kHeaders), name) != std::end(kHeaders)) return;
    if (line.size() >= 3 && line[2].kind == Kind::Text && name.ends_with(".h") && !name.starts_with("Adafruit")) fail(line[0].line, "The file " + name + " was not found. It must be in the folder of the program.");
    if (name == "Servo.h") fail(line[0].line, "Servo.h does not work with an ESP32. Write #include <ESP32Servo.h>, the rest stays the same.");
    fail(line[0].line, "The library " + name + " is not available in the simulator yet.");
  }

  void define(const std::vector<Token> &line, const std::string &name) {
    Macro macro;
    std::size_t i = 3;
    if (i < line.size() && line[i].is("(") && !line[i].spaced) {
      macro.isFunction = true;
      for (++i; i < line.size() && !line[i].is(")"); ++i)
        if (line[i].kind == Kind::Name) macro.parameters.push_back(line[i].text);
        else if (!line[i].is(",")) fail(line[0].line, "The macro " + name + " cannot be understood.");
      if (i++ >= line.size()) fail(line[0].line, "The macro " + name + " needs a closing bracket.");
    }
    macro.body.assign(line.begin() + static_cast<std::ptrdiff_t>(std::min(i, line.size())), line.end());
    if (!macro.body.empty() && macro.body.back().is(";") && !macro.isFunction && macro.body.size() == 2)
      fail(line[0].line, "#define " + name + " must not end with a semicolon.");
    for (const Token &t : macro.body)
      if (t.is("#") || t.is("##")) fail(line[0].line, "# and ## inside of a macro are not supported.");
    macros_[name] = std::move(macro);
  }

  void expand(const std::vector<Token> &in, std::vector<Token> &out, const std::set<std::string> &hidden, int depth) {
    if (depth > kMaxNesting) fail(in.empty() ? 0 : in[0].line, "These macros use each other too often.");
    for (std::size_t i = 0; i < in.size(); ++i) {
      const auto it = in[i].kind == Kind::Name && !hidden.contains(in[i].text) ? macros_.find(in[i].text) : macros_.end();
      if (it == macros_.end() || (it->second.isFunction && (i + 1 >= in.size() || !in[i + 1].is("(")))) {
        out.push_back(in[i]);
        if (out.size() > kMaxTokens) fail(in[i].line, "The program is too long.");
        continue;
      }
      const Macro macro = it->second;
      const int line = in[i].line;
      std::set<std::string> inner = hidden;
      inner.insert(in[i].text);
      std::map<std::string, std::vector<Token>> given;
      if (macro.isFunction) {
        std::vector<std::vector<Token>> arguments(1);
        int open = 1;
        for (i += 2;; ++i) {
          if (i >= in.size()) fail(line, "The macro " + it->first + " needs a closing bracket.");
          if (in[i].is("(") || in[i].is("[") || in[i].is("{")) ++open;
          if ((in[i].is(")") || in[i].is("]") || in[i].is("}")) && --open == 0) break;
          if (open == 1 && in[i].is(",")) arguments.emplace_back();
          else arguments.back().push_back(in[i]);
        }
        if (arguments.size() == 1 && arguments[0].empty() && macro.parameters.empty()) arguments.clear();
        if (arguments.size() != macro.parameters.size()) fail(line, "The macro " + it->first + " needs " + std::to_string(macro.parameters.size()) + " values.");
        for (std::size_t a = 0; a < arguments.size(); ++a) expand(arguments[a], given[macro.parameters[a]], hidden, depth + 1);
      }
      std::vector<Token> body;
      for (const Token &t : macro.body) {
        const auto argument = t.kind == Kind::Name ? given.find(t.text) : given.end();
        if (argument == given.end()) body.push_back(t);
        else body.insert(body.end(), argument->second.begin(), argument->second.end());
        if (body.size() > kMaxTokens) fail(line, "The program is too long.");
      }
      for (Token &t : body) t.line = line;
      expand(body, out, inner, depth + 1);
    }
  }

  // --- The value after #if, with whole numbers only ---

  bool evaluate(const std::vector<Token> &line) {
    std::vector<Token> known;
    for (std::size_t i = 2; i < line.size(); ++i) {
      if (!line[i].isName("defined")) {
        known.push_back(line[i]);
        continue;
      }
      const bool bracket = i + 1 < line.size() && line[i + 1].is("(");
      i += bracket ? 2 : 1;
      if (i >= line.size()) fail(line[0].line, "defined needs a name.");
      Token value;
      value.kind = Kind::Whole;
      value.line = line[0].line;
      value.whole = macros_.contains(line[i].text);
      known.push_back(value);
      if (bracket) ++i;
    }
    std::vector<Token> tokens;
    expand(known, tokens, {}, 0);
    tokens.push_back({});
    std::size_t at = 0;
    const std::int64_t value = binary(tokens, at, 0, line[0].line, 0);
    if (tokens[at].kind != Kind::End) fail(line[0].line, "This #if cannot be understood.");
    return value != 0;
  }

  std::int64_t binary(const std::vector<Token> &t, std::size_t &at, int level, int line, int depth) {
    if (depth > kMaxNesting) fail(line, "This #if is too complicated.");
    static const std::vector<std::vector<std::string_view>> kLevels{{"||"}, {"&&"}, {"==", "!="}, {"<", ">", "<=", ">="}, {"+", "-"}, {"*", "/", "%"}};
    if (level == static_cast<int>(kLevels.size())) {
      if (t[at].is("!")) return ++at, !binary(t, at, level, line, depth + 1);
      if (t[at].is("-")) return ++at, static_cast<std::int64_t>(0 - static_cast<std::uint64_t>(binary(t, at, level, line, depth + 1)));
      if (t[at].is("(")) {
        const std::int64_t inner = binary(t, ++at, 0, line, depth + 1);
        if (!t[at].is(")")) fail(line, "A closing bracket is missing.");
        return ++at, inner;
      }
      if (t[at].kind == Kind::Whole) return static_cast<std::int64_t>(t[at++].whole);
      if (t[at].kind == Kind::Name) return ++at, 0; // as the standard says
      fail(line, "This #if cannot be understood.");
    }
    std::int64_t left = binary(t, at, level + 1, line, depth + 1);
    const auto &signs = kLevels[static_cast<std::size_t>(level)];
    while (t[at].kind == Kind::Sign && std::find(signs.begin(), signs.end(), t[at].text) != signs.end()) {
      const std::string sign = t[at++].text;
      const std::int64_t right = binary(t, at, level + 1, line, depth + 1);
      const auto l = static_cast<std::uint64_t>(left), r = static_cast<std::uint64_t>(right);
      if ((sign == "/" || sign == "%") && (right == 0 || right == -1)) {
        if (right == 0) fail(line, "Division by zero.");
        left = sign == "/" ? static_cast<std::int64_t>(0 - l) : 0;
        continue;
      }
      left = sign == "||" ? left || right : sign == "&&" ? left && right : sign == "==" ? left == right : sign == "!=" ? left != right
           : sign == "<" ? left < right : sign == ">" ? left > right : sign == "<=" ? left <= right : sign == ">=" ? left >= right
           : sign == "+" ? static_cast<std::int64_t>(l + r) : sign == "-" ? static_cast<std::int64_t>(l - r) : sign == "*" ? static_cast<std::int64_t>(l * r)
           : sign == "/" ? left / right : left % right;
    }
    return left;
  }

  std::string_view source_;
  std::string all_; // with the other files, to look for words
  const Files &files_;
  std::string folder_ = {}; // of the file that is read, with its /
  std::set<std::string, std::less<>> included_;
  std::map<std::string, Macro> macros_;
  std::vector<Condition> conditions_;
  std::vector<Token> out_;
};

} // namespace

std::vector<Token> tokenize(std::string_view source, const Board &board, const Files &files) { return Preprocessor(source, board, files).run(); }

std::vector<std::string> includedFiles(std::string_view source) {
  std::vector<std::string> names;
  while (!source.empty()) {
    std::string_view line = source.substr(0, source.find('\n'));
    source.remove_prefix(std::min(source.size(), line.size() + 1));
    const auto skip = [&](std::string_view word) {
      line.remove_prefix(std::min(line.size(), line.find_first_not_of(" \t")));
      const bool is = line.starts_with(word);
      if (is) line.remove_prefix(word.size());
      return is;
    };
    if (!skip("#") || !skip("include") || !skip("\"")) continue;
    if (const std::size_t end = line.find('"'); end != std::string_view::npos && end > 0) names.emplace_back(line.substr(0, end));
  }
  return names;
}

} // namespace mcu
