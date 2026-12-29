// SPDX-License-Identifier: GPL-3.0-or-later
#include "compiler.h"
#include "arduino.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <numbers>
#include <memory>
#include <optional>
#include <set>
#include <utility>

namespace mcu::translation {

std::size_t apart(std::string_view a, std::string_view b) {
  std::vector<std::size_t> row(b.size() + 1);
  for (std::size_t i = 0; i <= b.size(); ++i) row[i] = i;
  for (std::size_t i = 1; i <= a.size(); ++i) {
    std::size_t corner = row[0]++;
    for (std::size_t j = 1; j <= b.size(); ++j) corner = std::exchange(row[j], std::min({row[j] + 1, row[j - 1] + 1, corner + ((a[i - 1] | 0x20) == (b[j - 1] | 0x20) ? 0U : 1U)}));
  }
  return row.back();
}

const Type *Compiler::make(Type type) {
  for (const Type &t : types_)
    if (t.kind == type.kind && t.form == type.form && t.of == type.of && t.count == type.count && t.record == type.record) return &t;
  return &types_.emplace_back(type);
}

const Type *Compiler::resolve(const TypeName &name, int line) {
  static const std::map<std::string, Form, std::less<>> kForms{{"bool", Form::Bool}, {"char", Form::Char}, {"signed char", Form::I8}, {"unsigned char", Form::U8}, {"short", Form::I16}, {"unsigned short", Form::U16},
                                                               {"int", Form::I32}, {"unsigned int", Form::U32}, {"long long", Form::I64}, {"unsigned long long", Form::U64}, {"float", Form::F32}, {"double", Form::F64}};
  const Type *type = nullptr;
  if (const auto it = kForms.find(name.name); it != kForms.end()) type = simple(it->second);
  else if (name.name == "String") type = text();
  else if (name.name == "void") type = nothing();
  else if (const auto r = records_.find(name.name); r != records_.end()) type = make({Type::Kind::Record, Form::None, nullptr, 0, &r->second});
  else if (enums_.contains(name.name)) type = whole();
  else fail(line, name.name == "auto" ? "auto is only possible for a variable with a value." : "The type " + name.name + " is unknown here.");
  for (int i = 0; i < name.pointers; ++i) type = pointerTo(type);
  if (name.array > 0) type = make({Type::Kind::Array, Form::None, type, name.array});
  return type;
}

std::string Compiler::shown(const Type *t) {
  switch (t->kind) {
  case Type::Kind::Void: return "nothing";
  case Type::Kind::Text: return "a String";
  case Type::Kind::Pointer: return isLetters(t) ? "a text" : "a pointer";
  case Type::Kind::Array: return "an array";
  case Type::Kind::Record: return "a " + t->record->name;
  case Type::Kind::Simple: break;
  }
  return "a number";
}

const Signature *Compiler::plain(const std::string &name) const {
  const auto it = functions_.find(name);
  if (it == functions_.end()) return nullptr;
  const auto f = std::find_if(it->second.begin(), it->second.end(), [](const Signature &s) { return s.types.empty() && !s.hasThis(); });
  return f == it->second.end() ? nullptr : &*f;
}

void Compiler::add(const std::string &name, Symbol symbol, int line) {
  if (scopes_.size() == 1 && functions_.contains(name)) fail(line, name + " is already the name of a function.");
  if (!scopes_.back().emplace(name, std::move(symbol)).second) fail(line, "The name " + name + " is used twice here.");
}

const Symbol *Compiler::find(const std::string &name) const {
  for (std::size_t i = scopes_.size(); i-- > 1;)
    if (const auto it = scopes_[i].find(name); it != scopes_[i].end()) return &it->second;
  if (owner_) {
    if (const auto it = owner_->members.find(name); it != owner_->members.end()) return &it->second;
    if (const auto it = scopes_[0].find(owner_->name + "::" + name); it != scopes_[0].end()) return &it->second;
  }
  const auto it = scopes_[0].find(name);
  return it == scopes_[0].end() ? nullptr : &it->second;
}

void Compiler::unknown(const std::string &name, int line) const {
  if (const std::string_view header = headerOf(name); !header.empty()) fail(line, name + " needs its library. Write at the top: #include <" + std::string(header) + ">");
  for (const char *later : {"WiFi", "WiFiClient", "WebServer", "EEPROM", "Preferences", "HTTPClient", "PubSubClient", "touchRead", "hallRead", "xTaskCreate", "malloc", "free", "esp_deep_sleep_start"})
    if (name == later) fail(line, name + " is not available in the simulator yet.");
  if (name == "Serial2") fail(line, "The " + std::string(board_.name) + " has no Serial2. Use Serial1 with any two pins: Serial1.begin(9600, SERIAL_8N1, rx, tx);");
  std::string best;
  std::size_t least = name.size() < 4 ? 1 : 2;
  const auto compare = [&](std::string_view other) {
    if (other.find("::") != std::string_view::npos) return;
    if (const std::size_t d = apart(name, other); d < least || (d == least && best.empty())) least = d, best = other;
  };
  for (const char *f : {"pinMode", "digitalWrite", "digitalRead", "analogRead", "analogWrite", "delay", "delayMicroseconds", "millis", "micros", "tone", "noTone", "map", "constrain", "random", "Serial", "HIGH", "LOW", "INPUT", "OUTPUT", "INPUT_PULLUP",
                        "INPUT_PULLDOWN", "LED_BUILTIN", "true", "false", "attachInterrupt", "digitalPinToInterrupt", "ledcSetup", "ledcAttachPin", "ledcWrite", "ledcAttach", "dacWrite", "pulseIn"})
    compare(f);
  for (const auto &scope : scopes_)
    for (const auto &entry : scope) compare(entry.first);
  if (owner_)
    for (const auto &entry : owner_->members) compare(entry.first);
  for (const auto &entry : functions_) compare(entry.first);
  fail(line, name + " is unknown here." + (best.empty() ? " Is it written correctly, and is it made before this line?" : " Do you mean " + best + "?"));
}

std::int64_t Compiler::fit(std::int64_t v, Form form) {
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

std::optional<std::int64_t> Compiler::named(const std::string &name) const {
  if (const Symbol *s = find(name)) return s->constant;
  if (const auto it = early_.find(name); it != early_.end()) return it->second;
  for (const Constant &c : board_.constants)
    if (c.name == name) return c.value;
  if (const Constant *c = findConstant(name)) return c->value;
  if (name.starts_with("GPIO_NUM_") && name.size() <= 11 && name.size() > 9 && std::all_of(name.begin() + 9, name.end(), [](char c) { return c >= '0' && c <= '9'; })) return std::stoi(name.substr(9));
  if (name.size() >= 2 && name.size() <= 9 && name[0] == 'B' && name.find_first_not_of("01", 1) == std::string::npos) { // B1010
    std::int64_t v = 0;
    for (const char c : name.substr(1)) v = v * 2 + (c - '0');
    return v;
  }
  return std::nullopt;
}

std::optional<std::int64_t> Compiler::constant(const Expression &e) const {
  const auto part = [&](std::size_t i) { return constant(*e.parts[i]); };
  switch (e.kind) {
  case EKind::Whole: return e.isLong || e.whole > UINT32_MAX ? std::nullopt : std::optional(static_cast<std::int64_t>(e.whole));
  case EKind::Character: return static_cast<std::int64_t>(e.whole);
  case EKind::Name: return named(e.text);
  case EKind::Unary: {
    const auto v = part(0);
    if (!v) return v;
    return e.text == "-" ? std::optional(fit(-*v, Form::I32)) : e.text == "+" ? v : e.text == "~" ? std::optional(fit(~*v, Form::I32)) : e.text == "!" ? std::optional<std::int64_t>(*v == 0) : std::nullopt;
  }
  case EKind::Binary: {
    const auto a = part(0), b = part(1);
    if (!a || !b) return std::nullopt;
    const std::string &s = e.text;
    if ((s == "/" || s == "%") && *b == 0) return std::nullopt;
    if ((s == "<<" || s == ">>") && (*b < 0 || *b > 31)) return std::nullopt;
    const std::int64_t v = s == "+" ? *a + *b : s == "-" ? *a - *b : s == "*" ? *a * *b : s == "/" ? *a / *b : s == "%" ? *a % *b : s == "<<" ? *a << *b : s == ">>" ? *a >> *b
                         : s == "&" ? *a & *b : s == "|" ? *a | *b : s == "^" ? *a ^ *b : s == "==" ? *a == *b : s == "!=" ? *a != *b : s == "<" ? *a < *b : s == ">" ? *a > *b
                         : s == "<=" ? *a <= *b : s == ">=" ? *a >= *b : s == "&&" ? *a && *b : *a || *b;
    // A larger one would need the rules for its type.
    return v >= INT32_MIN && v <= INT32_MAX ? std::optional(v) : std::nullopt;
  }
  default: return std::nullopt;
  }
}

std::int64_t Compiler::wholeConstant(const Expression &e, const std::string &what) const {
  const auto v = constant(e);
  if (!v) fail(e.line, what + " must be a whole number that is known before the program runs.");
  return *v;
}

std::uint32_t Compiler::checkedSize(std::uint64_t bytes, int line) const {
  if (bytes > kMaxStatic) fail(line, "This needs more memory than the board has.");
  return static_cast<std::uint32_t>(bytes);
}

const Type *Compiler::sized(const Variable &v, const Type *type) {
  for (std::size_t i = v.sizes.size(); i-- > 0;) {
    std::int64_t count = 0;
    if (v.sizes[i]) {
      count = wholeConstant(*v.sizes[i], "The size of " + v.name);
      if (count < 1) fail(v.line, "The array " + v.name + " needs a size of at least 1.");
    } else {
      if (i > 0 || !v.start) fail(v.line, "The array " + v.name + " needs a size, for example " + v.name + "[10].");
      if (v.start->kind == EKind::List) count = static_cast<std::int64_t>(v.start->parts.size());
      else if (v.start->kind == EKind::Text) count = static_cast<std::int64_t>(v.start->text.size()) + 1;
      if (count < 1) fail(v.line, "The array " + v.name + " needs at least one value.");
    }
    if (type->kind == Type::Kind::Void) fail(v.line, "An array cannot be void.");
    checkedSize(static_cast<std::uint64_t>(count) * std::max(1U, type->size()), v.line);
    if (count > kMaxStatic) checkedSize(UINT64_MAX, v.line);
    type = make({Type::Kind::Array, Form::None, type, static_cast<std::uint32_t>(count)});
  }
  return type;
}

} // namespace mcu::translation
