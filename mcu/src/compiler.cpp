// SPDX-License-Identifier: GPL-3.0-or-later
#include "arduino.h"
#include "ast.h"
#include "code.h"
#include "lexer.h"
#include "library.h"
#include "parser.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <numbers>
#include <memory>
#include <optional>
#include <set>
#include <utility>

namespace mcu {
namespace {

using EKind = Expression::Kind;
using SKind = Statement::Kind;

constexpr std::size_t kMaxCode = 2'000'000;

struct Record;
struct Type {
  enum class Kind : std::uint8_t { Void, Simple, Text, Pointer, Array, Record } kind;
  Form form = Form::None; // of Simple
  const Type *of = nullptr;
  std::uint32_t count = 0;
  const Record *record = nullptr;

  std::uint32_t size() const;
  std::uint32_t alignment() const;
  Form memoryForm() const { return kind == Kind::Simple ? form : kind == Kind::Text ? Form::Text : kind == Kind::Pointer ? Form::Address : Form::None; }
  bool isWhole() const { return kind == Kind::Simple && !isReal(form); }
  bool isNumber() const { return kind == Kind::Simple; }
  bool isRecord() const { return kind == Kind::Record; }
  bool holdsText() const;
};
struct Symbol {
  const Type *type = nullptr;
  bool isStatic = false;    // in memory for all of the time, else in the frame
  bool isReference = false; // the memory holds an address
  bool isConst = false;
  std::uint32_t address = 0;
  std::optional<std::int64_t> constant = {};
  // Of a class: a field lies at `address` in each object.
  bool isField = false, isPrivate = false;
  const Record *owner = nullptr;
};
struct Record {
  std::string name = {};
  struct Field {
    std::string name;
    const Type *type;
    std::uint32_t offset;
    const Variable *source;
  };
  std::vector<Field> fields = {};
  std::map<std::string, Symbol, std::less<>> members = {}; // the same fields by their names
  std::uint32_t size = 0, alignment = 1;
  bool isComplete = false;
  bool hasConstructor = false;
  bool mustStart = false;    // a new one is not only made of zeros
  std::uint32_t starter = 0; // the function that starts one without a constructor
};

std::uint32_t Type::size() const {
  switch (kind) {
  case Kind::Array: return of->size() * count;
  case Kind::Record: return record->size;
  default: return sizeOf(memoryForm());
  }
}
std::uint32_t Type::alignment() const { return kind == Kind::Array ? of->alignment() : kind == Kind::Record ? record->alignment : std::max(1U, size()); }
bool Type::holdsText() const {
  return kind == Kind::Text || (kind == Kind::Array && of->holdsText()) ||
         (kind == Kind::Record && std::any_of(record->fields.begin(), record->fields.end(), [](const Record::Field &f) { return f.type->holdsText(); }));
}

// Where the result of an expression is.
struct Value {
  enum class Where : std::uint8_t {
    Stack,      // the value itself
    Place,      // its address is on the stack
    Local, Static, // at `address`, nothing is on the stack
    Member,     // of the object whose function this is, `address` behind its start; nothing is on the stack
    Letter,     // of a String: the address of the String and the index are on the stack
  };
  const Type *type;
  Where where = Where::Stack;
  std::uint32_t address = 0;
  bool isConst = false;
};

struct Signature {
  int line;
  const Type *result;
  std::vector<const Type *> types = {};
  const Function *function; // the one with a body, if there is one
  std::uint32_t number;
  const Function *head; // with the values for parameters that are left out
  const Record *owner = nullptr;
  bool isStatic = false, isPrivate = false;
  bool hasThis() const { return owner && !isStatic; }
};

// The numbers of the letters that have to be changed from one word to the other.
std::size_t apart(std::string_view a, std::string_view b) {
  std::vector<std::size_t> row(b.size() + 1);
  for (std::size_t i = 0; i <= b.size(); ++i) row[i] = i;
  for (std::size_t i = 1; i <= a.size(); ++i) {
    std::size_t corner = row[0]++;
    for (std::size_t j = 1; j <= b.size(); ++j) corner = std::exchange(row[j], std::min({row[j] + 1, row[j - 1] + 1, corner + ((a[i - 1] | 0x20) == (b[j - 1] | 0x20) ? 0U : 1U)}));
  }
  return row.back();
}

class Compiler {
public:
  Compiler(const Tree &tree, const Board &board) : tree_(tree), board_(board), program_(std::make_shared<Program>()) {}

  std::shared_ptr<const Program> run() {
    program_->memory.assign(8, 0); // the empty text, which nobody can change
    scopes_.emplace_back();
    collect();
    const Signature *setup = plain("setup"), *loop = plain("loop");
    if (!setup || !setup->function) fail(0, "The program has no function setup(). It needs: void setup() { }");
    if (!loop || !loop->function) fail(0, "The program has no function loop(). It needs: void loop() { }");

    begin(0);
    for (const auto &[owner, v] : staticFields_) {
      owner_ = owner;
      const Symbol s = scopes_[0].at(owner->name + "::" + v->name);
      line_ = v->line;
      if (v->start) fill({s.type, Value::Where::Static, s.address}, *v->start);
      else init({s.type, Value::Where::Static, s.address}, v->line);
    }
    owner_ = nullptr;
    for (const Tree::Item &item : tree_.items)
      if (item.kind == Tree::Item::Kind::Variable) global(tree_.variables[item.index]);
    emit(Op::Call, 0, Form::None, static_cast<std::int32_t>(setup->number));
    const std::size_t again = here();
    emit(Op::Call, 0, Form::None, static_cast<std::int32_t>(loop->number));
    emit(Op::Repeat, 0);
    jumpTo(emit(Op::Jump, 0), again);
    finish();
    for (const auto &[name, all] : functions_)
      for (const Signature &f : all)
        if (f.function) function(f);
    for (const auto &[name, r] : records_)
      if (r.starter != 0) starter(r);
    for (const auto &[name, all] : functions_)
      for (const Signature &f : all)
        if (!f.function && used_.contains(f.number)) fail(f.line, "The function " + name + " is announced, but it is written nowhere.");
    // Texts come last, in a part that cannot be changed.
    align(program_->memory, 4);
    program_->firstText = kFirstAddress + static_cast<std::uint32_t>(program_->memory.size());
    for (const auto &[text, uses] : texts_) {
      const std::uint32_t address = kFirstAddress + static_cast<std::uint32_t>(program_->memory.size());
      program_->memory.insert(program_->memory.end(), text.begin(), text.end());
      program_->memory.push_back(0);
      for (const std::size_t use : uses) program_->code[use].value = static_cast<std::int32_t>(address);
    }
    align(program_->memory, 8);
    compact();
    if (program_->memory.size() > kMaxStatic) fail(0, "The variables and texts of this program need more memory than the board has.");
    return program_;
  }

private:
  // Removes the places where nothing had to be converted.
  void compact() {
    std::vector<std::uint32_t> moved(program_->code.size() + 1);
    std::uint32_t next = 0;
    for (std::size_t i = 0; i < program_->code.size(); ++i) {
      moved[i] = next;
      if (program_->code[i].op == Op::Fit && program_->code[i].form == Form::I64) continue;
      program_->code[next] = program_->code[i];
      program_->lines[next++] = program_->lines[i];
    }
    moved.back() = next;
    program_->code.resize(next), program_->lines.resize(next);
    for (Instruction &i : program_->code)
      if (i.op == Op::Jump || i.op == Op::JumpIfZero || i.op == Op::JumpIfNot) i.value = static_cast<std::int32_t>(moved[static_cast<std::size_t>(i.value)]);
    for (Procedure &p : program_->procedures) p.start = moved[p.start];
  }

  static void align(std::vector<std::uint8_t> &memory, std::size_t to) { memory.resize((memory.size() + to - 1) / to * to); }

  // --- Types ---

  const Type *make(Type type) {
    for (const Type &t : types_)
      if (t.kind == type.kind && t.form == type.form && t.of == type.of && t.count == type.count && t.record == type.record) return &t;
    return &types_.emplace_back(type);
  }
  const Type *simple(Form form) { return make({Type::Kind::Simple, form}); }
  const Type *whole() { return simple(Form::I32); }
  const Type *text() { return make({Type::Kind::Text}); }
  const Type *nothing() { return make({Type::Kind::Void}); }
  const Type *pointerTo(const Type *of) { return make({Type::Kind::Pointer, Form::None, of}); }
  const Type *letters() { return pointerTo(simple(Form::Char)); }
  static bool isLetters(const Type *t) { return t->kind == Type::Kind::Pointer && t->of->kind == Type::Kind::Simple && t->of->form == Form::Char; }

  const Type *resolve(const TypeName &name, int line) {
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

  static std::string shown(const Type *t) {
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

  // --- Names ---

  void collect() {
    for (const Tree::Item &item : tree_.items) {
      switch (item.kind) {
      case Tree::Item::Kind::Structure: structure(tree_.structures[item.index]); break;
      case Tree::Item::Kind::Enumeration: enumeration(tree_.enumerations[item.index]); break;
      case Tree::Item::Kind::Function: announce(tree_.functions[item.index]); break;
      case Tree::Item::Kind::Variable: { // so that #define-like numbers can be sizes in a struct
        const Variable &v = tree_.variables[item.index];
        if (v.type.isConst && v.sizes.empty() && v.start && v.type.pointers == 0 && !v.type.isReference)
          if (const auto it = scopes_[0].find(v.name); it == scopes_[0].end())
            if (const auto number = constant(*v.start)) early_[v.name] = *number;
        break;
      }
      }
    }
    early_.clear();
  }

  void structure(const Structure &s) {
    Record &r = records_[s.name]; // a pointer to it can be one of its fields
    r.name = s.name;
    r.hasConstructor = r.mustStart = s.hasConstructor;
    owner_ = &r;
    for (const Variable &v : s.fields) {
      line_ = v.line;
      const Type *type = sized(v, resolve(v.type, v.line));
      if (type->kind == Type::Kind::Void || v.type.isReference) fail(v.line, "The field " + v.name + " cannot have this type.");
      const Type *inside = type;
      while (inside->kind == Type::Kind::Array) inside = inside->of;
      if (inside->isRecord() && !inside->record->isComplete) fail(v.line, "The field " + v.name + " cannot be of the type that it belongs to. A pointer to it can.");
      if (r.members.contains(v.name) || scopes_[0].contains(s.name + "::" + v.name)) fail(v.line, "The field " + v.name + " exists twice.");
      Symbol symbol;
      symbol.type = type;
      symbol.isConst = v.type.isConst && v.type.pointers == 0;
      symbol.isPrivate = v.isPrivate;
      symbol.owner = &r;
      if (v.isStatic) {
        symbol.isStatic = true;
        findConstantOf(v, symbol);
        if (!symbol.constant) {
          symbol.address = reserveStatic(type);
          staticFields_.emplace_back(&r, &v);
        }
        scopes_[0].emplace(s.name + "::" + v.name, symbol);
        continue;
      }
      const std::uint32_t a = type->alignment();
      const std::uint32_t offset = (r.size + a - 1) / a * a;
      symbol.isField = true;
      symbol.address = offset;
      r.members.emplace(v.name, symbol);
      r.fields.push_back({v.name, type, offset, &v});
      r.size = checkedSize(std::uint64_t{offset} + type->size(), v.line);
      r.alignment = std::max(r.alignment, a);
      if (v.start || (inside->isRecord() && inside->record->mustStart)) r.mustStart = true;
    }
    owner_ = nullptr;
    r.size = std::max(1U, (r.size + r.alignment - 1) / r.alignment * r.alignment);
    r.isComplete = true;
    if (r.mustStart && !r.hasConstructor) r.starter = ++numbers_;
  }

  void enumeration(const Enumeration &e) {
    const std::string owner = e.owner.empty() ? "" : e.owner + "::";
    if (!e.name.empty()) enums_.insert(e.name), enums_.insert(owner + e.name);
    std::int64_t next = 0;
    std::map<std::string, std::int64_t> own; // B = A + 1
    for (const auto &[name, value] : e.values) {
      if (value) {
        std::swap(own, early_);
        for (const auto &entry : own) early_.insert(entry);
        next = wholeConstant(*value, "The value of " + name);
        std::swap(own, early_);
      }
      Symbol s;
      s.type = whole();
      s.isConst = true;
      s.constant = fit(next, Form::I32);
      own[name] = *s.constant;
      if (!e.isClass) add(owner + name, s, e.line);
      if (!e.name.empty()) scopes_[0][owner + e.name + "::" + name] = s;
      if (next < INT64_MAX) ++next;
    }
  }

  void announce(const Function &f) {
    const std::string name = f.owner.empty() ? f.name : f.owner + "::" + f.name;
    const auto r = records_.find(f.owner);
    Signature s{f.line, f.isConstructor() ? nothing() : resolve(f.result, f.line), {}, f.body ? &f : nullptr, 0, &f, r == records_.end() ? nullptr : &r->second, f.isStatic, f.isPrivate};
    if (f.result.isReference) fail(f.line, "A function that returns a reference is not supported in the simulator yet.");
    if (s.result->kind == Type::Kind::Array) fail(f.line, "A function cannot return an array.");
    for (const Variable &p : f.parameters) {
      const Type *type = resolve(p.type, p.line);
      s.types.push_back(type->kind == Type::Kind::Array ? pointerTo(type->of) : type);
      if (type->kind == Type::Kind::Void) fail(p.line, "A parameter cannot be void.");
    }
    if (f.owner.empty() && findFunction(f.name)) fail(f.line, "The name " + f.name + " belongs to a function of Arduino. Choose another one.");
    if (s.owner && (s.owner->members.contains(f.name) || scopes_[0].contains(name))) fail(f.line, "The class " + f.owner + " has a field and a function with the name " + f.name + ".");
    std::vector<Signature> &all = functions_[name];
    const auto old = std::find_if(all.begin(), all.end(), [&](const Signature &o) { return o.types == s.types; });
    if (old == all.end()) {
      if (!f.owner.empty() && !f.isInside) fail(f.line, (f.isConstructor() ? "The class " + f.owner + " has no constructor with these parameters." : "The class " + f.owner + " has no function " + f.name + " with these parameters.") + " It must be announced inside of the class.");
      s.number = ++numbers_;
      return all.push_back(std::move(s));
    }
    if (old->result != s.result) fail(f.line, "Two functions have the name " + f.name + " and the same parameters, but another result.");
    if (old->function && s.function) fail(f.line, "The function " + f.name + " is written twice" + (old->line > 0 ? ", first on line " + std::to_string(old->line) : "") + ".");
    if (s.function) old->function = s.function, old->line = f.line;
    if (std::any_of(f.parameters.begin(), f.parameters.end(), [](const Variable &p) { return p.start != nullptr; })) old->head = &f;
  }

  // The one without parameters, or null.
  const Signature *plain(const std::string &name) const {
    const auto it = functions_.find(name);
    if (it == functions_.end()) return nullptr;
    const auto f = std::find_if(it->second.begin(), it->second.end(), [](const Signature &s) { return s.types.empty() && !s.hasThis(); });
    return f == it->second.end() ? nullptr : &*f;
  }

  void add(const std::string &name, Symbol symbol, int line) {
    if (scopes_.size() == 1 && functions_.contains(name)) fail(line, name + " is already the name of a function.");
    if (!scopes_.back().emplace(name, std::move(symbol)).second) fail(line, "The name " + name + " is used twice here.");
  }
  // What is nearer hides the rest: variables of the function, then the class, then the program.
  const Symbol *find(const std::string &name) const {
    for (std::size_t i = scopes_.size(); i-- > 1;)
      if (const auto it = scopes_[i].find(name); it != scopes_[i].end()) return &it->second;
    if (owner_) {
      if (const auto it = owner_->members.find(name); it != owner_->members.end()) return &it->second;
      if (const auto it = scopes_[0].find(owner_->name + "::" + name); it != scopes_[0].end()) return &it->second;
    }
    const auto it = scopes_[0].find(name);
    return it == scopes_[0].end() ? nullptr : &it->second;
  }

  [[noreturn]] void unknown(const std::string &name, int line) const {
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

  // --- Numbers that are known now ---

  static std::int64_t fit(std::int64_t v, Form form) {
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

  std::optional<std::int64_t> named(const std::string &name) const {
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

  // Only of whole numbers with 32 bits, which is enough for sizes and cases.
  std::optional<std::int64_t> constant(const Expression &e) const {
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
  std::int64_t wholeConstant(const Expression &e, const std::string &what) const {
    const auto v = constant(e);
    if (!v) fail(e.line, what + " must be a whole number that is known before the program runs.");
    return *v;
  }

  std::uint32_t checkedSize(std::uint64_t bytes, int line) const {
    if (bytes > kMaxStatic) fail(line, "This needs more memory than the board has.");
    return static_cast<std::uint32_t>(bytes);
  }

  // The type of a variable with its [ ].
  const Type *sized(const Variable &v, const Type *type) {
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

  // --- Instructions ---

  std::size_t here() const { return program_->code.size(); }

  // `effect`: how many values the stack has more afterwards.
  std::size_t emit(Op op, int effect, Form form = Form::None, std::int32_t value = 0, std::uint16_t count = 0) {
    if (program_->code.size() >= kMaxCode) fail(line_, "The program is too long.");
    program_->code.push_back({op, form, count, value});
    program_->lines.push_back(line_);
    depth_ += effect;
    deepest_ = std::max(deepest_, depth_);
    return program_->code.size() - 1;
  }
  void jumpTo(std::size_t jump, std::size_t target) { program_->code[jump].value = static_cast<std::int32_t>(target); }
  void jumpHere(std::size_t jump) { jumpTo(jump, here()); }
  void pushWhole(std::int64_t v) {
    if (v >= INT32_MIN && v <= INT32_MAX) return void(emit(Op::Whole, 1, Form::None, static_cast<std::int32_t>(v)));
    Cell c;
    c.whole = v;
    pushCell(c);
  }
  void pushReal(double v) {
    Cell c;
    c.real = v;
    pushCell(c);
  }
  void pushCell(Cell c) {
    program_->constants.push_back(c);
    emit(Op::Constant, 1, Form::None, static_cast<std::int32_t>(program_->constants.size() - 1));
  }
  void pushText(const std::string &s) { texts_[s.substr(0, s.find('\0'))].push_back(emit(Op::Whole, 1)); }
  void library(Lib id, int arguments, bool result) { emit(Op::Library, (result ? 1 : 0) - arguments, Form::None, static_cast<std::int32_t>(id), static_cast<std::uint16_t>(arguments)); }

  void begin(std::uint32_t number) {
    if (program_->procedures.size() <= number) program_->procedures.resize(number + 1);
    number_ = number;
    program_->procedures[number].start = static_cast<std::uint32_t>(here());
    frame_ = largest_ = 0;
    depth_ = deepest_ = 0;
  }
  void finish() {
    program_->procedures[number_].frame = (largest_ + 7) / 8 * 8;
    program_->procedures[number_].depth = static_cast<std::uint32_t>(deepest_) + 1;
  }

  std::uint32_t reserve(const Type *type) { // in the frame
    const std::uint32_t a = type->alignment();
    const std::uint32_t at = (frame_ + a - 1) / a * a;
    frame_ = at + type->size();
    largest_ = std::max(largest_, frame_);
    if (largest_ > kStackBytes) fail(line_, "The variables of this function need more than 8192 bytes. Put large arrays outside of the functions.");
    return at;
  }
  std::uint32_t reserveStatic(const Type *type) {
    align(program_->memory, 8);
    const std::uint32_t at = kFirstAddress + static_cast<std::uint32_t>(program_->memory.size());
    program_->memory.resize(program_->memory.size() + type->size());
    if (program_->memory.size() > kMaxStatic) fail(line_, "The variables of this program need more memory than the board has.");
    return at;
  }

  // --- Values ---

  static Value stacked(const Type *type) { return {type, Value::Where::Stack}; }

  void pushAddress(const Value &v, int line) {
    switch (v.where) {
    case Value::Where::Local: emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(v.address)); break;
    case Value::Where::Static: emit(Op::Whole, 1, Form::None, static_cast<std::int32_t>(v.address)); break;
    case Value::Where::Member:
      emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(this_));
      if (v.address) emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(v.address));
      break;
    case Value::Where::Place: break;
    default: fail(line, "This has no place in the memory. Only a variable has one.");
    }
  }

  // Turns a place into its value. An array becomes a pointer to its first element,
  // a struct stays an address.
  const Type *load(const Value &v, int line) {
    if (v.where == Value::Where::Stack) return v.type;
    if (v.where == Value::Where::Letter) {
      emit(Op::Swap, 0);
      emit(Op::Load, 0, Form::Text);
      emit(Op::Swap, 0);
      library(Lib::CharacterAt, 2, true);
      return v.type;
    }
    if (v.type->kind == Type::Kind::Array || v.type->isRecord()) {
      pushAddress(v, line);
      return v.type->isRecord() ? v.type : pointerTo(v.type->of);
    }
    const Form form = v.type->memoryForm();
    if (v.where == Value::Where::Local) emit(Op::LoadLocal, 1, form, static_cast<std::int32_t>(v.address));
    else if (v.where == Value::Where::Static) emit(Op::LoadStatic, 1, form, static_cast<std::int32_t>(v.address));
    else pushAddress(v, line), emit(Op::Load, 0, form);
    return v.type;
  }

  // The value is on the stack, above the address if there is one.
  void store(const Value &to, bool keep) {
    const Form form = to.type->memoryForm();
    if (to.where == Value::Where::Letter) {
      if (keep) fail(line_, "Store a character of a String in a line of its own.");
      return library(Lib::SetCharacter, 3, false);
    }
    if (to.where == Value::Where::Place) return void(emit(keep ? Op::StoreKeep : Op::Store, keep ? -1 : -2, form));
    if (keep) emit(Op::Duplicate, 1);
    if (to.where == Value::Where::Member) {
      pushAddress(to, line_);
      emit(Op::Swap, 0);
      return void(emit(Op::Store, -2, form));
    }
    emit(to.where == Value::Where::Local ? Op::StoreLocal : Op::StoreStatic, -1, form, static_cast<std::int32_t>(to.address));
  }

  void convertNumber(Form from, Form to) {
    if (from == to) return;
    if (isReal(to)) {
      if (!isReal(from)) emit(from == Form::U64 ? Op::ToRealU : Op::ToReal, 0);
      if (to == Form::F32) emit(Op::Single, 0);
    } else if (isReal(from)) {
      if (to == Form::Bool) emit(Op::IsTrueD, 0);
      else emit(Op::ToWhole, 0, to);
    } else if (to != Form::I64 && to != Form::U64) {
      // Not needed if every value fits.
      const bool small = (from == Form::Bool) || (to == Form::I32 && sizeOf(from) < 4) || (to == Form::U32 && (from == Form::Char || from == Form::U8 || from == Form::U16));
      if (!small) emit(Op::Fit, 0, to);
    }
  }

  // Of the value on the stack.
  void convert(const Type *from, const Type *to, int line, const char *what = "This place") {
    if (from == to) return;
    if (from->kind == Type::Kind::Void) fail(line, std::string(what) + " needs a value, but this function gives none.");
    if (from->isNumber() && to->isNumber()) return convertNumber(from->form, to->form);
    if (to->kind == Type::Kind::Text && isLetters(from)) return library(Lib::FromText, 1, true);
    if (to->kind == Type::Kind::Text && from->isNumber()) {
      if (from->form == Form::Char) return library(Lib::FromCharacter, 1, true);
      fail(line, std::string(what) + " needs a String. Write String(...) around the number.");
    }
    if (to->kind == Type::Kind::Pointer && from->kind == Type::Kind::Pointer) {
      const auto bytes = [](const Type *t) { return t->of->kind == Type::Kind::Void || (t->of->kind == Type::Kind::Simple && sizeOf(t->of->form) == 1); };
      if (from->of == to->of || bytes(to) || from->of->kind == Type::Kind::Void) return;
      fail(line, std::string(what) + " needs a pointer to another type.");
    }
    if (to->kind == Type::Kind::Simple && to->form == Form::Bool && from->kind == Type::Kind::Pointer) return pushWhole(0), void(emit(Op::NotEqual, -1));
    if (isLetters(to) && from->kind == Type::Kind::Text) fail(line, std::string(what) + " needs a text of characters. Write .c_str() after the String.");
    if (to->kind == Type::Kind::Pointer && from->isWhole()) fail(line, std::string(what) + " needs " + shown(to) + ", but this is a number.");
    fail(line, std::string(what) + " needs " + shown(to) + ", but this is " + shown(from) + ".");
  }

  const Type *value(const Expression &e) { return load(expression(e), e.line); }
  void valueAs(const Expression &e, const Type *to, const char *what = "This place") {
    if (to->kind == Type::Kind::Pointer && isNull(e)) return pushWhole(0);
    convert(value(e), to, e.line, what);
  }
  static bool isNull(const Expression &e) { return (e.kind == EKind::Whole && e.whole == 0) || (e.kind == EKind::Name && (e.text == "NULL" || e.text == "nullptr")); }

  // For if and the like: zero or not zero.
  void test(const Expression &e) {
    const Type *t = value(e);
    if (t->isNumber() && isReal(t->form)) emit(Op::IsTrueD, 0);
    else if (!t->isNumber() && t->kind != Type::Kind::Pointer) fail(e.line, "A condition is needed here, but this is " + shown(t) + ".");
  }

  static Form common(Form a, Form b) {
    if (a == Form::F64 || b == Form::F64) return Form::F64;
    if (a == Form::F32 || b == Form::F32) return Form::F32;
    const auto rank = [](Form f) { return f == Form::U64 ? 3 : f == Form::I64 ? 2 : f == Form::U32 ? 1 : 0; };
    const int most = std::max(rank(a), rank(b));
    return most == 3 ? Form::U64 : most == 2 ? Form::I64 : most == 1 ? Form::U32 : Form::I32;
  }

  // Both numbers are on the stack with this form.
  const Type *calculate(const std::string &s, Form f, int line) {
    const bool real = isReal(f);
    const auto compare = [&](Op whole, Op unsignedOne, Op realOne, bool swapped) {
      if (swapped) emit(Op::Swap, 0);
      emit(real ? realOne : f == Form::U64 ? unsignedOne : whole, -1);
      return simple(Form::Bool);
    };
    if (s == "==") return compare(Op::Equal, Op::Equal, Op::EqualD, false);
    if (s == "!=") return compare(Op::NotEqual, Op::NotEqual, Op::NotEqualD, false);
    if (s == "<") return compare(Op::Less, Op::LessU, Op::LessD, false);
    if (s == ">") return compare(Op::Less, Op::LessU, Op::LessD, true);
    if (s == "<=") return compare(Op::LessEqual, Op::LessEqualU, Op::LessEqualD, false);
    if (s == ">=") return compare(Op::LessEqual, Op::LessEqualU, Op::LessEqualD, true);
    if (real) {
      if (s != "+" && s != "-" && s != "*" && s != "/") fail(line, s == "%" ? "% needs whole numbers. For others there is fmod(a, b)." : s + " needs whole numbers.");
      emit(s == "+" ? Op::AddD : s == "-" ? Op::SubtractD : s == "*" ? Op::MultiplyD : Op::DivideD, -1);
      if (f == Form::F32) emit(Op::Single, 0);
      return simple(f);
    }
    const bool u = f == Form::U64;
    emit(s == "+" ? Op::Add : s == "-" ? Op::Subtract : s == "*" ? Op::Multiply : s == "/" ? (u ? Op::DivideU : Op::Divide) : s == "%" ? (u ? Op::ModuloU : Op::Modulo)
       : s == "&" ? Op::And : s == "|" ? Op::Or : s == "^" ? Op::Xor : s == "<<" ? Op::Left : u ? Op::RightU : Op::Right, -1);
    if (f == Form::I32 || f == Form::U32) emit(Op::Fit, 0, f);
    return simple(f);
  }

  const Type *binary(const Expression &e) {
    const Expression &a = *e.parts[0], &b = *e.parts[1];
    if (e.text == "&&" || e.text == "||") {
      const bool both = e.text == "&&";
      test(a);
      const std::size_t out = emit(both ? Op::JumpIfZero : Op::JumpIfNot, -1);
      test(b);
      pushWhole(0);
      emit(Op::NotEqual, -1);
      const std::size_t end = emit(Op::Jump, 0);
      jumpHere(out);
      --depth_;
      pushWhole(both ? 0 : 1);
      jumpHere(end);
      return simple(Form::Bool);
    }
    const bool nullA = isNull(a) && a.kind == EKind::Name, nullB = isNull(b);
    const Type *left = nullA ? (pushWhole(0), letters()) : value(a);
    return operate(e.text, left, b, nullB, e.line);
  }

  // The left value is on the stack.
  const Type *operate(const std::string &s, const Type *left, const Expression &b, bool nullB, int line) {
    if (left->kind == Type::Kind::Void) fail(line, "The left side of " + s + " gives no value.");
    if (left->kind == Type::Kind::Text) {
      asText(value(b), b.line);
      return texts(s, line);
    }
    if (left->kind == Type::Kind::Pointer) {
      const Type *right = nullB && (s == "==" || s == "!=") ? (pushWhole(0), left) : value(b);
      if (right->kind == Type::Kind::Text) { // "abc" + text: the left one is below
        emit(Op::Swap, 0);
        asText(left, line);
        emit(Op::Swap, 0);
        return texts(s, line);
      }
      if (right->isWhole() && (s == "+" || s == "-")) {
        if (isLetters(left)) {
          if (s == "+" && b.kind != EKind::Whole) fail(line, "A text and a number cannot be added. Write String(\"...\") + number");
        }
        if (s == "-") emit(Op::Negate, 0);
        emit(Op::Element, -1, Form::None, static_cast<std::int32_t>(std::max(1U, left->of->size())));
        return left;
      }
      if (right->kind == Type::Kind::Pointer) {
        if (isLetters(left) && isLetters(right) && s == "+") fail(line, "Two texts in quotes cannot be added. Write String(\"...\") + \"...\"");
        if (isLetters(left) && isLetters(right) && !nullB && (s == "==" || s == "!=")) fail(line, "This compares two addresses and not the texts. Use strcmp(a, b) == 0, or a String.");
        if (s == "-") {
          emit(Op::Subtract, -1);
          pushWhole(std::max(1U, left->of->size()));
          emit(Op::Divide, -1);
          return whole();
        }
        if (s == "==" || s == "!=" || s == "<" || s == ">" || s == "<=" || s == ">=") return calculate(s, Form::I64, line);
      }
      fail(line, s + " is not possible with " + shown(left) + " and " + shown(right) + ".");
    }
    if (!left->isNumber()) fail(line, s + " is not possible with " + shown(left) + ".");
    // The form of the right side decides what the left one becomes, but it comes later.
    const std::size_t place = emit(Op::Fit, 0, Form::I64); // does nothing until it is known
    const std::size_t second = emit(Op::Fit, 0, Form::I64);
    const Type *right = value(b);
    if (right->kind == Type::Kind::Text) {
      if (left->form != Form::Char) fail(line, "A number and a String cannot be added like this. Write String(number) + ...");
      emit(Op::Swap, 0);
      asText(left, line);
      emit(Op::Swap, 0);
      return texts(s, line);
    }
    if (right->isWhole() == false && !right->isNumber()) fail(line, s + " is not possible with " + shown(left) + " and " + shown(right) + ".");
    const bool shift = s == "<<" || s == ">>";
    const Form f = shift ? common(left->form, Form::I32) : common(left->form, right->form);
    if (shift && !right->isWhole()) fail(line, s + " needs whole numbers.");
    if (isReal(f) && !isReal(left->form)) {
      program_->code[place] = {left->form == Form::U64 ? Op::ToRealU : Op::ToReal};
      if (f == Form::F32) program_->code[second] = {Op::Single};
    } else if (!isReal(f) && f == Form::U32) {
      program_->code[place] = {Op::Fit, Form::U32};
    }
    if (!shift) convertNumber(right->form, f);
    return calculate(s, f, line);
  }

  // Two Strings are on the stack.
  const Type *texts(const std::string &s, int line) {
    if (s == "+") return library(Lib::Join, 2, true), text();
    if (s == "==" || s == "!=") {
      library(Lib::SameText, 2, true);
      if (s == "!=") emit(Op::Not, 0);
      return simple(Form::Bool);
    }
    if (s != "<" && s != ">" && s != "<=" && s != ">=") fail(line, s + " is not possible with a String.");
    library(Lib::OrderText, 2, true);
    pushWhole(0);
    return calculate(s, Form::I32, line);
  }

  // As String(x) does. With one more value: base or digits.
  void asText(const Type *from, int line, const Expression *second = nullptr) {
    if (from->kind == Type::Kind::Text || isLetters(from)) {
      if (second) fail(line, "String() takes one text.");
      return from->kind == Type::Kind::Text ? void() : library(Lib::FromText, 1, true);
    }
    if (!from->isNumber()) fail(line, "A text cannot be made of " + shown(from) + ".");
    if (from->form == Form::Char && !second) return library(Lib::FromCharacter, 1, true);
    if (second) valueAs(*second, whole());
    else pushWhole(isReal(from->form) ? 2 : 10);
    library(isReal(from->form) ? Lib::FromReal : Lib::FromWhole, 2, true);
    program_->code.back().form = from->form;
  }

  // --- Expressions ---

  // Something is compiled only to see its type. What is inside of each other
  // more often than this would take too long.
  struct Guess {
    explicit Guess(Compiler &c, int line) : count(c.guesses_) {
      if (++count > 8) fail(line, "This line is too complicated. Use variables for its parts.");
    }
    ~Guess() { --count; }
    Guess(const Guess &) = delete;
    Guess &operator=(const Guess &) = delete;
    int &count;
  };
  template <typename Run> const Type *typeOnly(Run run) {
    const std::size_t code = here(), constants = program_->constants.size(), kinds = program_->kinds.size();
    const int depth = depth_, line = line_;
    const std::uint32_t frame = frame_;
    const Type *type = run();
    for (auto &[content, uses] : texts_)
      while (!uses.empty() && uses.back() >= code) uses.pop_back();
    program_->code.resize(code), program_->lines.resize(code), program_->constants.resize(constants), program_->kinds.resize(kinds);
    depth_ = depth, line_ = line, frame_ = frame;
    return type;
  }

  // `wanted`: its value is used.
  Value expression(const Expression &e, bool wanted = true) {
    const int before = std::exchange(line_, e.line);
    const Value v = compile(e, wanted);
    line_ = before;
    return v;
  }

  Value compile(const Expression &e, bool wanted) {
    switch (e.kind) {
    case EKind::Whole: {
      const bool isLong = e.isLong || e.whole > UINT32_MAX || (e.whole > INT32_MAX && !e.isUnsigned);
      const Form form = isLong ? (e.isUnsigned || e.whole > INT64_MAX ? Form::U64 : Form::I64) : e.isUnsigned ? Form::U32 : Form::I32;
      pushWhole(static_cast<std::int64_t>(e.whole));
      return stacked(simple(form));
    }
    case EKind::Real:
      pushReal(e.isFloat ? static_cast<double>(static_cast<float>(e.real)) : e.real);
      return stacked(simple(e.isFloat ? Form::F32 : Form::F64));
    case EKind::Character: pushWhole(static_cast<std::int64_t>(e.whole)); return stacked(simple(Form::Char));
    case EKind::Text: pushText(e.text); return stacked(letters());
    case EKind::Name: return name(e);
    case EKind::Unary: return unary(e);
    case EKind::Before:
    case EKind::After: return step(e, wanted);
    case EKind::Binary: return stacked(binary(e));
    case EKind::Assign: return assign(e, wanted);
    case EKind::Choice: return stacked(choice(e));
    case EKind::Call: return call(e);
    case EKind::Member: return member(e);
    case EKind::Index: return index(e);
    case EKind::Cast: return cast(e);
    case EKind::SizeOfType: pushWhole(resolve(e.type, e.line)->size()); return stacked(simple(Form::U32));
    case EKind::SizeOfValue: {
      const Type *type = typeOnly([&] { return expression(*e.parts[0]).type; });
      pushWhole(e.parts[0]->kind == EKind::Text ? static_cast<std::int64_t>(e.parts[0]->text.size()) + 1 : type->size());
      return stacked(simple(Form::U32));
    }
    case EKind::List: fail(e.line, "A list in { } is only possible as the first value of a variable.");
    case EKind::Comma: ignore(*e.parts[0]); return expression(*e.parts[1], wanted);
    }
    fail(e.line, "This cannot be understood.");
  }

  Value name(const Expression &e) {
    if (const Symbol *s = find(e.text)) {
      checkPrivate(*s, e);
      if (s->constant) return pushWhole(*s->constant), stacked(s->type);
      if (s->isField) {
        if (!hasThis_) fail(e.line, e.text + " belongs to an object, which a static function does not have.");
        return {s->type, Value::Where::Member, s->address, s->isConst};
      }
      Value v{s->type, s->isStatic ? Value::Where::Static : Value::Where::Local, s->address, s->isConst};
      if (s->isReference) {
        emit(s->isStatic ? Op::LoadStatic : Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(s->address));
        v.where = Value::Where::Place;
      }
      return v;
    }
    if (e.text == "this") {
      if (!hasThis_) fail(e.line, "this is only possible in a function of a class.");
      emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(this_));
      return stacked(pointerTo(make({Type::Kind::Record, Form::None, nullptr, 0, owner_})));
    }
    if (functions_.contains(e.text) || findFunction(e.text) || (owner_ && functions_.contains(owner_->name + "::" + e.text))) fail(e.line, "The function " + e.text + " needs brackets: " + e.text + "()");
    if (const auto v = named(e.text)) {
      pushWhole(*v);
      return stacked(simple(e.text == "true" || e.text == "false" ? Form::Bool : *v > INT32_MAX ? Form::U32 : Form::I32));
    }
    static const std::map<std::string, double, std::less<>> kReals{{"PI", std::numbers::pi}, {"M_PI", std::numbers::pi}, {"HALF_PI", std::numbers::pi / 2}, {"TWO_PI", 2 * std::numbers::pi}, {"EULER", std::numbers::e}, {"M_E", std::numbers::e},
                                                                   {"DEG_TO_RAD", std::numbers::pi / 180}, {"RAD_TO_DEG", 180 / std::numbers::pi}, {"NAN", std::nan("")}, {"INFINITY", HUGE_VAL}};
    if (const auto it = kReals.find(e.text); it != kReals.end()) return pushReal(it->second), stacked(simple(Form::F64));
    if (isNull(e)) return pushWhole(0), stacked(pointerTo(nothing()));
    if (e.text == "Serial") { // while (!Serial)
      library(Lib::SerialReady, 0, true);
      return stacked(simple(Form::Bool));
    }
    unknown(e.text, e.line);
  }

  void checkPrivate(const Symbol &s, const Expression &e) const {
    if (s.isPrivate && s.owner != owner_) fail(e.line, e.text.substr(e.text.rfind(':') + 1) + " is private: only the functions of " + s.owner->name + " can use it.");
  }

  Value unary(const Expression &e) {
    const Expression &part = *e.parts[0];
    if (e.text == "&") {
      const Value v = isSerial(part) ? serialObject() : expression(part);
      if (v.type->kind == Type::Kind::Array) return pushAddress(v, e.line), stacked(pointerTo(v.type->of));
      pushAddress(v, e.line);
      return stacked(pointerTo(v.type));
    }
    if (e.text == "*") {
      const Type *t = value(part);
      if (t->kind != Type::Kind::Pointer || t->of->kind == Type::Kind::Void) fail(e.line, "* needs a pointer, but this is " + shown(t) + ".");
      return {t->of, Value::Where::Place};
    }
    if (e.text == "!") {
      test(part);
      emit(Op::Not, 0);
      return stacked(simple(Form::Bool));
    }
    const Type *t = value(part);
    if (!t->isNumber()) fail(e.line, e.text + " needs a number, but this is " + shown(t) + ".");
    if (e.text == "~" && isReal(t->form)) fail(e.line, "~ needs a whole number.");
    const Form f = common(t->form, Form::I32);
    convertNumber(t->form, f);
    if (e.text == "+") return stacked(simple(f));
    emit(e.text == "~" ? Op::Invert : isReal(f) ? Op::NegateD : Op::Negate, 0);
    if (f == Form::I32 || f == Form::U32) emit(Op::Fit, 0, f);
    return stacked(simple(f));
  }

  void checkChange(const Value &v, const Expression &e) {
    const Symbol *symbol = e.kind == EKind::Name ? find(e.text) : nullptr;
    if (symbol && symbol->constant) fail(e.line, e.text + " is const and cannot be changed.");
    if (v.where == Value::Where::Stack) fail(e.line, e.kind == EKind::Name ? e.text + " is a fixed number and cannot be changed." : "Only a variable can be changed. This is a value.");
    if (v.isConst) fail(e.line, (e.kind == EKind::Name ? e.text : std::string("This")) + " is const and cannot be changed.");
  }

  // ++ and --
  Value step(const Expression &e, bool wanted) {
    const Value v = expression(*e.parts[0]);
    checkChange(v, *e.parts[0]);
    const bool pointer = v.type->kind == Type::Kind::Pointer;
    if ((!pointer && !v.type->isNumber()) || v.where == Value::Where::Letter) fail(e.line, e.text + " needs a variable with a number.");
    const bool isPlace = v.where == Value::Where::Place, old = e.kind == EKind::After && wanted;
    if (isPlace) emit(Op::Duplicate, 1);
    load(v, e.line);
    std::uint32_t kept = 0;
    const std::uint32_t frame = frame_;
    if (old && isPlace) {
      kept = reserve(v.type);
      emit(Op::Duplicate, 1);
      emit(Op::StoreLocal, -1, v.type->memoryForm(), static_cast<std::int32_t>(kept));
    } else if (old) {
      emit(Op::Duplicate, 1);
    }
    const int sign = e.text == "++" ? 1 : -1;
    if (pointer) {
      emit(Op::Offset, 0, Form::None, sign * static_cast<std::int32_t>(std::max(1U, v.type->of->size())));
    } else if (isReal(v.type->form)) {
      pushReal(sign);
      emit(Op::AddD, -1);
      convertNumber(Form::F64, v.type->form);
    } else {
      emit(Op::Offset, 0, Form::None, sign);
      emit(Op::Fit, 0, v.type->form);
    }
    store(v, wanted && !old);
    if (old && isPlace) emit(Op::LoadLocal, 1, v.type->memoryForm(), static_cast<std::int32_t>(kept));
    frame_ = frame;
    return stacked(wanted ? v.type : nothing());
  }

  Value assign(const Expression &e, bool wanted) {
    const Expression &target = *e.parts[0], &source = *e.parts[1];
    const Value to = expression(target);
    checkChange(to, target);
    if (to.type->kind == Type::Kind::Array) fail(e.line, "A whole array cannot be stored at once. Store its elements one by one" + std::string(isLetters(pointerTo(to.type->of)) ? ", or use strcpy()." : "."));
    if (to.type->isRecord()) {
      if (!e.text.empty()) fail(e.line, e.text + "= is not possible with " + shown(to.type) + ".");
      if (wanted) fail(e.line, "Store " + shown(to.type) + " in a line of its own.");
      pushAddress(to, e.line);
      if (source.kind == EKind::List) {
        const std::uint32_t frame = frame_, at = reserve(to.type);
        clear({to.type, Value::Where::Local, at});
        fill({to.type, Value::Where::Local, at}, source);
        emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
        frame_ = frame;
      } else {
        const Type *from = value(source);
        if (from != to.type) fail(e.line, "This place needs " + shown(to.type) + ", but this is " + shown(from) + ".");
      }
      emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(to.type->size()));
      return stacked(nothing());
    }
    if (e.text.empty()) {
      valueAs(source, to.type, "The variable");
    } else {
      if (to.where == Value::Where::Letter) fail(e.line, "Only a plain = is possible for a character of a String.");
      if (to.where == Value::Where::Place) emit(Op::Duplicate, 1);
      const Type *left = load(to, e.line);
      convert(operate(e.text, left, source, false, e.line), to.type, e.line, "The variable");
    }
    store(to, wanted);
    return stacked(wanted ? to.type : nothing());
  }

  const Type *choice(const Expression &e) {
    test(*e.parts[0]);
    // Which type both sides become is known only after the second one.
    const Guess guess(*this, e.line);
    const Type *a = typeOnly([&] { return value(*e.parts[1]); }), *b = typeOnly([&] { return value(*e.parts[2]); });
    const Type *result = a == b ? a : a->isNumber() && b->isNumber() ? simple(common(a->form, b->form)) : a->kind == Type::Kind::Text || b->kind == Type::Kind::Text ? text() : a;
    const std::size_t no = emit(Op::JumpIfZero, -1);
    valueAs(*e.parts[1], result);
    const std::size_t end = emit(Op::Jump, result->kind == Type::Kind::Void ? 0 : -1);
    jumpHere(no);
    valueAs(*e.parts[2], result);
    jumpHere(end);
    return result;
  }

  // The left side of . or ->, which must be a struct.
  Value object(const Expression &e) {
    Value v = expression(*e.parts[0]);
    if (e.arrow || (v.type->kind == Type::Kind::Pointer && v.type->of->isRecord())) {
      if (!e.arrow) fail(e.line, "This is a pointer: write -> and not a point.");
      const Type *t = load(v, e.line);
      if (t->kind != Type::Kind::Pointer || !t->of->isRecord()) fail(e.line, "-> needs a pointer to a struct.");
      v = {t->of, Value::Where::Place};
    }
    return v;
  }

  Value member(const Expression &e) {
    Value v = object(e);
    if (!v.type->isRecord()) fail(e.line, shown(v.type) + " has nothing with the name " + e.text + ".");
    const Record &r = *v.type->record;
    if (const auto f = r.members.find(e.text); f != r.members.end()) {
      checkPrivate(f->second, e);
      if (v.where == Value::Where::Place || v.where == Value::Where::Stack) {
        v.where = Value::Where::Place;
        if (f->second.address) emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(f->second.address));
      } else {
        v.address += f->second.address;
      }
      v.type = f->second.type;
      v.isConst = v.isConst || f->second.isConst;
      return v;
    }
    if (const auto s = scopes_[0].find(r.name + "::" + e.text); s != scopes_[0].end()) { // static
      checkPrivate(s->second, e);
      if (v.where == Value::Where::Place || v.where == Value::Where::Stack) emit(Op::Drop, -1);
      if (s->second.constant) return pushWhole(*s->second.constant), stacked(s->second.type);
      return {s->second.type, Value::Where::Static, s->second.address, s->second.isConst};
    }
    if (functions_.contains(r.name + "::" + e.text)) fail(e.line, "The function " + e.text + " needs brackets: " + e.text + "()");
    std::string best;
    std::size_t least = 3;
    for (const auto &[name, field] : r.members)
      if (const std::size_t d = apart(e.text, name); d < least) least = d, best = name;
    fail(e.line, "The struct " + r.name + " has no field " + e.text + "." + (best.empty() ? "" : " Do you mean " + best + "?"));
  }

  Value index(const Expression &e) {
    const Value v = expression(*e.parts[0]);
    if (v.type->kind == Type::Kind::Text) {
      if (v.where == Value::Where::Stack) {
        valueAs(*e.parts[1], simple(Form::U32), "The index");
        library(Lib::CharacterAt, 2, true);
        return stacked(simple(Form::Char));
      }
      pushAddress(v, e.line);
      valueAs(*e.parts[1], simple(Form::U32), "The index");
      return {simple(Form::Char), Value::Where::Letter, 0, v.isConst};
    }
    const bool array = v.type->kind == Type::Kind::Array;
    if (!array && v.type->kind != Type::Kind::Pointer) fail(e.line, "[ ] needs an array, but this is " + shown(v.type) + ".");
    const Type *of = v.type->of;
    if (of->kind == Type::Kind::Void) fail(e.line, "The type of what this pointer points to is not known.");
    array ? pushAddress(v, e.line) : void(load(v, e.line));
    const Type *number = value(*e.parts[1]);
    if (!number->isWhole()) fail(e.line, "The index must be a whole number.");
    if (array) emit(Op::Bound, 0, Form::None, static_cast<std::int32_t>(v.type->count));
    emit(Op::Element, -1, Form::None, static_cast<std::int32_t>(of->size()));
    return {of, Value::Where::Place, 0, array && v.isConst};
  }

  Value cast(const Expression &e) {
    const Type *to = resolve(e.type, e.line);
    if (to->kind == Type::Kind::Text) {
      if (e.parts.empty()) return pushText(""), stacked(text());
      if (e.parts.size() > 2) fail(e.line, "String() takes one or two values.");
      asText(value(*e.parts[0]), e.line, e.parts.size() == 2 ? e.parts[1].get() : nullptr);
      return stacked(text());
    }
    if (to->isRecord()) {
      const Value made{to, Value::Where::Local, reserve(to)};
      clear(made);
      fill(made, e);
      return made;
    }
    if (e.parts.size() != 1) fail(e.line, "This conversion needs one value.");
    const Type *from = value(*e.parts[0]);
    if (to->kind == Type::Kind::Void) {
      if (from->kind != Type::Kind::Void) emit(Op::Drop, -1);
      return stacked(to);
    }
    if (from->isNumber() && to->isNumber()) convertNumber(from->form, to->form);
    else if (!(from->kind == Type::Kind::Pointer && (to->kind == Type::Kind::Pointer || (to->isWhole() && sizeOf(to->form) >= 4))) && !(to->kind == Type::Kind::Pointer && from->isWhole())) convert(from, to, e.line, "This conversion");
    return stacked(to);
  }

  // --- Calls ---

  void checkCount(const Expression &e, const std::string &name, std::size_t least, std::size_t most) { checkCount(e.line, name, e.parts.size() - 1, least, most); }
  void checkCount(int line, const std::string &name, std::size_t given, std::size_t least, std::size_t most) {
    if (given >= least && given <= most) return;
    const std::string wanted = least == most ? std::to_string(least) : std::to_string(least) + " to " + std::to_string(most);
    fail(line, name + "() needs " + (most == 0 ? std::string("no value") : wanted + (most == 1 ? " value" : " values")) + ", but " + (given == 0 ? std::string("none is") : std::to_string(given) + (given == 1 ? " is" : " are")) + " given.");
  }

  Value call(const Expression &e) {
    const Expression &what = *e.parts[0];
    if (what.kind == EKind::Member) return method(e, what);
    if (what.kind != EKind::Name) fail(e.line, "Only a function can be called with ( ).");
    const std::string &name = what.text;
    if (const Symbol *s = find(name); s && scopes_.size() > 1) fail(e.line, name + " is a variable and not a function.");
    if (owner_)
      if (const auto it = functions_.find(owner_->name + "::" + name); it != functions_.end() && name != owner_->name) {
        const Arguments given = argumentsOf(e);
        const Signature &f = chosen(name, it->second, given, e.line);
        if (f.hasThis()) {
          if (!hasThis_) fail(e.line, name + "() belongs to an object, which a static function does not have.");
          emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(this_));
        }
        return own(f, name, given, e.line);
      }
    if (const auto it = functions_.find(name); it != functions_.end()) {
      const Arguments given = argumentsOf(e);
      const Signature &f = chosen(name, it->second, given, e.line);
      if (f.hasThis()) fail(e.line, name.substr(name.rfind(':') + 1) + "() needs an object: write the name of a variable and a point before it.");
      return own(f, name, given, e.line);
    }
    if (name == "F" || name == "digitalPinToInterrupt" || name == "PSTR") return checkCount(e, name, 1, 1), expression(*e.parts[1]);
    if (const auto v = inlined(e, name)) return *v;
    if (const LibraryFunction *f = findFunction(name)) return libraryCall(e, *f, name, 0);
    if (named(name)) fail(e.line, name + " is a number and not a function.");
    unknown(name, e.line);
  }

  using Arguments = std::vector<const Expression *>;
  static Arguments argumentsOf(const Expression &e) {
    Arguments all;
    for (std::size_t i = 1; i < e.parts.size(); ++i) all.push_back(e.parts[i].get());
    return all;
  }
  static std::size_t least(const Signature &f) { // of the values that must be given
    std::size_t count = f.head->parameters.size();
    while (count > 0 && f.head->parameters[count - 1].start) --count;
    return count;
  }

  // How badly a value fits; empty if it does not at all.
  std::optional<int> misfit(const Type *from, const Type *to, const Variable &parameter) const {
    if (from == to) return 0;
    if (parameter.type.isReference && !parameter.type.isConst) return std::nullopt;
    if (from->isNumber() && to->isNumber()) return isReal(from->form) == isReal(to->form) ? sizeOf(from->form) <= sizeOf(to->form) ? 1 : 2 : 4;
    if (to->kind == Type::Kind::Text) return isLetters(from) ? std::optional(3) : from->isNumber() && from->form == Form::Char ? std::optional(5) : std::nullopt;
    if (to->kind == Type::Kind::Pointer && from->kind == Type::Kind::Pointer) {
      if (from->of == to->of) return 0;
      if (from->of->kind == Type::Kind::Void || to->of->kind == Type::Kind::Void || (to->of->isNumber() && sizeOf(to->of->form) == 1)) return 3;
      return std::nullopt;
    }
    if (to->isNumber() && to->form == Form::Bool && from->kind == Type::Kind::Pointer) return 6;
    return std::nullopt;
  }

  // Of several functions with one name the one that fits the values best.
  const Signature &chosen(const std::string &name, const std::vector<Signature> &all, const Arguments &given, int line) {
    if (all.size() == 1) return all[0];
    std::vector<const Signature *> possible;
    for (const Signature &f : all)
      if (given.size() >= least(f) && given.size() <= f.types.size()) possible.push_back(&f);
    if (possible.size() == 1) return *possible[0];
    const std::string shownName = name.substr(name.rfind(':') + 1);
    if (possible.empty()) fail(line, "There is no " + shownName + "() for " + (given.empty() ? std::string("no value") : std::to_string(given.size()) + (given.size() == 1 ? " value" : " values")) + ".");
    const Guess guess(*this, line);
    std::vector<const Type *> types;
    for (const Expression *e : given) types.push_back(e->kind == EKind::List || isNull(*e) ? nullptr : typeOnly([&] { return value(*e); }));
    const Signature *best = nullptr;
    int least = 0;
    for (const Signature *f : possible) {
      int sum = 0;
      bool fits = true;
      for (std::size_t i = 0; i < given.size() && fits; ++i) {
        const auto m = !types[i] ? std::optional(f->types[i]->isNumber() ? 0 : 1) : misfit(types[i], f->types[i], f->head->parameters[i]);
        fits = m.has_value();
        sum += m.value_or(0);
      }
      if (fits && (!best || sum < least)) best = f, least = sum;
    }
    if (!best) fail(line, "None of the functions " + shownName + "() fits these values.");
    return *best;
  }

  // The object is on the stack already, if the function has one.
  Value own(const Signature &f, const std::string &fullName, const Arguments &arguments, int line) {
    const std::string name = fullName.substr(fullName.rfind(':') + 1);
    if (f.isPrivate && f.owner != owner_) fail(line, name + "() is private: only the functions of " + f.owner->name + " can use it.");
    used_.insert(f.number);
    const auto &parameters = f.head->parameters;
    checkCount(line, name, arguments.size(), least(f), parameters.size());
    for (std::size_t i = 0; i < parameters.size(); ++i) {
      const bool left = i >= arguments.size();
      const Expression &given = left ? *parameters[i].start : *arguments[i];
      const Record *const caller = owner_;
      if (left) owner_ = f.owner; // where the names of this value belong
      argument(f, i, given, name);
      owner_ = caller;
    }
    const bool result = f.result->kind != Type::Kind::Void;
    emit(Op::Call, (result ? 1 : 0) - static_cast<int>(parameters.size()) - (f.hasThis() ? 1 : 0), Form::None, static_cast<std::int32_t>(f.number));
    if (!f.result->isRecord()) return stacked(f.result);
    // It still lies in the frame of the function, where the next call would overwrite it.
    const std::uint32_t from = reserve(simple(Form::Address)), at = reserve(f.result);
    emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(from));
    emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(from));
    emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(f.result->size()));
    return {f.result, Value::Where::Local, at};
  }

  // Serial has functions of its own. Where a program hands it on, for example to a
  // function with a Stream &, an object of HardwareSerial.h stands for it.
  bool isSerial(const Expression &e) const { return e.kind == EKind::Name && e.text == "Serial" && !find("Serial") && find("__serial0"); }
  Value serialObject() const {
    const Symbol &s = *find("__serial0");
    return {s.type, Value::Where::Static, s.address};
  }

  void argument(const Signature &f, std::size_t i, const Expression &given, const std::string &name) {
    const Variable &parameter = f.head->parameters[i];
    const Type *type = f.types[i];
    if (given.kind == EKind::List && type->isRecord()) fail(given.line, "Write " + type->record->name + " before this list, or make a variable first.");
    if (!parameter.type.isReference) {
      if (!type->isRecord()) return void(valueAs(given, type, (name + "()").c_str()));
      if (const Type *t = value(given); t != type) fail(given.line, name + "() needs " + shown(type) + ", but this is " + shown(t) + ".");
      return;
    }
    const Value v = type->isRecord() && isSerial(given) ? serialObject() : expression(given);
    if (v.where != Value::Where::Stack && v.where != Value::Where::Letter && v.type == type) {
      if (v.isConst && !parameter.type.isConst) fail(given.line, name + "() would change this, but it is const.");
      return pushAddress(v, given.line);
    }
    if (v.type == type && type->isRecord()) return; // its address
    if (!parameter.type.isConst) fail(given.line, name + "() changes this value, so it needs a variable of the same type here.");
    convert(load(v, given.line), type, given.line, (name + "()").c_str());
    const std::uint32_t at = reserve(type); // a variable without a name, until the function ends
    emit(Op::StoreLocal, -1, type->memoryForm(), static_cast<std::int32_t>(at));
    emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
  }

  // Those that Arduino makes with macros or templates, for numbers of every type.
  std::optional<Value> inlined(const Expression &e, const std::string &name) {
    const auto arg = [&e](std::size_t i) -> const Expression & { return *e.parts[i]; };
    const auto number = [&](std::size_t i) {
      const Type *t = value(arg(i));
      if (!t->isNumber()) fail(e.line, name + "() needs a number, but this is " + shown(t) + ".");
      return t->form;
    };
    if (name == "abs") {
      checkCount(e, name, 1, 1);
      const Form from = number(1), f = common(from, Form::I32);
      convertNumber(from, f);
      library(isReal(f) ? Lib::AbsReal : Lib::AbsWhole, 1, true);
      if (f == Form::I32) emit(Op::Fit, 0, f);
      return stacked(simple(f));
    }
    if (name == "round") {
      checkCount(e, name, 1, 1);
      convertNumber(number(1), Form::F64);
      library(Lib::Round, 1, true);
      return stacked(simple(Form::F64));
    }
    if (name == "sq") {
      checkCount(e, name, 1, 1);
      const Form from = number(1), f = common(from, Form::I32);
      convertNumber(from, f);
      emit(Op::Duplicate, 1);
      return stacked(calculate("*", f, e.line));
    }
    if (name == "min" || name == "max" || name == "constrain") {
      const std::size_t count = name == "constrain" ? 3 : 2;
      checkCount(e, name, count, count);
      // Real if one of them is; whole ones are compared with 64 bits.
      std::vector<const Type *> types;
      std::vector<std::uint32_t> places;
      const std::uint32_t frame = frame_;
      Form f = Form::I32;
      for (std::size_t i = 1; i <= count; ++i) {
        const Form form = number(i);
        types.push_back(simple(form));
        places.push_back(reserve(types.back()));
        emit(Op::StoreLocal, -1, form, static_cast<std::int32_t>(places.back()));
        f = common(f, form);
      }
      const auto again = [&](std::size_t i) {
        emit(Op::LoadLocal, 1, types[i]->form, static_cast<std::int32_t>(places[i]));
        convertNumber(types[i]->form, isReal(f) ? f : Form::I64);
      };
      const bool real = isReal(f);
      again(0), again(1);
      if (name == "constrain") {
        library(real ? Lib::MaxReal : Lib::MaxWhole, 2, true);
        again(2);
        library(real ? Lib::MinReal : Lib::MinWhole, 2, true);
      } else {
        library(name == "min" ? (real ? Lib::MinReal : Lib::MinWhole) : real ? Lib::MaxReal : Lib::MaxWhole, 2, true);
      }
      frame_ = frame;
      if (!real) emit(Op::Fit, 0, f);
      return stacked(simple(f));
    }
    if (name == "random") {
      checkCount(e, name, 1, 2);
      if (e.parts.size() == 2) pushWhole(0);
      for (std::size_t i = 1; i < e.parts.size(); ++i) valueAs(arg(i), whole(), "random()");
      library(Lib::Random, 2, true);
      return stacked(whole());
    }
    if (name == "bitSet" || name == "bitClear" || name == "bitToggle" || name == "bitWrite") {
      checkCount(e, name, name == "bitWrite" ? 3 : 2, name == "bitWrite" ? 3 : 2);
      const Value v = expression(arg(1));
      checkChange(v, arg(1));
      if (!v.type->isWhole() || v.where == Value::Where::Letter) fail(e.line, name + "() needs a variable with a whole number.");
      if (v.where == Value::Where::Place) emit(Op::Duplicate, 1);
      load(v, e.line);
      valueAs(arg(2), whole());
      if (name == "bitWrite") test(arg(3)), pushWhole(0), emit(Op::NotEqual, -1);
      else pushWhole(name == "bitSet" ? 1 : name == "bitClear" ? 0 : 2);
      library(Lib::BitSet, 3, true);
      emit(Op::Fit, 0, v.type->form);
      store(v, false);
      return stacked(nothing());
    }
    return std::nullopt;
  }

  // `below`: how many values of it are on the stack already.
  Value libraryCall(const Expression &e, const LibraryFunction &f, const std::string &name, std::size_t below) {
    std::string kinds(f.parameters.substr(below));
    const bool more = !kinds.empty() && kinds.back() == '*';
    if (more) kinds.pop_back();
    const std::size_t bar = kinds.find('|'), least = std::min(bar, kinds.size());
    if (bar != std::string::npos) kinds.erase(bar, 1);
    if (!more || e.parts.size() - 1 < least) checkCount(e, name, least, kinds.size());
    const std::string what = name + "()";
    int count = static_cast<int>(below);
    for (std::size_t i = 0; i < kinds.size(); ++i, ++count) {
      if (i + 1 >= e.parts.size()) {
        kinds[i] == 'd' ? pushReal(0) : pushWhole(0);
        continue;
      }
      const Expression &a = *e.parts[i + 1];
      switch (kinds[i]) {
      case 'i': valueAs(a, whole(), what.c_str()); break;
      case 'u': valueAs(a, simple(Form::U32), what.c_str()); break;
      case 'b': valueAs(a, simple(Form::Bool), what.c_str()); break;
      case 'l': valueAs(a, simple(Form::I64), what.c_str()); break;
      case 'd': valueAs(a, simple(Form::F64), what.c_str()); break;
      case 'c': valueAs(a, simple(Form::Char), what.c_str()); break;
      case 's': valueAs(a, letters(), what.c_str()); break;
      case 'S': asText(value(a), a.line); break;
      case 'p':
        if (const Value v = expression(a); load(v, a.line)->kind != Type::Kind::Pointer) fail(a.line, what + " needs an array or a pointer here.");
        break;
      case 'f': {
        const auto it = a.kind == EKind::Name ? functions_.find(a.text) : functions_.end();
        const Signature *f0 = it == functions_.end() ? nullptr : plain(a.text);
        if (it == functions_.end()) fail(a.line, a.kind == EKind::Call ? what + " needs only the name of the function, without ( )." : what + " needs the name of a function here.");
        if (!f0 || f0->result->kind != Type::Kind::Void) fail(a.line, "The function " + a.text + " must be void and without parameters to be used here.");
        used_.insert(f0->number);
        if (program_->procedures.size() <= f0->number) program_->procedures.resize(f0->number + 1);
        program_->procedures[f0->number].handlesInterrupts = true;
        pushWhole(f0->number);
        break;
      }
      default: fail(a.line, what + " cannot be used like this."); // a letter that is missing here would leave its value out
      }
    }
    if (more) {
      std::string given;
      for (std::size_t i = kinds.size() + 1; i < e.parts.size(); ++i, ++count) {
        const Type *t = value(*e.parts[i]);
        if (t->kind == Type::Kind::Text) fail(e.parts[i]->line, what + " needs .c_str() after a String.");
        if (t->isNumber()) {
          const Form form = common(t->form, Form::I32);
          convertNumber(t->form, form);
          given += isReal(form) ? 'd' : form == Form::I32 ? 'i' : form == Form::U32 ? 'u' : form == Form::I64 ? 'l' : 'L';
        } else if (t->kind == Type::Kind::Pointer) {
          given += isLetters(t) ? 's' : 'p';
        } else {
          fail(e.parts[i]->line, what + " cannot show " + shown(t) + ".");
        }
      }
      program_->kinds.push_back(given);
      pushWhole(static_cast<std::int64_t>(program_->kinds.size()) - 1);
      ++count;
    }
    const std::size_t place = emit(Op::Library, (f.result == 'v' ? 0 : 1) - count, Form::None, static_cast<std::int32_t>(f.id), static_cast<std::uint16_t>(count));
    // How many of those that can be left out are there; see Machine.
    program_->code[place].form = static_cast<Form>(std::min<std::size_t>(e.parts.size() - 1, 14));
    switch (f.result) {
    case 'i': return stacked(whole());
    case 'u': return stacked(simple(Form::U32));
    case 'b': return stacked(simple(Form::Bool));
    case 'c': return stacked(simple(Form::Char));
    case 'd': return stacked(simple(Form::F64));
    case 'S': return stacked(text());
    case 'p': return stacked(letters());
    default: return stacked(nothing());
    }
  }

  Value ofClass(const Expression &e, const std::string &name, const Value &v) {
    const Record &r = *v.type->record;
    const std::string full = r.name + "::" + name;
    const auto it = functions_.find(full);
    // printf() of a class that is made from Print: any number of values, which only the table of functions can have.
    if (const auto print = functions_.find(r.name + "::__text"); name == "printf" && it == functions_.end() && print != functions_.end()) {
      const Signature &f = print->second[0];
      if (v.where != Value::Where::Place && v.where != Value::Where::Stack) pushAddress(v, e.line);
      libraryCall(e, *findFunction("__format"), name, 0);
      used_.insert(f.number);
      emit(Op::Call, -1, Form::None, static_cast<std::int32_t>(f.number));
      return stacked(f.result);
    }
    if (it == functions_.end() || name == r.name) {
      if (r.members.contains(name)) fail(e.line, name + " is a field of " + r.name + " and not a function. Write it without ( ).");
      std::string best;
      std::size_t least = std::max<std::size_t>(3, name.size() / 2);
      for (const auto &[other, all] : functions_)
        if (other.starts_with(r.name + "::") && other != r.name + "::" + r.name && !all[0].isPrivate)
          if (const std::size_t d = apart(name, other.substr(r.name.size() + 2)); d < least) least = d, best = other.substr(r.name.size() + 2);
      fail(e.line, r.name + " has no function " + name + "()" + (best.empty() ? "." : ". Do you mean " + best + "()?"));
    }
    const Arguments given = argumentsOf(e);
    const Signature &f = chosen(full, it->second, given, e.line);
    const bool there = v.where == Value::Where::Place || v.where == Value::Where::Stack;
    if (f.hasThis() && !there) pushAddress(v, e.line);
    if (!f.hasThis() && there) emit(Op::Drop, -1);
    return own(f, full, given, e.line);
  }

  Value method(const Expression &e, const Expression &what) {
    const Expression &object = *what.parts[0];
    const std::string &name = what.text;
    if (object.kind == EKind::Name && !find(object.text)) {
      if (object.text == "Serial") {
        if (name == "print" || name == "println") return print(e, name == "println");
        if (name == "write" && e.parts.size() == 2 && e.parts[1]->kind == EKind::Text) {
          pushText(e.parts[1]->text);
          library(Lib::PrintText, 1, false);
          return stacked(nothing());
        }
        if (const LibraryFunction *f = findSerial(name)) return libraryCall(e, *f, "Serial." + name, 0);
        fail(e.line, "Serial has no function " + name + " in the simulator.");
      }
      if (object.text == "ESP") {
        if (const LibraryFunction *f = findEsp(name)) return libraryCall(e, *f, "ESP." + name, 0);
        fail(e.line, "ESP has no function " + name + " in the simulator.");
      }
      if (!named(object.text)) unknown(object.text, e.line);
    }
    const Value v = this->object(what);
    if (v.type->isRecord()) return ofClass(e, name, v);
    if (v.type->kind != Type::Kind::Text) fail(e.line, shown(v.type) + " has no function " + name + "().");
    if (name == "c_str") return checkCount(e, name, 0, 0), load(v, e.line), stacked(letters());
    if (name == "isEmpty") {
      checkCount(e, name, 0, 0);
      load(v, e.line);
      library(Lib::Length, 1, true);
      emit(Op::Not, 0);
      return stacked(simple(Form::Bool));
    }
    if (name == "concat") {
      checkCount(e, name, 1, 1);
      checkChange(v, object);
      if (v.where == Value::Where::Place) emit(Op::Duplicate, 1);
      load(v, e.line);
      asText(value(*e.parts[1]), e.line);
      library(Lib::Join, 2, true);
      store(v, false);
      return stacked(nothing());
    }
    if (name == "indexOf" || name == "lastIndexOf") {
      checkCount(e, name, 1, 2);
      load(v, e.line);
      asText(value(*e.parts[1]), e.line);
      if (e.parts.size() == 3) valueAs(*e.parts[2], whole());
      else pushWhole(name == "indexOf" ? 0 : INT32_MAX);
      library(name == "indexOf" ? Lib::IndexOf : Lib::LastIndexOf, 3, true);
      return stacked(whole());
    }
    const LibraryFunction *f = findMethod(name);
    if (!f) fail(e.line, "A String has no function " + name + " in the simulator.");
    if (f->parameters[0] == 'R') {
      checkChange(v, object);
      pushAddress(v, e.line);
    } else {
      load(v, e.line);
    }
    return libraryCall(e, *f, name, 1);
  }

  Value print(const Expression &e, bool line) {
    checkCount(e, line ? "Serial.println" : "Serial.print", line ? 0 : 1, 2);
    if (e.parts.size() > 1) {
      const Type *t = value(*e.parts[1]);
      const Expression *second = e.parts.size() > 2 ? e.parts[2].get() : nullptr;
      if (t->kind == Type::Kind::Text || isLetters(t)) {
        if (second) fail(e.line, "Serial.print() shows one text at a time. Join them with + and String(), or call it twice.");
        library(Lib::PrintText, 1, false);
      } else if (t->isNumber() && t->form == Form::Char && !second) {
        library(Lib::PrintCharacter, 1, false);
      } else if (t->isNumber()) {
        const bool real = isReal(t->form);
        if (second) valueAs(*second, whole(), "The second value of Serial.print()");
        else pushWhole(real ? 2 : 10);
        library(real ? Lib::PrintReal : Lib::PrintWhole, 2, false);
        program_->code.back().form = t->form;
      } else {
        fail(e.line, "Serial.print() cannot show " + shown(t) + (t->kind == Type::Kind::Pointer ? ". Show its elements one by one." : "."));
      }
    }
    if (line) library(Lib::PrintLine, 0, false);
    return stacked(nothing());
  }

  // --- Variables ---

  void ignore(const Expression &e) {
    const Value v = expression(e, false);
    if (v.where == Value::Where::Letter) emit(Op::Drop, -1);
    if (v.where == Value::Where::Place || v.where == Value::Where::Letter || (v.where == Value::Where::Stack && v.type->kind != Type::Kind::Void)) emit(Op::Drop, -1);
  }

  static bool mustStart(const Type *t) {
    while (t->kind == Type::Kind::Array) t = t->of;
    return t->isRecord() && t->record->mustStart;
  }

  // A new variable without a value. Its memory is 0 already.
  void init(const Value &v, int line) {
    if (!mustStart(v.type)) return;
    if (v.type->kind == Type::Kind::Array) {
      for (std::uint32_t i = 0; i < v.type->count; ++i) init({v.type->of, v.where, v.address + i * v.type->of->size()}, line);
      return;
    }
    if (v.type->record->hasConstructor) return construct(v, {}, line);
    pushAddress(v, line);
    emit(Op::Call, -1, Form::None, static_cast<std::int32_t>(v.type->record->starter));
  }

  void construct(const Value &v, const Arguments &given, int line) {
    const std::string &name = v.type->record->name;
    const std::vector<Signature> &all = functions_.at(name + "::" + name);
    const bool anyFits = std::any_of(all.begin(), all.end(), [&](const Signature &f) { return given.size() >= least(f) && given.size() <= f.types.size(); });
    if (!anyFits && given.empty()) fail(line, "A " + name + " needs values: write them in ( ) after the name of the variable.");
    const Signature &f = chosen(name, all, given, line);
    pushAddress(v, line);
    own(f, name, given, line);
  }

  // Gives a new variable its first value. Its memory is 0 before.
  void fill(const Value &to, const Expression &from) {
    line_ = from.line;
    if (to.type->kind == Type::Kind::Array) {
      const Type *of = to.type->of;
      if (from.kind == EKind::Text && isLetters(pointerTo(of))) {
        if (from.text.size() + 1 > to.type->count) fail(from.line, "The text needs " + std::to_string(from.text.size() + 1) + " places with the 0 at its end, but the array has " + std::to_string(to.type->count) + ".");
        pushAddress(to, from.line);
        pushText(from.text);
        library(Lib::TextCopy, 2, true);
        emit(Op::Drop, -1);
        return;
      }
      if (from.kind != EKind::List) fail(from.line, "An array needs its first values in { }.");
      if (from.parts.size() > to.type->count) fail(from.line, "These are " + std::to_string(from.parts.size()) + " values, but the array has only " + std::to_string(to.type->count) + " places.");
      const auto element = [&](std::size_t i) { return Value{of, to.where, to.address + static_cast<std::uint32_t>(i) * of->size()}; };
      for (std::size_t i = 0; i < from.parts.size(); ++i) fill(element(i), *from.parts[i]);
      if (mustStart(of))
        for (std::size_t i = from.parts.size(); i < to.type->count; ++i) init(element(i), from.line);
      return;
    }
    if (to.type->isRecord() && from.kind == EKind::Cast && resolve(from.type, from.line) == to.type) { // X x = X(1, 2) or X x(1, 2)
      if (from.parts.size() == 1 && from.parts[0]->kind == EKind::List) return fill(to, *from.parts[0]);
      Arguments given;
      for (const ExpressionPtr &part : from.parts) given.push_back(part.get());
      const bool copy = given.size() == 1 && typeOnly([&] { return value(*given[0]); }) == to.type;
      if (copy) return fill(to, *given[0]);
      if (to.type->record->hasConstructor) return construct(to, given, from.line);
      if (!given.empty()) fail(from.line, "The struct " + to.type->record->name + " has no constructor. Write its values in { }.");
      return init(to, from.line);
    }
    if (from.kind == EKind::List) {
      if (to.type->isRecord()) {
        if (to.type->record->hasConstructor) {
          Arguments given;
          for (const ExpressionPtr &part : from.parts) given.push_back(part.get());
          return construct(to, given, from.line);
        }
        init(to, from.line);
        const auto &fields = to.type->record->fields;
        if (from.parts.size() > fields.size()) fail(from.line, "These are more values than the struct " + to.type->record->name + " has fields.");
        for (std::size_t i = 0; i < from.parts.size(); ++i) fill({fields[i].type, to.where, to.address + fields[i].offset}, *from.parts[i]);
        return;
      }
      if (from.parts.size() > 1) fail(from.line, "One variable cannot have several values. An array needs [ ] after its name.");
      if (from.parts.size() == 1) fill(to, *from.parts[0]);
      return;
    }
    if (to.type->isRecord()) {
      if (to.type->record->hasConstructor && typeOnly([&] { return value(from); }) != to.type) return construct(to, {&from}, from.line); // X x = 5
      pushAddress(to, from.line);
      if (const Type *t = value(from); t != to.type) fail(from.line, "This place needs " + shown(to.type) + ", but this is " + shown(t) + ".");
      emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(to.type->size()));
      return;
    }
    valueAs(from, to.type, "The variable");
    store(to, false);
  }

  void clear(const Value &v) {
    if (v.type->memoryForm() != Form::None && !isReal(v.type->memoryForm())) {
      pushWhole(0);
      store(v, false);
      return;
    }
    pushAddress(v, line_);
    emit(Op::Clear, -1, Form::None, static_cast<std::int32_t>(v.type->size()));
  }

  const Type *typeOf(const Variable &v) {
    if (v.type.name != "auto") return sized(v, resolve(v.type, v.line));
    if (!v.start || !v.sizes.empty()) fail(v.line, "auto needs a value, from which it takes the type.");
    return typeOnly([&] { return value(*v.start); });
  }

  void checkVariable(const Variable &v, const Type *type) {
    if (type->kind == Type::Kind::Void) fail(v.line, "The variable " + v.name + " cannot be void.");
    if (v.type.isConst && !v.start && v.type.pointers == 0) fail(v.line, v.name + " is const and needs a value.");
  }
  // A const number can be a size or a case.
  void findConstantOf(const Variable &v, Symbol &s) {
    if (!v.type.isConst || !v.start || !s.type->isWhole() || v.type.isReference) return;
    if (const auto number = constant(*v.start)) s.constant = fit(*number, s.type->form);
  }

  void global(const Variable &v) {
    line_ = v.line;
    if (v.type.isReference) fail(v.line, "A reference outside of the functions is not supported in the simulator yet.");
    Symbol s;
    s.type = typeOf(v);
    checkVariable(v, s.type);
    s.isStatic = true;
    s.isConst = v.type.isConst && v.type.pointers == 0;
    if (const std::size_t colon = v.name.find("::"); colon != std::string::npos) return staticField(v, v.name.substr(0, colon));
    findConstantOf(v, s);
    s.address = reserveStatic(s.type);
    add(v.name, s, v.line);
    if (v.start) fill({s.type, Value::Where::Static, s.address}, *v.start);
    else init({s.type, Value::Where::Static, s.address}, v.line);
  }

  // int Counter::count = 0;
  void staticField(const Variable &v, const std::string &owner) {
    const auto it = scopes_[0].find(v.name);
    if (it == scopes_[0].end()) fail(v.line, "The class " + owner + " has no static field " + v.name.substr(owner.size() + 2) + ".");
    const Symbol s = it->second;
    if (s.type != typeOf(v)) fail(v.line, v.name + " has another type inside of the class.");
    if (s.constant || !v.start) return;
    owner_ = &records_.at(owner);
    fill({s.type, Value::Where::Static, s.address}, *v.start);
    owner_ = nullptr;
  }

  void local(const Variable &v) {
    line_ = v.line;
    Symbol s;
    s.type = typeOf(v);
    checkVariable(v, s.type);
    s.isConst = v.type.isConst && v.type.pointers == 0;
    if (v.type.isReference) {
      if (!v.start || !v.sizes.empty()) fail(v.line, "A reference needs a variable to which it belongs.");
      const Value of = expression(*v.start);
      if (of.type != s.type || of.where == Value::Where::Stack || of.where == Value::Where::Letter) fail(v.line, "A reference needs a variable of the same type.");
      if (of.isConst && !s.isConst) fail(v.line, "This is const, so the reference must be const, too.");
      pushAddress(of, v.line);
      s.isReference = true;
      s.address = reserve(simple(Form::Address));
      emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(s.address));
      return add(v.name, s, v.line);
    }
    findConstantOf(v, s);
    if (v.isStatic) {
      s.isStatic = true;
      s.address = reserveStatic(s.type);
      add(v.name, s, v.line);
      if (!v.start && !mustStart(s.type)) return;
      const std::uint32_t done = reserveStatic(simple(Form::Bool));
      emit(Op::LoadStatic, 1, Form::Bool, static_cast<std::int32_t>(done));
      const std::size_t skip = emit(Op::JumpIfNot, -1);
      const Value place{s.type, Value::Where::Static, s.address};
      if (v.start) fill(place, *v.start);
      else init(place, v.line);
      pushWhole(1);
      emit(Op::StoreStatic, -1, Form::Bool, static_cast<std::int32_t>(done));
      return jumpHere(skip);
    }
    s.address = reserve(s.type);
    const Value place{s.type, Value::Where::Local, s.address};
    // A real variable without a value holds anything; here it is always 0.
    if (!v.start || s.type->memoryForm() == Form::None) clear(place);
    // Its own name is not known in its first value.
    if (v.start) fill(place, *v.start);
    else init(place, v.line);
    add(v.name, s, v.line);
  }

  // --- Statements ---

  struct Loop {
    std::vector<std::size_t> breaks = {}, continues = {};
    bool isSwitch = false;
  };

  template <typename Run> void scoped(Run run) {
    const std::uint32_t frame = frame_;
    scopes_.emplace_back();
    run();
    scopes_.pop_back();
    frame_ = frame;
  }

  void statement(const Statement &s) {
    line_ = s.line;
    const std::uint32_t frame = frame_;
    perform(s);
    if (s.kind != SKind::Declaration) frame_ = frame; // values without a name end here
  }

  void perform(const Statement &s) {
    switch (s.kind) {
    case SKind::Empty: return;
    case SKind::Block:
      return scoped([&] {
        for (const StatementPtr &inner : s.inner) statement(*inner);
      });
    case SKind::Declaration:
      for (const Variable &v : s.variables) local(v);
      return;
    case SKind::Value: return ignore(*s.value);
    case SKind::If: {
      test(*s.value);
      const std::size_t no = emit(Op::JumpIfZero, -1);
      scoped([&] { statement(*s.inner[0]); });
      if (s.inner.size() < 2) return jumpHere(no);
      const std::size_t end = emit(Op::Jump, 0);
      jumpHere(no);
      scoped([&] { statement(*s.inner[1]); });
      return jumpHere(end);
    }
    case SKind::While: {
      const std::size_t start = here();
      test(*s.value);
      const std::size_t out = emit(Op::JumpIfZero, -1);
      const Loop loop = body(*s.inner[0]);
      for (const std::size_t jump : loop.continues) jumpTo(jump, start);
      line_ = s.line;
      jumpTo(emit(Op::Jump, 0), start);
      jumpHere(out);
      return leave(loop);
    }
    case SKind::DoWhile: {
      const std::size_t start = here();
      const Loop loop = body(*s.inner[0]);
      for (const std::size_t jump : loop.continues) jumpHere(jump);
      test(*s.value);
      jumpTo(emit(Op::JumpIfNot, -1), start);
      return leave(loop);
    }
    case SKind::For:
      return scoped([&] {
        statement(*s.inner[0]);
        const std::size_t start = here();
        std::optional<std::size_t> out;
        if (s.value) {
          test(*s.value);
          out = emit(Op::JumpIfZero, -1);
        }
        const Loop loop = body(*s.inner[1]);
        for (const std::size_t jump : loop.continues) jumpHere(jump);
        line_ = s.line;
        if (s.after) ignore(*s.after);
        jumpTo(emit(Op::Jump, 0), start);
        if (out) jumpHere(*out);
        leave(loop);
      });
    case SKind::ForEach: return forEach(s);
    case SKind::Switch: return choose(s);
    case SKind::Case:
    case SKind::Default: fail(s.line, "A case belongs directly inside of the { } of a switch.");
    case SKind::Break:
      if (loops_.empty()) fail(s.line, "break is only possible inside of a loop or a switch.");
      return loops_.back().breaks.push_back(emit(Op::Jump, 0));
    case SKind::Continue:
      for (auto loop = loops_.rbegin(); loop != loops_.rend(); ++loop)
        if (!loop->isSwitch) return loop->continues.push_back(emit(Op::Jump, 0));
      fail(s.line, "continue is only possible inside of a loop.");
    case SKind::Return: {
      const bool none = result_->kind == Type::Kind::Void;
      if (none && s.value) fail(s.line, "This function is void, so return cannot have a value.");
      if (!none && !s.value) fail(s.line, "return needs a value here.");
      if (s.value && result_->isRecord()) {
        if (s.value->kind == EKind::List) {
          const std::uint32_t at = reserve(result_);
          clear({result_, Value::Where::Local, at});
          fill({result_, Value::Where::Local, at}, *s.value);
          emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
        } else if (const Type *t = value(*s.value); t != result_) {
          fail(s.line, "This function returns " + shown(result_) + ", but this is " + shown(t) + ".");
        }
      } else if (s.value) {
        valueAs(*s.value, result_, "return");
      }
      emit(Op::Return, none ? 0 : -1, none ? Form::None : Form::I64);
      return;
    }
    }
  }

  Loop body(const Statement &s) {
    loops_.emplace_back();
    scoped([&] { statement(s); });
    Loop loop = std::move(loops_.back());
    loops_.pop_back();
    return loop;
  }
  void leave(const Loop &loop) {
    for (const std::size_t jump : loop.breaks) jumpHere(jump);
  }

  // for (int x : array)
  void forEach(const Statement &s) {
    scoped([&] {
      const Variable &v = s.variables[0];
      if (s.variables.size() != 1 || v.start) fail(s.line, "This for needs one variable without a value.");
      const Value all = expression(*s.value);
      if (all.type->kind != Type::Kind::Array) fail(s.line, "This for needs an array after the colon.");
      pushAddress(all, s.line);
      const Type *of = all.type->of;
      const std::uint32_t at = reserve(simple(Form::Address)), end = reserve(simple(Form::Address));
      emit(Op::Duplicate, 1);
      emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(at));
      emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(all.type->size()));
      emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(end));
      const std::size_t start = here();
      emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
      emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(end));
      emit(Op::Less, -1);
      const std::size_t out = emit(Op::JumpIfZero, -1);
      Symbol symbol;
      symbol.type = v.type.name == "auto" ? of : resolve(v.type, v.line);
      symbol.isConst = v.type.isConst || all.isConst;
      if (v.type.isReference) {
        if (symbol.type != of) fail(v.line, "The reference needs the type of the elements.");
        symbol.isReference = true;
        symbol.address = at;
      } else {
        symbol.address = reserve(symbol.type);
        if (symbol.type->isRecord()) {
          if (symbol.type != of) fail(v.line, "The variable needs the type of the elements.");
          emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(symbol.address));
          emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
          emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(of->size()));
        } else {
          emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
          convert(load({of, Value::Where::Place}, v.line), symbol.type, v.line, "The variable");
          store({symbol.type, Value::Where::Local, symbol.address}, false);
        }
      }
      add(v.name, symbol, v.line);
      const Loop loop = body(*s.inner[0]);
      for (const std::size_t jump : loop.continues) jumpHere(jump);
      emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
      emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(of->size()));
      emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(at));
      jumpTo(emit(Op::Jump, 0), start);
      jumpHere(out);
      leave(loop);
    });
  }

  void choose(const Statement &s) {
    scoped([&] {
      const Type *type = value(*s.value);
      if (!type->isWhole()) fail(s.line, "A switch needs a whole number, but this is " + shown(type) + ".");
      convertNumber(type->form, common(type->form, Form::I32));
      const std::uint32_t at = reserve(simple(Form::I64));
      emit(Op::StoreLocal, -1, Form::I64, static_cast<std::int32_t>(at));
      const std::vector<StatementPtr> &inner = s.inner[0]->inner;
      std::map<const Statement *, std::size_t> jumps;
      std::set<std::int64_t> seen;
      const Statement *other = nullptr;
      for (const StatementPtr &c : inner) {
        line_ = c->line;
        if (c->kind == SKind::Default && std::exchange(other, c.get())) fail(c->line, "This switch has two default.");
        if (c->kind != SKind::Case) continue;
        const std::int64_t v = fit(wholeConstant(*c->value, "The value of a case"), common(type->form, Form::I32));
        if (!seen.insert(v).second) fail(c->line, "This case exists twice.");
        emit(Op::LoadLocal, 1, Form::I64, static_cast<std::int32_t>(at));
        pushWhole(v);
        emit(Op::Equal, -1);
        jumps[c.get()] = emit(Op::JumpIfNot, -1);
      }
      const std::size_t none = emit(Op::Jump, 0);
      if (other) jumps[other] = none;
      loops_.emplace_back().isSwitch = true;
      scoped([&] {
        for (const StatementPtr &c : inner)
          if (const auto jump = jumps.find(c.get()); jump != jumps.end()) jumpHere(jump->second);
          else statement(*c);
      });
      if (!other) jumpHere(none);
      const Loop loop = std::move(loops_.back());
      loops_.pop_back();
      leave(loop);
    });
  }

  // True if every way through it ends with return.
  static bool returns(const Statement &s) {
    if (s.kind == SKind::Return) return true;
    if (s.kind == SKind::Block) return std::any_of(s.inner.begin(), s.inner.end(), [](const StatementPtr &i) { return returns(*i); });
    if (s.kind == SKind::If) return s.inner.size() == 2 && returns(*s.inner[0]) && returns(*s.inner[1]);
    const bool endless = (s.kind == SKind::While && s.value->kind == EKind::Name && s.value->text == "true") || (s.kind == SKind::While && s.value->kind == EKind::Whole && s.value->whole != 0) || (s.kind == SKind::For && !s.value);
    if (s.kind == SKind::Switch) {
      const auto &inner = s.inner[0]->inner;
      return !inner.empty() && std::any_of(inner.begin(), inner.end(), [](const StatementPtr &i) { return i->kind == SKind::Default; }) && returns(*inner.back());
    }
    return endless;
  }

  void function(const Signature &f) {
    const Function &source = *f.function;
    line_ = source.line;
    begin(f.number);
    result_ = f.result;
    scopes_.emplace_back();
    std::vector<Procedure::Parameter> parameters;
    owner_ = f.owner;
    if (f.hasThis()) parameters.push_back(startThis());
    for (std::size_t i = 0; i < source.parameters.size(); ++i) {
      const Variable &p = source.parameters[i];
      Symbol s;
      s.type = f.types[i];
      s.isReference = p.type.isReference;
      s.isConst = p.type.isConst && p.type.pointers == 0;
      s.address = reserve(s.isReference ? simple(Form::Address) : s.type);
      parameters.push_back({s.address, s.isReference ? Form::Address : s.type->memoryForm(), s.isReference ? 4 : s.type->size()});
      if (!p.name.empty()) add(p.name, s, p.line);
    }
    if (source.isConstructor()) startFields(*f.owner, source.starts);
    for (const StatementPtr &inner : source.body->inner) statement(*inner);
    if (f.result->kind != Type::Kind::Void && !returns(*source.body)) fail(source.line, "The function " + source.name + " can end without return, but it has to give a value.");
    if (f.result->kind == Type::Kind::Void) emit(Op::Return, 0);
    scopes_.pop_back();
    finish();
    owner_ = nullptr;
    hasThis_ = false;
    program_->procedures[f.number].parameters = std::move(parameters);
    program_->procedures[f.number].name = source.name;
  }

  // The object is a parameter before all others: its address.
  Procedure::Parameter startThis() {
    this_ = reserve(simple(Form::Address));
    hasThis_ = true;
    return {this_, Form::Address, 4};
  }

  // The first values of the fields of a new object, in their order.
  void startFields(const Record &r, const std::vector<Function::Start> &starts) {
    for (const Function::Start &s : starts) {
      if (!r.members.contains(s.field)) fail(s.line, s.field == r.name ? "A constructor that calls another one is not supported in the simulator yet." : "The class " + r.name + " has no field " + s.field + ".");
      if (std::count_if(starts.begin(), starts.end(), [&](const Function::Start &o) { return o.field == s.field; }) > 1) fail(s.line, "The field " + s.field + " gets its value twice.");
    }
    for (const Record::Field &f : r.fields) {
      const Value place{f.type, Value::Where::Member, f.offset};
      const std::uint32_t frame = frame_;
      const auto start = std::find_if(starts.begin(), starts.end(), [&](const Function::Start &s) { return s.field == f.name; });
      if (start == starts.end()) {
        line_ = f.source->line;
        if (f.source->start) fill(place, *f.source->start);
        else init(place, f.source->line);
      } else {
        line_ = start->line;
        Arguments given;
        for (const ExpressionPtr &value : start->values) given.push_back(value.get());
        if (f.type->isRecord() && f.type->record->hasConstructor && !(given.size() == 1 && typeOnly([&] { return value(*given[0]); }) == f.type)) construct(place, given, start->line);
        else if (given.size() == 1) fill(place, *given[0]);
        else if (!given.empty()) fail(start->line, "The field " + f.name + " needs one value.");
      }
      frame_ = frame;
    }
  }

  void starter(const Record &r) {
    begin(r.starter);
    result_ = nothing();
    scopes_.emplace_back();
    owner_ = &r;
    const Procedure::Parameter object = startThis();
    startFields(r, {});
    emit(Op::Return, 0);
    scopes_.pop_back();
    finish();
    owner_ = nullptr;
    hasThis_ = false;
    program_->procedures[r.starter].parameters = {object};
    program_->procedures[r.starter].name = r.name;
  }

  const Tree &tree_;
  const Board &board_;
  std::shared_ptr<Program> program_;
  std::deque<Type> types_; // their addresses stay
  std::map<std::string, Record> records_;
  std::set<std::string> enums_;
  std::map<std::string, std::vector<Signature>> functions_; // those of a class as Class::name
  std::uint32_t numbers_ = 0; // of functions so far
  std::set<std::uint32_t> used_;
  std::vector<std::pair<const Record *, const Variable *>> staticFields_;
  std::map<std::string, std::int64_t> early_; // const numbers, while the structs are read
  std::vector<std::map<std::string, Symbol>> scopes_;
  std::map<std::string, std::vector<std::size_t>> texts_; // and the instructions that need their address

  // Of the function that is being translated.
  std::uint32_t number_ = 0;
  const Type *result_ = nullptr;
  const Record *owner_ = nullptr; // the class that it belongs to
  bool hasThis_ = false;
  std::uint32_t this_ = 0; // where the address of the object is in the frame
  std::uint32_t frame_ = 0, largest_ = 0;
  int depth_ = 0, deepest_ = 0;
  int guesses_ = 0;
  std::vector<Loop> loops_;
  int line_ = 0;
};

} // namespace

Compiled compile(std::string_view source, const Board &board) {
  constexpr std::size_t kMaxSource = 1024 * 1024;
  try {
    if (source.size() > kMaxSource) fail(0, "The program is too long.");
    const Tree tree = parse(tokenize(source, board));
    return {Compiler(tree, board).run(), {}};
  } catch (const Mistake &mistake) {
    return {nullptr, {mistake.message}};
  }
}

} // namespace mcu
