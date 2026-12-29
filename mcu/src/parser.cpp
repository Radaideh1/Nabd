// SPDX-License-Identifier: GPL-3.0-or-later
#include "parser.h"
#include "arduino.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace mcu {
namespace {

using EKind = Expression::Kind;
using SKind = Statement::Kind;
using TKind = Token::Kind;

// So that no text can use up the memory for calls.
constexpr int kMaxNesting = 100;
constexpr std::size_t kMaxTokens = 2'000'000;
constexpr int kMaxHeight = 120; // of an expression, for example 1 + 1 + 1 ...

const std::map<std::string, std::string, std::less<>> kSimpleTypes{
    {"void", "void"}, {"bool", "bool"}, {"boolean", "bool"}, {"float", "float"}, {"double", "double"}, {"String", "String"}, {"byte", "unsigned char"},
    {"word", "unsigned short"}, {"int8_t", "signed char"}, {"uint8_t", "unsigned char"}, {"int16_t", "short"}, {"uint16_t", "unsigned short"}, {"int32_t", "int"},
    {"uint32_t", "unsigned int"}, {"int64_t", "long long"}, {"uint64_t", "unsigned long long"}, {"size_t", "unsigned int"}, {"auto", "auto"}, {"gpio_num_t", "int"}};
const std::set<std::string, std::less<>> kTypeWords{"int", "char", "short", "long", "unsigned", "signed"};
const std::set<std::string, std::less<>> kIgnored{"IRAM_ATTR", "ICACHE_RAM_ATTR", "ARDUINO_ISR_ATTR", "RTC_DATA_ATTR", "PROGMEM", "inline", "register", "extern", "volatile", "DRAM_ATTR", "explicit", "virtual"};
const std::set<std::string, std::less<>> kKeywords{"if", "else", "while", "do", "for", "switch", "case", "default", "break", "continue", "return", "goto", "struct", "class", "enum", "union", "typedef", "using",
                                                  "namespace", "template", "new", "delete", "operator", "const", "constexpr", "static", "sizeof", "true", "false", "this", "public", "private", "try", "catch", "throw", "protected", "friend", "asm"};

class Parser {
public:
  explicit Parser(std::vector<Token> tokens) : t_(std::move(tokens)) {}

  Tree run() {
    while (now().kind != TKind::End) {
      if (accept(";")) continue;
      topLevel();
    }
    return std::move(tree_);
  }

private:
  struct Deeper { // counts how far things are inside of each other
    explicit Deeper(Parser &p) : depth(p.depth_) {
      if (++depth > kMaxNesting) fail(p.now().line, "Too many things inside of each other here.");
    }
    ~Deeper() { --depth; }
    Deeper(const Deeper &) = delete;
    Deeper &operator=(const Deeper &) = delete;
    int &depth;
  };

  const Token &now(std::size_t ahead = 0) const { return t_[std::min(at_ + ahead, t_.size() - 1)]; }
  bool accept(std::string_view sign) {
    if (!now().is(sign)) return false;
    ++at_;
    return true;
  }
  bool acceptName(std::string_view name) {
    if (!now().isName(name)) return false;
    ++at_;
    return true;
  }
  static std::string shown(const Token &t) {
    switch (t.kind) {
    case TKind::End: return "the end of the program";
    case TKind::Text: return "\"" + t.text.substr(0, 30) + "\"";
    case TKind::Whole:
    case TKind::Real: return "this number";
    case TKind::Character: return "this character";
    default: return t.text;
    }
  }
  // The line before, if a sign is missing at its end.
  int lineBefore() const { return at_ > 0 ? t_[at_ - 1].line : now().line; }
  void expect(std::string_view sign, const std::string &where) {
    if (accept(sign)) return;
    if (sign == ";") fail(lineBefore(), "A semicolon ; is missing at the end of " + where + ".");
    if (sign == "}" && now().kind == TKind::End) fail(now().line, "A closing } is missing: the program ends inside of " + where + ".");
    fail(sign == ")" || sign == "]" ? lineBefore() : now().line, "A " + std::string(sign) + " is missing in " + where + ", before " + shown(now()) + ".");
  }
  std::string newName(const std::string &what) {
    const Token &t = now();
    if (t.kind != TKind::Name) fail(t.line, "The name of " + what + " is missing, before " + shown(t) + ".");
    if (kKeywords.contains(t.text) || kSimpleTypes.contains(t.text) || kTypeWords.contains(t.text)) fail(t.line, t.text + " has a meaning in the language and cannot be the name of " + what + ".");
    ++at_;
    return t.text;
  }

  // --- Types ---

  void skipIgnored() {
    while (now().kind == TKind::Name && kIgnored.contains(now().text)) ++at_;
  }
  bool startsType(std::size_t ahead = 0) const {
    while (now(ahead).kind == TKind::Name && (kIgnored.contains(now(ahead).text) || now(ahead).text == "const" || now(ahead).text == "constexpr" || now(ahead).text == "static")) ++ahead;
    if (now(ahead).kind != TKind::Name) return false;
    const std::string &name = now(ahead).text;
    if (name == "struct" || name == "enum") return true;
    if (now(ahead + 1).is("::")) return types_.contains(name + "::" + now(ahead + 2).text);
    return (kSimpleTypes.contains(name) || kTypeWords.contains(name) || types_.contains(name));
  }

  // Without * and &, which belong to each variable.
  TypeName type(bool *isStatic = nullptr) {
    TypeName result;
    std::string word, sign;
    int longs = 0;
    for (;; ++at_) {
      if (now().kind != TKind::Name) break;
      const std::string &name = now().text;
      if (name == "const" || name == "constexpr") {
        result.isConst = true;
      } else if (name == "static") {
        if (isStatic) *isStatic = true;
      } else if (kIgnored.contains(name) || ((name == "struct" || name == "enum") && word.empty())) {
        continue;
      } else if (name == "unsigned" || name == "signed") {
        sign = name;
      } else if (name == "long") {
        ++longs;
      } else if (name == "int" || name == "char" || name == "short") {
        if (word.empty() || word == "int") word = name;
        else if (name != "int") fail(now().line, "This type is not possible.");
      } else if (word.empty() && sign.empty() && longs == 0 && (kSimpleTypes.contains(name) || types_.contains(name))) {
        const auto it = kSimpleTypes.find(name);
        word = it != kSimpleTypes.end() ? it->second : name;
        ++at_;
        while (now().is("::") && types_.contains(word + "::" + now(1).text)) word += "::" + now(1).text, at_ += 2;
        if (word == "imu::Vector" && now().is("<") && now(2).is(">")) { // of the library for the BNO055
          if (now(1).text != "3" && now(1).whole != 3) fail(now().line, "In the simulator, an imu::Vector has 3 numbers: imu::Vector<3>");
          at_ += 3;
        }
        while (acceptName("const")) result.isConst = true;
        if (const auto alias = aliases_.find(word); alias != aliases_.end()) {
          const bool isConst = result.isConst;
          result = alias->second;
          result.isConst = result.isConst || isConst;
        } else {
          result.name = word;
        }
        return result;
      } else {
        break;
      }
    }
    if (word.empty() && sign.empty() && longs == 0) fail(now().line, "A type is missing before " + shown(now()) + ".");
    if (word == "char") result.name = sign.empty() ? "char" : sign + " char";
    else if (word == "short") result.name = sign == "unsigned" ? "unsigned short" : "short";
    else if (longs >= 2) result.name = sign == "unsigned" ? "unsigned long long" : "long long";
    else if (longs == 1 && now().isName("double")) ++at_, result.name = "double";
    else result.name = sign == "unsigned" ? "unsigned int" : "int"; // long has 32 bits, too
    return result;
  }
  void pointers(TypeName &type) {
    while (now().is("*") || now().isName("const")) type.pointers += accept("*") ? 1 : (++at_, 0);
    if (accept("&")) type.isReference = true;
    skipIgnored();
  }

  // --- Declarations ---

  void add(Tree::Item::Kind kind, std::size_t index) { tree_.items.push_back({kind, index}); }

  void topLevel() {
    const Token &t = now();
    if (t.isName("typedef") || t.isName("using")) return otherName();
    if (t.isName("template") || t.isName("namespace") || t.isName("union")) fail(t.line, t.text + " is not supported in the simulator yet.");
    if (t.is("}")) fail(t.line, "There is one } too many, or a { is missing before.");
    if (t.isName("class")) return structure();
    if (t.kind == TKind::Name && classes_.contains(t.text) && now(1).is("::")) {
      if (now(2).is("~")) fail(t.line, kNoDestructor);
      if (now(2).isName(t.text) && now(3).is("(")) {
        const std::string owner = t.text;
        at_ += 3;
        return keep(function(t.line, {}, owner, owner));
      }
    }
    if (t.isName("struct") && (now(1).is("{") || now(2).is("{") || now(2).is(":"))) return structure();
    if (t.isName("enum")) {
      std::size_t ahead = 1;
      while (now(ahead).kind == TKind::Name || now(ahead).is(":")) ++ahead;
      if (now(ahead).is("{")) {
        const TypeName base = enumeration("");
        return void(accept(";") || (variablesOf(base, "enum"), true));
      }
    }
    if (!startsType()) {
      if (t.kind == TKind::Name && !kKeywords.contains(t.text) && now(1).kind == TKind::Name) unknownType(t);
      if (t.kind == TKind::Name) fail(t.line, t.text + " cannot stand here. Instructions belong inside of a function such as setup() or loop().");
      fail(t.line, shown(t) + " cannot stand here, outside of a function.");
    }
    bool isStatic = false;
    const TypeName base = type(&isStatic);
    if (accept(";")) return;
    TypeName first = base;
    pointers(first);
    const int line = now().line;
    std::string owner;
    if (now().kind == TKind::Name && classes_.contains(now().text) && now(1).is("::")) owner = now().text, at_ += 2;
    if (now().isName("operator")) fail(line, "operator is not supported in the simulator yet.");
    std::string name = newName("a variable or function");
    // int x(5); is a variable, int f(int a) and int f() are functions.
    if (now().is("(") && (now(1).is(")") || (startsType(1) && !now(2).is("(")))) return keep(function(line, std::move(first), name, owner));
    if (!owner.empty()) name = owner + "::" + name;
    variables(tree_.variables, base, std::move(first), name, line, isStatic);
    expect(";", "this variable");
  }

  void keep(Function f) {
    add(Tree::Item::Kind::Function, tree_.functions.size());
    tree_.functions.push_back(std::move(f));
  }

  [[noreturn]] void unknownType(const Token &t) const {
    const std::string_view header = headerOf(t.text);
    fail(t.line, "The type " + t.text + " is unknown." + (header.empty() ? "" : " It needs its library. Write at the top: #include <" + std::string(header) + ">"));
  }

  // typedef struct { ... } Name;   typedef int Name;   using Name = int;
  void otherName() {
    const int line = now().line;
    if (acceptName("using")) {
      const std::string name = newName("a type");
      expect("=", "using");
      if (!startsType()) unknownType(now());
      TypeName type_ = type();
      pointers(type_);
      types_.insert(name);
      aliases_[name] = type_;
      return expect(";", "using");
    }
    ++at_;
    const bool isStruct = now().isName("struct");
    if ((isStruct || now().isName("enum")) && (now(1).is("{") || now(2).is("{"))) {
      // The name at the end is the one that everybody uses.
      std::size_t end = at_;
      int open = 0;
      for (; t_[end].kind != TKind::End; ++end) {
        if (t_[end].is("{")) ++open;
        if (t_[end].is("}") && --open == 0) break;
      }
      const Token after = t_[std::min(end + 1, t_.size() - 1)];
      if (after.kind != TKind::Name) fail(after.line, "The name of this type is missing after its }.");
      if (isStruct) {
        structure(after.text);
      } else {
        TypeName base = enumeration("");
        types_.insert(after.text);
        aliases_[after.text] = base;
      }
      ++at_; // the name
      return expect(";", "this typedef");
    }
    if (!startsType()) unknownType(now());
    TypeName base = type();
    pointers(base);
    const std::string name = newName("a type");
    if (accept("[")) {
      if (now().kind != TKind::Whole || now().whole < 1 || now().whole > 65536) fail(line, "This typedef needs a number in its [ ].");
      base.array = static_cast<std::uint32_t>(now().whole);
      ++at_;
      expect("]", "this typedef");
    }
    types_.insert(name);
    aliases_[name] = base;
    expect(";", "this typedef");
  }

  // After the name. The same for functions of a class; a constructor has the name of its class.
  Function function(int line, TypeName result, const std::string &name, const std::string &owner) {
    Function f{line, std::move(result), name, {}, nullptr};
    f.owner = owner;
    expect("(", "this function");
    if (now().isName("void") && now(1).is(")")) ++at_;
    while (!now().is(")")) {
      if (!startsType()) fail(now().line, "A type is missing before " + shown(now()) + ".");
      Variable p;
      p.type = type();
      pointers(p.type);
      p.line = now().line;
      if (now().is("(")) fail(p.line, "Functions as parameters are not supported in the simulator yet.");
      if (now().kind == TKind::Name) p.name = newName("a parameter");
      if (now().is("[")) { // the same as a pointer
        sizes(p);
        if (p.sizes.size() > 1) fail(p.line, "Only one [] is supported for a parameter.");
        p.sizes.clear();
        ++p.type.pointers;
      }
      if (accept("=")) p.start = assignment();
      f.parameters.push_back(std::move(p));
      if (!accept(",")) break;
    }
    expect(")", "this function");
    skipIgnored();
    if (!owner.empty())
      while (acceptName("const") || acceptName("override") || acceptName("noexcept")) {}
    if (f.isConstructor() && accept(":")) {
      do {
        Function::Start start{now().line, newName("a field"), {}};
        if (now().kind != TKind::Sign || (now().text != "(" && now().text != "{")) fail(now().line, "The field " + start.field + " needs its value in ( ).");
        const std::string_view end = now().is("(") ? ")" : "}";
        ++at_;
        while (!now().is(end)) {
          start.values.push_back(assignment());
          if (!accept(",")) break;
        }
        expect(end, "the value of " + start.field);
        f.starts.push_back(std::move(start));
      } while (accept(","));
      if (!now().is("{")) fail(lineBefore(), "A { is missing after the values of the fields.");
    }
    if (!accept(";")) {
      if (!now().is("{")) fail(lineBefore(), "A { is missing after the head of the function " + name + ".");
      f.body = block("the function " + name);
    }
    return f;
  }

  void sizes(Variable &v) {
    while (accept("[")) {
      v.sizes.push_back(now().is("]") ? nullptr : expression());
      expect("]", "the size of an array");
    }
  }

  // The rest after type and name of the first one.
  void variables(std::vector<Variable> &list, const TypeName &base, TypeName first, std::string name, int line, bool isStatic) {
    for (TypeName type = std::move(first);;) {
      Variable v{line, type, std::move(name), {}, nullptr, isStatic};
      sizes(v);
      if (accept("=")) v.start = now().is("{") ? list_() : assignment();
      else if (now().is("{")) v.start = list_();
      else if (accept("(")) {
        v.start = make(EKind::Cast, line);
        v.start->type = v.type;
        arguments(*v.start);
        const bool isObject = v.type.name == "String" || (classes_.contains(v.type.name) && v.type.pointers == 0);
        if (!isObject && v.start->parts.size() == 1 && v.sizes.empty()) v.start = std::move(v.start->parts[0]);
      }
      if (&list == &tree_.variables) add(Tree::Item::Kind::Variable, list.size());
      list.push_back(std::move(v));
      if (!accept(",")) return;
      type = base;
      pointers(type);
      line = now().line;
      name = newName("a variable");
    }
  }

  // `chosen`: the name that a typedef gives it at its end, which is still to come.
  void structure(const std::string &chosen = {}) {
    const Deeper deeper(*this);
    const int line = now().line;
    bool isPrivate = now().isName("class");
    ++at_;
    std::string tag = now().is("{") ? "" : newName("a struct");
    if (!chosen.empty()) tag = chosen;
    Structure s{line, std::move(tag), {}};
    if (s.name.empty()) fail(line, "A struct needs a name.");
    // Only some classes of our own libraries can be the start of another one: their
    // text is read once more inside of it.
    std::vector<Token> other;
    if (accept(":")) {
      if (!acceptName("public")) acceptName("private");
      const auto it = bases_.find(now().text);
      if (it == bases_.end() && now().isName("Print")) fail(line, "Print needs its library. Write at the top: #include <Print.h>");
      if (it == bases_.end()) fail(line, "A class that is made from another one is not supported in the simulator yet. Only Print can be the other one.");
      other = it->second;
      ++at_;
    }
    if (types_.contains(s.name)) fail(line, s.name + " is defined twice.");
    types_.insert(s.name);
    classes_.insert(s.name);
    expect("{", "this struct");
    const std::size_t begin = at_, ownPart = at_ + other.size();
    if (t_.size() + other.size() > kMaxTokens) fail(line, "The program is too long.");
    t_.insert(t_.begin() + static_cast<std::ptrdiff_t>(at_), other.begin(), other.end());
    const bool privateAtFirst = isPrivate;
    std::vector<Function> functions;
    std::size_t given = 0; // so many of them come from the other class, and can be replaced
    std::vector<std::string> inside; // structs inside of this one
    const auto take = [&](Function f, bool isStatic) {
      const auto end = functions.begin() + static_cast<std::ptrdiff_t>(given);
      const auto old = std::find_if(functions.begin(), end, [&f](const Function &o) {
        return o.name == f.name && std::equal(o.parameters.begin(), o.parameters.end(), f.parameters.begin(), f.parameters.end(), [](const Variable &a, const Variable &b) { return a.type.name == b.type.name && a.type.pointers == b.type.pointers; });
      });
      if (old != end) functions.erase(old), --given;
      if (at_ <= ownPart) ++given;
      f.isInside = true;
      f.isStatic = isStatic;
      f.isPrivate = isPrivate;
      functions.push_back(std::move(f));
    };
    while (true) {
      if (at_ == ownPart) isPrivate = privateAtFirst;
      if (accept("}")) break;
      if (now().kind == TKind::End) expect("}", "the struct " + s.name);
      if ((now().isName("public") || now().isName("private") || now().isName("protected")) && now(1).is(":")) {
        isPrivate = !now().isName("public");
        at_ += 2;
        continue;
      }
      if (accept(";")) continue;
      if (!other.empty() && now().isName("using") && now(2).is("::")) { // using Print::write;
        at_ += 4;
        continue;
      }
      for (const char *word : {"friend", "template", "typedef", "using", "union", "class"})
        if (now().isName(word)) fail(now().line, std::string(word) + " inside of a class is not supported in the simulator yet.");
      if (now().isName("struct") && now(1).kind == TKind::Name && now(2).is("{")) { // its full name is Owner::Name
        const std::string inner = now(1).text, full = s.name + "::" + inner;
        const auto hidden = types_.contains(inner) && !aliases_.contains(inner);
        structure(full);
        if (hidden) fail(now().line, "The name " + inner + " is used twice for a type. Choose another one for the struct inside of " + s.name + ".");
        types_.insert(inner);
        TypeName type;
        type.name = full;
        aliases_[inner] = type;
        inside.push_back(inner);
        continue;
      }
      skipIgnored();
      if (now().is("~")) fail(now().line, kNoDestructor);
      if (now().isName(s.name.substr(s.name.rfind(':') + 1)) && now(1).is("(")) {
        const int at = now().line;
        ++at_;
        s.hasConstructor = true;
        take(function(at, {}, s.name, s.name), false);
        continue;
      }
      bool isStatic = false;
      TypeName base;
      if (now().isName("enum") && (now(1).is("{") || now(2).is("{") || now(3).is("{"))) {
        base = enumeration(s.name);
        if (accept(";")) continue;
      } else {
        if (!startsType()) {
          if (now().kind == TKind::Name && !kKeywords.contains(now().text) && now(1).kind == TKind::Name) unknownType(now());
          fail(now().line, "A type is missing before " + shown(now()) + ".");
        }
        base = type(&isStatic);
      }
      TypeName first = base;
      pointers(first);
      const int fieldLine = now().line;
      if (now().isName("operator")) fail(fieldLine, "operator is not supported in the simulator yet.");
      const std::string name = newName("a field");
      if (now().is("(")) {
        take(function(fieldLine, std::move(first), name, s.name), isStatic);
        continue;
      }
      const std::size_t before = s.fields.size();
      variables(s.fields, base, std::move(first), name, fieldLine, isStatic);
      for (std::size_t i = before; i < s.fields.size(); ++i) s.fields[i].isPrivate = isPrivate;
      expect(";", "this field");
    }
    if (t_[begin - 1].line == 0 && (s.name == "Print" || s.name == "Adafruit_GFX"))
      bases_[s.name].assign(t_.begin() + static_cast<std::ptrdiff_t>(begin), t_.begin() + static_cast<std::ptrdiff_t>(at_ - 1));
    if (t_[begin - 1].line == 0) // of a library: outside, only the full name counts
      for (const std::string &name : inside) types_.erase(name), aliases_.erase(name);
    TypeName type;
    type.name = s.name;
    add(Tree::Item::Kind::Structure, tree_.structures.size());
    tree_.structures.push_back(std::move(s));
    for (Function &f : functions) keep(std::move(f));
    if (chosen.empty() && !accept(";")) variablesOf(type, "struct " + type.name);
  }

  // Up to its }. The rest can be variables of this type.
  TypeName enumeration(const std::string &owner) {
    Enumeration e{now().line, "", owner, false, {}};
    ++at_;
    if (acceptName("class") || acceptName("struct")) e.isClass = true;
    if (now().kind == TKind::Name) e.name = newName("an enum");
    if (accept(":")) type();
    if (!e.name.empty()) {
      types_.insert(e.name);
      if (!owner.empty()) types_.insert(owner + "::" + e.name);
    }
    expect("{", "this enum");
    while (!now().is("}")) {
      std::string name = newName("a value");
      ExpressionPtr value = accept("=") ? assignment() : nullptr;
      e.values.emplace_back(std::move(name), std::move(value));
      if (!accept(",")) break;
    }
    expect("}", "this enum");
    TypeName base;
    base.name = e.name.empty() ? "int" : e.name;
    add(Tree::Item::Kind::Enumeration, tree_.enumerations.size());
    tree_.enumerations.push_back(std::move(e));
    return base;
  }

  // struct A { ... } a, b;
  void variablesOf(const TypeName &base, const std::string &what) {
    TypeName first = base;
    pointers(first);
    const int line = now().line;
    if (now().kind != TKind::Name) fail(lineBefore(), "A semicolon ; is missing after the } of the " + what + ".");
    const std::string name = newName("a variable");
    variables(tree_.variables, base, std::move(first), name, line, false);
    expect(";", "this variable");
  }

  // --- Statements ---

  static StatementPtr makeStatement(SKind kind, int line) { return std::make_unique<Statement>(Statement{kind, line, nullptr, nullptr, {}, {}}); }

  StatementPtr block(const std::string &where) {
    const Deeper deeper(*this);
    auto s = makeStatement(SKind::Block, now().line);
    expect("{", where);
    while (!accept("}")) {
      if (now().kind == TKind::End) expect("}", where);
      s->inner.push_back(statement());
    }
    return s;
  }

  ExpressionPtr condition(const std::string &name) {
    expect("(", name);
    ExpressionPtr value = expression();
    if (value->kind == EKind::Assign && value->text.empty() && (value->parts[1]->kind == EKind::Whole || value->parts[1]->kind == EKind::Name) && name != "for")
      fail(value->line, "One = stores a value. To compare, write ==");
    expect(")", name);
    return value;
  }
  // An empty body is nearly always a mistake.
  StatementPtr body(const std::string &name) {
    if (now().is(";") && now().line == lineBefore() && now(1).is("{")) fail(now().line, "The semicolon after " + name + "(...) ends it here. Remove it.");
    return statement();
  }

  StatementPtr declaration() {
    auto s = makeStatement(SKind::Declaration, now().line);
    bool isStatic = false;
    const TypeName base = type(&isStatic);
    TypeName first = base;
    pointers(first);
    const int line = now().line;
    const std::string name = newName("a variable");
    if (now().is("(") && now(1).is(")") && now(2).is("{")) fail(line, "The function " + name + " is inside of another one. A } is missing before it.");
    if (now().is("(") && startsType(1)) fail(line, "The function " + name + " is inside of another one. A } is missing before it.");
    if (now().is("(") && now(1).is(")")) fail(line, "A variable has no () after its name.");
    variables(s->variables, base, std::move(first), name, line, isStatic);
    return s;
  }

  StatementPtr statement() {
    const Deeper deeper(*this);
    const Token &t = now();
    const int line = t.line;
    if (t.is("{")) return block("a block");
    if (accept(";")) return makeStatement(SKind::Empty, line);
    if (t.kind == TKind::Name) {
      if (acceptName("if")) {
        auto s = makeStatement(SKind::If, line);
        s->value = condition("if");
        s->inner.push_back(body("if"));
        if (acceptName("else")) s->inner.push_back(statement());
        return s;
      }
      if (t.isName("else")) fail(line, "This else has no if. Is there a semicolon or a } too many before it?");
      if (acceptName("while")) {
        auto s = makeStatement(SKind::While, line);
        s->value = condition("while");
        s->inner.push_back(body("while"));
        return s;
      }
      if (acceptName("do")) {
        auto s = makeStatement(SKind::DoWhile, line);
        s->inner.push_back(statement());
        if (!acceptName("while")) fail(now().line, "A do needs a while at its end.");
        s->value = condition("while");
        expect(";", "this do while");
        return s;
      }
      if (acceptName("for")) return forLoop(line);
      if (acceptName("switch")) {
        auto s = makeStatement(SKind::Switch, line);
        s->value = condition("switch");
        s->inner.push_back(block("this switch"));
        return s;
      }
      if (acceptName("case") || acceptName("default")) {
        auto s = makeStatement(t_[at_ - 1].isName("case") ? SKind::Case : SKind::Default, line);
        if (s->kind == SKind::Case) s->value = choice();
        expect(":", "this case");
        return s;
      }
      if (acceptName("break") || acceptName("continue")) {
        auto s = makeStatement(t_[at_ - 1].isName("break") ? SKind::Break : SKind::Continue, line);
        expect(";", s->kind == SKind::Break ? "break" : "continue");
        return s;
      }
      if (acceptName("return")) {
        auto s = makeStatement(SKind::Return, line);
        if (!now().is(";")) s->value = now().is("{") ? list_() : expression();
        expect(";", "return");
        return s;
      }
      if (t.isName("struct") && now(2).is("{")) fail(line, "A struct inside of a function is not supported in the simulator yet. Put it before setup().");
      for (const char *word : {"goto", "delete", "try", "throw", "typedef", "using", "class", "asm"})
        if (t.isName(word)) fail(line, t.text + " is not supported in the simulator yet.");
      if (startsType() && !(now(1).is("(") || now(1).is("."))) {
        StatementPtr s = declaration();
        expect(";", "this variable");
        return s;
      }
      if (now(1).kind == TKind::Name && !kKeywords.contains(t.text) && !headerOf(t.text).empty()) unknownType(t);
      if (now(1).kind == TKind::Name && !kKeywords.contains(t.text)) fail(line, "The type " + t.text + " is unknown, or a sign is missing between " + t.text + " and " + now(1).text + ".");
    }
    auto s = makeStatement(SKind::Value, line);
    s->value = expression();
    if (s->value->kind == EKind::Binary && s->value->text == "==") fail(line, "Two == compare. To store a value, write one =");
    expect(";", "this line");
    return s;
  }

  StatementPtr forLoop(int line) {
    auto s = makeStatement(SKind::For, line);
    expect("(", "for");
    if (startsType()) {
      StatementPtr start = declaration();
      if (accept(":")) {
        s->kind = SKind::ForEach;
        s->variables = std::move(start->variables);
        s->value = expression();
        expect(")", "for");
        s->inner.push_back(body("for"));
        return s;
      }
      s->inner.push_back(std::move(start));
    } else {
      auto start = makeStatement(now().is(";") ? SKind::Empty : SKind::Value, now().line);
      if (start->kind == SKind::Value) start->value = expression();
      s->inner.push_back(std::move(start));
    }
    if (now().is(",")) fail(now().line, "The three parts of a for are separated by ; and not by a comma.");
    expect(";", "the first part of for");
    if (!now().is(";")) s->value = expression();
    expect(";", "the second part of for");
    if (!now().is(")")) s->after = expression();
    expect(")", "for");
    s->inner.push_back(body("for"));
    return s;
  }

  // --- Expressions ---

  static ExpressionPtr make(EKind kind, int line, std::string text = {}) {
    auto e = std::make_unique<Expression>();
    e->kind = kind;
    e->line = line;
    e->text = std::move(text);
    return e;
  }
  template <typename... Parts> static ExpressionPtr make(EKind kind, int line, std::string text, Parts... parts) {
    ExpressionPtr e = make(kind, line, std::move(text));
    (add(*e, std::move(parts)), ...);
    return e;
  }
  static void add(Expression &e, ExpressionPtr part) {
    e.height = std::max(e.height, part->height + 1);
    if (e.height > kMaxHeight) fail(part->line, "This line is too long.");
    e.parts.push_back(std::move(part));
  }

  ExpressionPtr expression() {
    ExpressionPtr e = assignment();
    while (now().is(",")) {
      const int line = now().line;
      ++at_;
      e = make(EKind::Comma, line, "", std::move(e), assignment());
    }
    return e;
  }

  ExpressionPtr assignment() {
    const Deeper deeper(*this);
    ExpressionPtr left = choice();
    if (now().kind != TKind::Sign) return left;
    static const std::set<std::string, std::less<>> kSigns{"=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="};
    if (!kSigns.contains(now().text)) return left;
    const std::string sign = now().text.substr(0, now().text.size() - 1);
    const int line = now().line;
    ++at_;
    return make(EKind::Assign, line, sign, std::move(left), now().is("{") ? list_() : assignment());
  }

  ExpressionPtr choice() {
    ExpressionPtr test = binary(0);
    if (!now().is("?")) return test;
    const Deeper deeper(*this);
    const int line = now().line;
    ++at_;
    ExpressionPtr yes = expression();
    expect(":", "this ? :");
    return make(EKind::Choice, line, "", std::move(test), std::move(yes), assignment());
  }

  // Signs of this level and those that bind more.
  ExpressionPtr binary(std::size_t level) {
    static const std::map<std::string, std::size_t, std::less<>> kLevels{{"||", 0}, {"&&", 1}, {"|", 2}, {"^", 3}, {"&", 4}, {"==", 5}, {"!=", 5}, {"<", 6}, {">", 6}, {"<=", 6}, {">=", 6},
                                                                         {"<<", 7}, {">>", 7}, {"+", 8}, {"-", 8}, {"*", 9}, {"/", 9}, {"%", 9}};
    ExpressionPtr left = unary();
    while (now().kind == TKind::Sign) {
      const auto sign = kLevels.find(now().text);
      if (sign == kLevels.end() || sign->second < level) break;
      const int line = now().line;
      ++at_;
      ExpressionPtr right = binary(sign->second + 1);
      left = make(EKind::Binary, line, sign->first, std::move(left), std::move(right));
    }
    return left;
  }

  ExpressionPtr unary() {
    const Deeper deeper(*this);
    const int line = now().line;
    for (const char *sign : {"-", "+", "!", "~", "*", "&"})
      if (accept(sign)) return make(EKind::Unary, line, sign, unary());
    for (const char *sign : {"++", "--"})
      if (accept(sign)) return make(EKind::Before, line, sign, unary());
    if (now().is("(") && startsType(1) && !(now(2).is("(") || now(2).is("."))) {
      ++at_;
      ExpressionPtr e = make(EKind::Cast, line);
      e->type = type();
      pointers(e->type);
      expect(")", "this conversion");
      add(*e, unary());
      return e;
    }
    if (acceptName("sizeof")) {
      if (now().is("(") && startsType(1)) {
        ++at_;
        ExpressionPtr e = make(EKind::SizeOfType, line);
        e->type = type();
        pointers(e->type);
        expect(")", "sizeof");
        return e;
      }
      return make(EKind::SizeOfValue, line, "", unary());
    }
    if (now().isName("new")) fail(line, "new is not supported in the simulator yet. Use an array of a fixed size.");
    return postfix(primary());
  }

  void arguments(Expression &e) { // after the (
    while (!now().is(")")) {
      add(e, assignment());
      if (!accept(",")) break;
    }
    expect(")", "this call");
    if (e.parts.size() > 40) fail(e.line, "Too many values in one call.");
  }

  ExpressionPtr postfix(ExpressionPtr e) {
    for (int count = 0;; ++count) {
      if (count > kMaxNesting) fail(now().line, "This line is too long.");
      const int line = now().line;
      if (accept("(")) {
        e = make(EKind::Call, line, "", std::move(e));
        arguments(*e);
      } else if (accept("[")) {
        e = make(EKind::Index, line, "", std::move(e), expression());
        expect("]", "this index");
      } else if (now().is(".") || now().is("->")) {
        const bool arrow = now().is("->");
        ++at_;
        if (now().kind != TKind::Name) fail(line, "A name is missing after the point.");
        e = make(EKind::Member, line, now().text, std::move(e));
        e->arrow = arrow;
        ++at_;
      } else if (now().is("++") || now().is("--")) {
        e = make(EKind::After, line, now().text, std::move(e));
        ++at_;
      } else {
        return e;
      }
    }
  }

  ExpressionPtr primary() {
    const Token &t = now();
    const int line = t.line;
    if (t.isName("static_cast") || t.isName("reinterpret_cast") || t.isName("const_cast")) {
      ++at_;
      expect("<", "this conversion");
      ExpressionPtr e = make(EKind::Cast, line);
      e->type = type();
      pointers(e->type);
      expect(">", "this conversion");
      expect("(", "this conversion");
      add(*e, expression());
      expect(")", "this conversion");
      return e;
    }
    switch (t.kind) {
    case TKind::Whole:
    case TKind::Real: {
      ++at_;
      ExpressionPtr e = make(t.kind == TKind::Whole ? EKind::Whole : EKind::Real, line);
      e->whole = t.whole;
      e->real = t.real;
      e->isUnsigned = t.isUnsigned;
      e->isLong = t.isLong;
      e->isFloat = t.isFloat;
      return e;
    }
    case TKind::Character: {
      ++at_;
      ExpressionPtr e = make(EKind::Character, line);
      e->whole = t.whole;
      return e;
    }
    case TKind::Text: {
      ExpressionPtr e = make(EKind::Text, line);
      while (now().kind == TKind::Text) e->text += t_[at_++].text;
      return e;
    }
    case TKind::Name:
      if (startsType() && (now(1).is("(") || now(1).is("{") || (now(1).is("::") && (now(3).is("(") || now(3).is("<"))) || kTypeWords.contains(t.text))) { // int(x)
        ExpressionPtr e = make(EKind::Cast, line);
        e->type = type();
        if (now().is("{")) {
          add(*e, list_());
          return e;
        }
        expect("(", "this conversion");
        arguments(*e);
        return e;
      }
      if (kKeywords.contains(t.text) && t.text != "true" && t.text != "false" && t.text != "this") fail(line, t.text + " cannot stand here.");
      {
        std::string name = t_[at_++].text;
        for (int count = 0; now().is("::") && count < 3; ++count) {
          ++at_;
          if (now().kind != TKind::Name) fail(line, "A name is missing after ::");
          name += "::" + t_[at_++].text;
        }
        return make(EKind::Name, line, name);
      }
    case TKind::Sign:
      if (accept("(")) {
        ExpressionPtr e = expression();
        expect(")", "this calculation");
        return e;
      }
      if (t.text == "[") fail(line, "Functions without a name, with [], are not supported in the simulator yet.");
      break;
    case TKind::End: break;
    }
    if (t.is(")") || t.is(";") || t.is("}") || t.kind == TKind::End) fail(lineBefore(), "Something is missing before " + shown(t) + ".");
    fail(line, shown(t) + " cannot stand here.");
  }

  ExpressionPtr list_() {
    const Deeper deeper(*this);
    ExpressionPtr e = make(EKind::List, now().line);
    expect("{", "this list");
    while (!now().is("}")) {
      if (now().is(".")) fail(now().line, "Names inside of a list are not supported in the simulator yet. Write only the values.");
      add(*e, now().is("{") ? list_() : assignment());
      if (!accept(",")) break;
    }
    expect("}", "this list");
    return e;
  }

  std::vector<Token> t_;
  std::size_t at_ = 0;
  int depth_ = 0;
  static constexpr const char *kNoDestructor = "A function that ends an object, with ~, is not supported in the simulator yet.";

  std::set<std::string, std::less<>> types_; // structs, enums and typedefs so far
  std::set<std::string, std::less<>> classes_; // of those the structs and classes
  std::map<std::string, std::vector<Token>> bases_; // what stands in the { } of classes that others can start with
  std::map<std::string, TypeName, std::less<>> aliases_; // what a typedef stands for
  Tree tree_;
};

} // namespace

Tree parse(std::vector<Token> tokens) { return Parser(std::move(tokens)).run(); }

} // namespace mcu
