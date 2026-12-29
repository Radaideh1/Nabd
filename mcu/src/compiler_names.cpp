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
    if (t.kind == type.kind && t.form == type.form && t.of == type.of && t.count == type.count && t.record == type.record && t.shape == type.shape) return &t;
  return &types_.emplace_back(type);
}

const Type *Compiler::functionType(Shape shape) {
  const auto it = std::find(shapes_.begin(), shapes_.end(), shape);
  const Shape *known = it != shapes_.end() ? &*it : &shapes_.emplace_back(std::move(shape));
  return make({Type::Kind::Function, Form::None, nullptr, 0, nullptr, known});
}

const Type *Compiler::functionType(const Signature &f) {
  Shape shape{{f.result, f.isReference, f.isConstResult}};
  for (std::size_t i = 0; i < f.types.size(); ++i) {
    const TypeName &p = f.head->parameters[i].type;
    shape.parameters.push_back({f.types[i], p.isReference, p.isReference && p.isConst});
  }
  return functionType(std::move(shape));
}

bool Compiler::fits(const Shape &from, const Shape &to) {
  const auto same = [](const Shape::Parameter &a, const Shape::Parameter &b, bool isResult) {
    if (a.isReference != b.isReference) return false;
    if (a.type == b.type) return true;
    // Each whole number is the same on the stack. The function takes what it needs of it.
    return !a.isReference && !isResult && a.type->isWhole() && b.type->isWhole();
  };
  if (from.parameters.size() != to.parameters.size() || !same(from.result, to.result, true)) return false;
  for (std::size_t i = 0; i < from.parameters.size(); ++i)
    if (!same(from.parameters[i], to.parameters[i], false)) return false;
  return true;
}

TypeName Compiler::nameOf(const Type *type, int line) {
  TypeName name;
  switch (type->kind) {
  case Type::Kind::Void: name.name = "void"; break;
  case Type::Kind::Text: name.name = "String"; break;
  case Type::Kind::Record: name.name = type->record->name; break;
  case Type::Kind::Pointer:
    if (type->of->kind == Type::Kind::Array) fail(line, "A pointer to an array cannot be used with a template in the simulator.");
    name = nameOf(type->of, line);
    ++name.pointers;
    break;
  case Type::Kind::Array:
    if (type->of->kind == Type::Kind::Array) fail(line, "An array of arrays cannot be used with a template in the simulator.");
    name = nameOf(type->of, line);
    name.array = type->count;
    break;
  case Type::Kind::Function: {
    const auto inner = [&](const Shape::Parameter &p) {
      TypeName n = nameOf(p.type, line);
      n.isReference = p.isReference, n.isConst = p.isConst;
      return n;
    };
    auto shape = std::make_shared<FunctionShape>();
    shape->result = inner(type->shape->result);
    for (const Shape::Parameter &p : type->shape->parameters) shape->parameters.push_back(inner(p));
    shape->holds = type->shape->holds;
    name.function = std::move(shape);
    break;
  }
  case Type::Kind::Simple:
    switch (type->form) {
    case Form::Bool: name.name = "bool"; break;
    case Form::Char: name.name = "char"; break;
    case Form::I8: name.name = "signed char"; break;
    case Form::U8: name.name = "unsigned char"; break;
    case Form::I16: name.name = "short"; break;
    case Form::U16: name.name = "unsigned short"; break;
    case Form::U32: name.name = "unsigned int"; break;
    case Form::I64: name.name = "long long"; break;
    case Form::U64: name.name = "unsigned long long"; break;
    case Form::F32: name.name = "float"; break;
    case Form::F64: name.name = "double"; break;
    default: name.name = "int"; break;
    }
  }
  return name;
}

const Type *Compiler::resolve(const TypeName &name, int line) {
  static const std::map<std::string, Form, std::less<>> kForms{{"bool", Form::Bool}, {"char", Form::Char}, {"signed char", Form::I8}, {"unsigned char", Form::U8}, {"short", Form::I16}, {"unsigned short", Form::U16},
                                                               {"int", Form::I32}, {"unsigned int", Form::U32}, {"long long", Form::I64}, {"unsigned long long", Form::U64}, {"float", Form::F32}, {"double", Form::F64}};
  const Type *type = nullptr;
  if (name.function) {
    const auto inner = [&](const TypeName &n) {
      const Type *t = resolve(n, line);
      if (t->kind == Type::Kind::Array) t = pointerTo(t->of);
      return Shape::Parameter{t, n.isReference, n.isReference && n.isConst};
    };
    Shape shape{inner(name.function->result), {}, name.function->holds};
    for (const TypeName &p : name.function->parameters) shape.parameters.push_back(inner(p));
    type = functionType(std::move(shape));
  } else if (const auto it = kForms.find(name.name); it != kForms.end()) type = simple(it->second);
  else if (name.name == "String") type = text();
  else if (name.name == "void") type = nothing();
  else if (const auto r = records_.find(name.name); r != records_.end()) type = recordType(&r->second);
  else if (enums_.contains(name.name)) type = whole();
  else if (tree_.announced.contains(name.name)) { // a pointer to it is possible already
    Record &later = records_[name.name];
    later.name = name.name;
    type = recordType(&later);
  }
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
  case Type::Kind::Record:
    if (!t->record->source) return "a function with variables";
    return "a " + t->record->name;
  case Type::Kind::Function: return "a function";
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
  if (c_.scopes.empty() && functions_.contains(name)) fail(line, name + " is already the name of a function.");
  if (!(c_.scopes.empty() ? globals_ : c_.scopes.back()).emplace(name, std::move(symbol)).second) fail(line, "The name " + name + " is used twice here.");
}

const Symbol *Compiler::findStatic(const std::string &name) const {
  if (const auto it = globals_.find(name); it != globals_.end()) return &it->second;
  const std::string owner = ownerOf(name);
  if (owner.empty()) return nullptr;
  const std::string last = shortName(name);
  if (const Record *r = recordOf(owner))
    for (r = r->parent(); r; r = r->parent())
      if (const auto it = globals_.find(r->name + "::" + last); it != globals_.end()) return &it->second;
  return nullptr;
}

const Record *Compiler::recordOf(const std::string &name) const {
  const auto it = records_.find(name);
  return it == records_.end() ? nullptr : &it->second;
}

// Of the function around it: a variable must be named in the [ ], the rest is just there.
const Symbol *Compiler::findIn(const Closure &c, const std::string &name) const {
  if (const auto it = c.names.find(name); it != c.names.end()) return &it->second;
  const Symbol *const s = c.around ? findLocal(*c.around, name) : nullptr;
  if (!s) return nullptr;
  Symbol own = *s;
  if (!s->constant && !(s->isStatic && !s->isReference)) {
    if (!c.source->all && !c.source->allByReference) fail(c_.line, name + " belongs to the function around this one. Write it into the brackets: [" + name + "] for its value now, or [&" + name + "] for the variable itself.");
    own.isCaptured = true, own.isStatic = false;
    own.isReference = c.source->allByReference;
    if (!own.isReference && !c.source->isMutable) own.isConst = true;
    const std::uint32_t size = own.isReference ? 4 : own.type->size(), a = own.isReference ? 4 : own.type->alignment();
    Record &r = *c.record;
    own.address = (r.size + a - 1) / a * a;
    r.size = checkedSize(std::uint64_t{own.address} + size, c_.line);
    r.alignment = std::max(r.alignment, a);
    r.fields.push_back({name, s->type, own.address, nullptr});
  }
  return &c.names.emplace(name, own).first->second;
}

const Symbol *Compiler::findLocal(const Context &c, const std::string &name) const {
  for (std::size_t i = c.scopes.size(); i-- > 0;)
    if (const auto it = c.scopes[i].find(name); it != c.scopes[i].end()) return &it->second;
  return c.closure ? findIn(*c.closure, name) : nullptr;
}

const Symbol *Compiler::find(const std::string &name) const {
  if (const Symbol *s = findLocal(c_, name)) return s;
  for (const Record *r = c_.owner; r; r = r->parent()) {
    if (const auto it = r->members.find(name); it != r->members.end()) return &it->second;
    if (const auto it = globals_.find(r->name + "::" + name); it != globals_.end()) return &it->second;
  }
  return findStatic(name);
}

const std::vector<Signature> *Compiler::methods(const Record *r, const std::string &name) const {
  for (; r; r = r->parent()) {
    if (const auto it = functions_.find(r->name + "::" + name); it != functions_.end() && !it->second.empty()) return &it->second;
    if (r->members.contains(name)) return nullptr;
  }
  return nullptr;
}

std::string Compiler::methodPattern(const Record *r, const std::string &name) const {
  for (; r; r = r->parent())
    if (const std::string full = r->name + "::" + name; source_.patterns(full)) return full;
  return {};
}

bool Compiler::isFunctionName(const Expression &e) const {
  if (e.kind == EKind::Unary && e.text == "&") return isFunctionName(*e.parts[0]);
  return e.kind == EKind::Name && (functions_.contains(e.text) || source_.patterns(e.text)) && !find(e.text);
}

void Compiler::checkAccess(bool isPrivate, bool isProtected, const Record *owner, const std::string &name, int line) const {
  if (!isPrivate && !isProtected) return;
  if (c_.owner == owner || (c_.owner && c_.owner->name.starts_with(owner->name + "::"))) return;
  if (isProtected && c_.owner && c_.owner->stepsTo(owner) >= 0) return;
  if (owner->source)
    for (const std::string &f : owner->source->friends)
      if ((c_.owner && (shortName(c_.owner->name) == f || (c_.owner->source && c_.owner->source->pattern == f))) || (!c_.owner && (c_.name == f || c_.name.starts_with(f + "<")))) return;
  fail(line, name + (isPrivate ? " is private: only the functions of " + owner->name + " can use it." : " is protected: only the functions of " + owner->name + " and of the classes made from it can use it."));
}

void Compiler::unknown(const std::string &name, int line) const {
  if (const std::string_view header = headerOf(name); !header.empty()) fail(line, name + " needs its library. Write at the top: #include <" + std::string(header) + ">");
  for (const char *later : {"hallRead", "esp_deep_sleep_start"})
    if (name == later) fail(line, name + " is not available in the simulator yet.");
  if (name == "Serial2") fail(line, "The " + std::string(board_.name) + " has no Serial2. Use Serial1 with any two pins: Serial1.begin(9600, SERIAL_8N1, rx, tx);");
  std::string best;
  std::size_t least = name.size() < 4 ? 1 : 2;
  const auto compare = [&](std::string_view other) {
    if (other.find("::") != std::string_view::npos || other.find('.') != std::string_view::npos || other.starts_with("operator")) return;
    if (const std::size_t d = apart(name, other); d < least || (d == least && best.empty())) least = d, best = other;
  };
  for (const char *f : {"pinMode", "digitalWrite", "digitalRead", "analogRead", "analogWrite", "delay", "delayMicroseconds", "millis", "micros", "tone", "noTone", "map", "constrain", "random", "Serial", "HIGH", "LOW", "INPUT", "OUTPUT", "INPUT_PULLUP",
                        "INPUT_PULLDOWN", "LED_BUILTIN", "true", "false", "attachInterrupt", "digitalPinToInterrupt", "ledcSetup", "ledcAttachPin", "ledcWrite", "ledcAttach", "dacWrite", "pulseIn"})
    compare(f);
  for (const auto &scope : c_.scopes)
    for (const auto &entry : scope) compare(entry.first);
  for (const auto &entry : globals_) compare(entry.first);
  for (const Record *r = c_.owner; r; r = r->parent())
    for (const auto &entry : r->members) compare(entry.first);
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
  return constantOf(e, [this](const std::string &name) { return named(name); });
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
