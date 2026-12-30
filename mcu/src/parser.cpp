// SPDX-License-Identifier: GPL-3.0-or-later
#include "parser.h"
#include "arduino.h"
#include "library.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>

namespace mcu {
namespace {

using EKind = Expression::Kind;
using SKind = Statement::Kind;
using TKind = Token::Kind;

// So that no text can use up the memory for calls.
constexpr int kMaxNesting = 100;
constexpr std::size_t kMaxTokens = 2'000'000;
constexpr std::size_t kMaxInstances = 400; // of templates
constexpr int kMaxInstanceDepth = 30;
constexpr int kMaxHeight = 120; // of an expression, for example 1 + 1 + 1 ...

const std::map<std::string, std::string, std::less<>> kSimpleTypes{
    {"void", "void"}, {"bool", "bool"}, {"boolean", "bool"}, {"float", "float"}, {"double", "double"}, {"String", "String"}, {"byte", "unsigned char"},
    {"word", "unsigned short"}, {"int8_t", "signed char"}, {"uint8_t", "unsigned char"}, {"int16_t", "short"}, {"uint16_t", "unsigned short"}, {"int32_t", "int"},
    {"uint32_t", "unsigned int"}, {"int64_t", "long long"}, {"uint64_t", "unsigned long long"}, {"size_t", "unsigned int"}, {"auto", "auto"}, {"gpio_num_t", "int"}};
const std::set<std::string, std::less<>> kTypeWords{"int", "char", "short", "long", "unsigned", "signed"};
const std::set<std::string, std::less<>> kIgnored{"IRAM_ATTR", "ICACHE_RAM_ATTR", "ARDUINO_ISR_ATTR", "RTC_DATA_ATTR", "PROGMEM", "inline", "register", "extern", "volatile", "DRAM_ATTR", "explicit", "virtual"};
// Those of the standard library that we have, and where. The parser calls them std.name.
const std::map<std::string, std::string, std::less<>> kStandard{{"vector", "vector"}, {"initializer_list", "vector"}, {"array", "array"}, {"pair", "utility"}, {"make_pair", "utility"}, {"function", ""}, {"move", ""}, {"accumulate", "numeric"},
    {"sort", "algorithm"}, {"swap", "algorithm"}, {"reverse", "algorithm"}, {"fill", "algorithm"}, {"find", "algorithm"}, {"count", "algorithm"}, {"min_element", "algorithm"}, {"max_element", "algorithm"}};
const std::set<std::string, std::less<>> kKeywords{"if", "else", "while", "do", "for", "switch", "case", "default", "break", "continue", "return", "goto", "struct", "class", "enum", "union", "typedef", "using",
                                                  "namespace", "template", "new", "delete", "operator", "const", "constexpr", "static", "sizeof", "true", "false", "this", "public", "private", "try", "catch", "throw", "protected", "friend", "asm"};

class Parser : public Source {
public:
  Parser(std::vector<Token> tokens, const Board &board) : board_(board), t_(standard(std::move(tokens))) {
    while (now().kind != TKind::End) {
      if (accept(";")) continue;
      topLevel();
    }
  }

  const std::vector<Pattern> *patterns(const std::string &name) const override {
    const auto it = functionPatterns_.find(name);
    return it == functionPatterns_.end() ? nullptr : &it->second;
  }
  std::string make(const std::string &name, std::size_t pattern, const std::vector<TypeName> &arguments, int line) override {
    const FunctionTemplate &f = functionTemplates_.at(name)[pattern];
    const std::string full = instanceName(name + (pattern > 0 ? "." + std::to_string(pattern) : ""), arguments);
    if (made_.contains(full)) return full;
    instance(full, line, [&] {
      within(substituted(f.tokens, f.names, arguments, {}, {}), [&] {
        TypeName result = type();
        pointers(result);
        const int at = now().line;
        if (now().isName("operator")) operatorName(result);
        else ++at_;
        Function made = functionOf(at, std::move(result), f.owner.empty() ? full : full.substr(f.owner.size() + 2), f.owner);
        made.isInside = !f.owner.empty();
        made.isStatic = f.isStatic, made.isPrivate = f.isPrivate, made.isProtected = f.isProtected;
        keep(std::move(made));
      });
    });
    return full;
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
  std::string shown(const Token &t) const {
    switch (t.kind) {
    case TKind::End: return "the end of the program";
    case TKind::Text: return "\"" + t.text.substr(0, 30) + "\"";
    case TKind::Whole:
    case TKind::Real: return "this number";
    case TKind::Character: return "this character";
    default:
      if (const auto alias = aliases_.find(t.text); t.text.starts_with("#") && alias != aliases_.end()) return spelled(alias->second);
      return t.text;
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
    while (now().kind == TKind::Name && kIgnored.contains(now().text)) kept_ = kept_ || now().text == "RTC_DATA_ATTR", ++at_;
  }
  bool startsType(std::size_t ahead = 0) const {
    while (now(ahead).kind == TKind::Name && (kIgnored.contains(now(ahead).text) || now(ahead).text == "const" || now(ahead).text == "constexpr" || now(ahead).text == "static")) ++ahead;
    if (now(ahead).kind != TKind::Name) return false;
    const std::string &name = now(ahead).text;
    if (name == "struct" || name == "enum") return true;
    if (now(ahead + 1).is("::")) return types_.contains(resolved(name) + "::" + now(ahead + 2).text);
    if (now(ahead + 1).is("<") && (classTemplates_.contains(name) || name == "std.function")) return true;
    return (kSimpleTypes.contains(name) || kTypeWords.contains(name) || types_.contains(name));
  }

  // Without * and &, which belong to each variable.
  TypeName type(bool *isStatic = nullptr, bool *isExtern = nullptr) {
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
      } else if (name == "extern" && isExtern) {
        *isExtern = true;
      } else if (kIgnored.contains(name) || ((name == "struct" || name == "enum") && word.empty())) {
        kept_ = kept_ || name == "RTC_DATA_ATTR";
        continue;
      } else if (name == "unsigned" || name == "signed") {
        sign = name;
      } else if (name == "long") {
        ++longs;
      } else if (name == "int" || name == "char" || name == "short") {
        if (word.empty() || word == "int") word = name;
        else if (name != "int") fail(now().line, "This type is not possible.");
      } else if (word.empty() && sign.empty() && longs == 0 && now(1).is("<") && (classTemplates_.contains(name) || name == "std.function")) {
        const bool isConst = result.isConst;
        result = name == "std.function" ? holder() : ofTemplate();
        while (acceptName("const")) result.isConst = true;
        result.isConst = result.isConst || isConst;
        while (now().is("::") && types_.contains(result.name + "::" + now(1).text)) result.name += "::" + now(1).text, at_ += 2;
        return result;
      } else if (word.empty() && sign.empty() && longs == 0 && (kSimpleTypes.contains(name) || types_.contains(name))) {
        const auto it = kSimpleTypes.find(name);
        word = it != kSimpleTypes.end() ? it->second : name;
        ++at_;
        if (now().is("::")) word = resolved(word);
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
          return result;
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

  // What a typedef of a class stands for.
  std::string resolved(const std::string &name) const {
    const auto alias = aliases_.find(name);
    return alias == aliases_.end() || alias->second.pointers > 0 || alias->second.function ? name : alias->second.name;
  }

  // --- Types of functions ---

  bool startsFunction() const { return now().is("(") && now(1).is("*"); }

  // The ( ) with the types of the parameters.
  TypeName shape(TypeName result, bool holds) {
    const Deeper deeper(*this);
    auto f = std::make_shared<FunctionShape>();
    f->result = std::move(result);
    f->holds = holds;
    for (Variable &p : parameters("this type")) f->parameters.push_back(std::move(p.type));
    TypeName type;
    type.function = std::move(f);
    return type;
  }
  // std::function<int(float)>
  TypeName holder() {
    ++at_;
    expect("<", "std::function");
    TypeName result = type();
    pointers(result);
    result = shape(std::move(result), true);
    closeAngle("std::function");
    return result;
  }

  struct Declarator {
    int line = 0;
    TypeName type = {};
    std::string name = {};
    std::vector<ExpressionPtr> sizes = {};
  };
  // Up to the ) after the parameters: (*name)(int), (*name[3])(int), (*)(int)
  Declarator functionPointer(TypeName result) {
    Declarator d;
    at_ += 2;
    if (now().is("*")) fail(now().line, "A pointer to a pointer to a function is not supported in the simulator.");
    while (acceptName("const")) {}
    d.line = now().line;
    if (now().kind == TKind::Name) d.name = newName("a variable");
    sizes(d.sizes);
    expect(")", "this function pointer");
    d.type = shape(std::move(result), false);
    return d;
  }
  // * and & and the name, after the type.
  Declarator declarator(TypeName base, const std::string &what) {
    pointers(base);
    if (startsFunction()) {
      Declarator d = functionPointer(std::move(base));
      if (d.name.empty()) fail(d.line, "The name of " + what + " is missing.");
      return d;
    }
    Declarator d{now().line, std::move(base)};
    d.name = newName(what);
    return d;
  }

  // --- Templates ---

  struct Parameters { // of a template
    std::vector<std::string> names = {};
    std::vector<bool> isNumber = {};
    std::vector<TypeName> defaults = {}; // without a name if there is none
  };
  struct Template {
    Parameters names = {};
    std::vector<Token> tokens = {};
    std::string owner = {}; // the class that has this function
    bool isStatic = false, isPrivate = false, isProtected = false;
  };
  using FunctionTemplate = Template;
  struct ClassTemplate {
    Parameters names = {};
    std::vector<Token> tokens = {};
    std::vector<Template> members = {}; // those that are written outside of it
    std::vector<std::vector<TypeName>> instances = {};
  };

  static bool isGiven(const TypeName &type) { return !type.name.empty() || type.isNumber || type.function; }

  void closeAngle(const std::string &where) {
    if (now().is(">>")) return void(t_[at_].text = ">"); // the first of two
    expect(">", where);
  }

  // Reads other tokens for a while.
  template <typename Run> void within(std::vector<Token> tokens, Run run) {
    Token end;
    end.line = tokens.empty() ? 0 : tokens.back().line;
    tokens.push_back(end);
    tokens.swap(t_);
    const std::size_t at = std::exchange(at_, 0);
    run();
    at_ = at;
    tokens.swap(t_);
  }

  template <typename Run> void instance(const std::string &full, int line, Run run) {
    made_.insert(full);
    if (made_.size() > kMaxInstances || instanceDepth_ >= kMaxInstanceDepth) fail(line, "This template needs too many others of its kind. Does it use itself without an end?");
    ++instanceDepth_;
    const bool lazy = std::exchange(lazy_, true), pattern = std::exchange(isPattern_, false);
    try {
      run();
    } catch (Mistake &mistake) { // in one of our own libraries: the line that uses it is better than none
      if (mistake.message.line == 0) mistake.message.line = line;
      throw;
    }
    lazy_ = lazy, isPattern_ = pattern;
    --instanceDepth_;
  }

  static std::string instanceName(const std::string &name, const std::vector<TypeName> &arguments) {
    TypeName all;
    all.name = name;
    all.arguments = arguments;
    return spelled(all);
  }

  // A name that stands for this type in the tokens.
  std::string aliasOf(const TypeName &type) {
    const std::string name = "#" + spelled(type);
    aliases_.insert_or_assign(name, type);
    types_.insert(name);
    if (classes_.contains(type.name) && type.pointers == 0) classes_.insert(name);
    return name;
  }

  std::vector<Token> substituted(const std::vector<Token> &tokens, const Parameters &names, const std::vector<TypeName> &arguments, const std::string &self, const std::string &selfAlias) {
    std::vector<std::string> aliases;
    for (const TypeName &a : arguments) aliases.push_back(a.isNumber ? "" : aliasOf(a));
    std::vector<Token> result;
    result.reserve(tokens.size());
    for (std::size_t i = 0; i < tokens.size(); ++i) {
      const Token &t = tokens[i];
      result.push_back(t);
      if (t.kind != TKind::Name || (i > 0 && (tokens[i - 1].is(".") || tokens[i - 1].is("->") || tokens[i - 1].is("::")))) continue;
      if (t.text == self && !(i + 1 < tokens.size() && tokens[i + 1].is("<"))) result.back().text = selfAlias;
      const auto it = std::find(names.names.begin(), names.names.end(), t.text);
      if (it == names.names.end()) continue;
      const auto which = static_cast<std::size_t>(it - names.names.begin());
      if (!arguments[which].isNumber) {
        result.back().text = aliases[which];
        continue;
      }
      const std::int64_t v = arguments[which].number;
      const auto sign = [&](const char *text) {
        Token s;
        s.kind = TKind::Sign, s.line = t.line, s.text = text;
        result.push_back(s);
      };
      result.pop_back();
      if (v < 0) sign("("), sign("-");
      Token number;
      number.kind = TKind::Whole, number.line = t.line, number.whole = static_cast<std::uint64_t>(v < 0 ? -v : v);
      result.push_back(number);
      if (v < 0) sign(")");
    }
    instanceTokens_ += result.size();
    if (instanceTokens_ > kMaxTokens) fail(now().line, "The program is too long.");
    return result;
  }

  std::int64_t known(const Expression &e) const {
    const auto v = constantOf(e, [this](const std::string &name) -> std::optional<std::int64_t> {
      if (const auto it = numbers_.find(name); it != numbers_.end()) return it->second;
      if (const Constant *c = findConstant(name)) return c->value;
      if (const std::int64_t v = board_.constant(name); v >= 0) return v; // RGB_BUILTIN, SDA
      return std::nullopt;
    });
    if (!v) fail(e.line, "A number between < > must be known before the program runs.");
    return *v;
  }

  TypeName argument(bool isNumber) {
    if (!isNumber) {
      if (!startsType()) fail(now().line, "A type is missing between < >, before " + shown(now()) + ".");
      TypeName t = type();
      pointers(t);
      if (startsFunction()) t = functionPointer(std::move(t)).type;
      return t;
    }
    TypeName t;
    t.isNumber = true;
    if (isPattern_ && now().kind == TKind::Name && patternNumbers_.contains(now().text)) return t.name = now().text, ++at_, t;
    t.number = known(*binary(8)); // so that > ends it
    return t;
  }

  std::vector<TypeName> argumentsFor(const Parameters &names, const std::string &what, bool some) {
    const int line = now().line;
    expect("<", what);
    std::vector<TypeName> all;
    while (!now().is(">") && !now().is(">>")) {
      if (all.size() >= names.names.size()) fail(line, what + " has too many values between its < >.");
      all.push_back(argument(names.isNumber[all.size()]));
      if (!accept(",")) break;
    }
    closeAngle(what);
    while (all.size() < names.names.size() && isGiven(names.defaults[all.size()])) all.push_back(names.defaults[all.size()]);
    if (all.size() < names.names.size() && !some) fail(line, what + " needs " + std::to_string(names.names.size()) + (names.names.size() == 1 ? " value" : " values") + " between its < >.");
    return all;
  }

  // Of the functions Owner::name in all classes: the one with the most values between
  // its < >. Which class it is, only the compiler knows.
  const Parameters &namesFor(const std::string &name) const {
    const Parameters *most = nullptr;
    for (const auto &[full, all] : functionTemplates_)
      if (full.size() > name.size() + 2 && full.ends_with("::" + name))
        for (const Template &f : all)
          if (!most || f.names.names.size() > most->names.size()) most = &f.names;
    return *most;
  }

  // Name<...>, a class made from a template.
  TypeName ofTemplate() {
    const Deeper deeper(*this);
    const int line = now().line;
    const std::string name = t_[at_++].text;
    ClassTemplate &c = classTemplates_.at(name);
    TypeName result;
    std::vector<TypeName> arguments = argumentsFor(c.names, name, false);
    if (isPattern_) {
      result.name = name;
      result.arguments = std::move(arguments);
      return result;
    }
    result.name = instanceName(name, arguments);
    if (made_.contains(result.name)) return result;
    instance(result.name, line, [&] {
      c.instances.push_back(arguments);
      classes_.insert(result.name);
      const std::string self = aliasOf(result);
      within(substituted(c.tokens, c.names, arguments, name, self), [&] { structure(result.name, self, name, arguments); });
      for (std::size_t i = 0; i < c.members.size(); ++i) member(c.members[i], arguments);
    });
    return result;
  }
  void member(const Template &m, const std::vector<TypeName> &arguments) {
    within(substituted(m.tokens, m.names, arguments, {}, {}), [&] { topLevel(); });
  }

  // The position behind the > that belongs to this <, or 0.
  std::size_t afterAngle(std::size_t i) const {
    int open = 0;
    for (; t_[i].kind != TKind::End && !t_[i].is(";") && !t_[i].is("{"); ++i) {
      if (t_[i].is("<")) ++open;
      if (t_[i].is(">")) --open;
      if (t_[i].is(">>")) open -= 2;
      if (open <= 0) return i + 1;
    }
    return 0;
  }
  // The position behind Owner:: or Owner<...>::, or 0.
  std::size_t afterOwner(std::size_t i) const {
    if (t_[i].kind != TKind::Name) return 0;
    std::string name = resolved(t_[i].text);
    std::size_t next = i + 1;
    if (classTemplates_.contains(name)) {
      next = t_[next].is("<") ? afterAngle(next) : 0;
      return next > 0 && t_[next].is("::") ? next + 1 : 0;
    }
    if (!classes_.contains(name)) return 0;
    while (t_[next].is("::") && classes_.contains(name + "::" + t_[next + 1].text)) name += "::" + t_[next + 1].text, next += 2;
    return t_[next].is("::") ? next + 1 : 0;
  }
  std::string takeOwner() {
    const std::string owner = type().name;
    expect("::", "this function");
    return owner;
  }

  // After its last token, at the } or the ;
  std::size_t endOfDefinition() const {
    int open = 0;
    for (std::size_t i = at_; t_[i].kind != TKind::End; ++i) {
      if (t_[i].is("(") || t_[i].is("[") || t_[i].is("{")) ++open;
      if (t_[i].is(")") || t_[i].is("]") || t_[i].is("}")) --open;
      if (open == 0 && t_[i].is(";")) return i + 1;
      if (open == 0 && t_[i].is("}") && !t_[i + 1].is(",") && !t_[i + 1].is("{") && !t_[i + 1].is(";")) return i + 1;
    }
    fail(now().line, "A closing } is missing: the program ends inside of this template.");
  }

  // `inside`: of a function in the { } of a class, with its owner.
  void templates(const Template *inside = nullptr) {
    const int line = now().line;
    ++at_;
    Parameters names;
    expect("<", "this template");
    while (!now().is(">")) {
      const bool isType = now().isName("typename") || now().isName("class");
      if (isType) ++at_;
      else if (!startsType()) fail(now().line, "typename or int is missing in this template, before " + shown(now()) + ".");
      else type();
      if (now().is("...")) fail(now().line, "Templates with any number of values, with ..., are not supported in the simulator yet.");
      names.names.push_back(newName("a value of a template"));
      names.isNumber.push_back(!isType);
      names.defaults.push_back(accept("=") ? argument(!isType) : TypeName{});
      if (!accept(",")) break;
    }
    expect(">", "this template");
    if (inside && now().isName("static")) ++at_;
    if (names.names.empty()) fail(line, "A template for one special type, with template <>, is not supported in the simulator yet.");
    if (now().isName("using") || now().isName("template")) fail(line, "This kind of template is not supported in the simulator yet.");
    const std::size_t begin = at_, end = endOfDefinition();
    std::vector<Token> tokens(t_.begin() + static_cast<std::ptrdiff_t>(begin), t_.begin() + static_cast<std::ptrdiff_t>(end));
    at_ = end;
    if (inside && (tokens[0].isName("class") || tokens[0].isName("struct"))) fail(line, "A class template inside of a class is not supported in the simulator yet.");
    if (tokens[0].isName("class") || tokens[0].isName("struct")) {
      const std::string name = tokens[1].text;
      if (tokens[2].is(";")) return;
      if (tokens[1].kind != TKind::Name) fail(line, "The name of this template is missing.");
      if (tokens[2].is("<")) fail(line, "A template for special types is not supported in the simulator yet.");
      if (types_.contains(name) || !classTemplates_.emplace(name, ClassTemplate{names, std::move(tokens), {}, {}}).second) fail(line, name + " is defined twice.");
      return void(accept(";"));
    }
    // A function of a class template, written outside of it.
    std::string owner;
    for (std::size_t i = begin; !inside && i < end && !t_[i].is("(") && !t_[i].is("="); ++i)
      if (t_[i].kind == TKind::Name && classTemplates_.contains(t_[i].text) && afterOwner(i) > 0) owner = t_[i].text;
    if (!owner.empty()) {
      ClassTemplate &c = classTemplates_.at(owner);
      if (names.names.size() != c.names.names.size()) fail(line, "This template needs the same values between < > as the class " + owner + ".");
      c.members.push_back({names, std::move(tokens)});
      const Template last = c.members.back();
      for (std::size_t i = 0; i < c.instances.size(); ++i) {
        const std::vector<TypeName> arguments = c.instances[i];
        const bool lazy = std::exchange(lazy_, true);
        member(last, arguments);
        lazy_ = lazy;
      }
      return;
    }
    const bool isAnnounced = tokens.back().is(";");
    // Its head, with the names as they are.
    Pattern pattern{names.names, names.defaults, {}, 0, names.isNumber};
    std::vector<std::string> added;
    for (std::size_t i = 0; i < names.names.size(); ++i) {
      if (names.isNumber[i]) patternNumbers_.insert(names.names[i]);
      else if (types_.insert(names.names[i]).second) added.push_back(names.names[i]);
      else fail(line, "The name " + names.names[i] + " belongs to a type already. Choose another one for this template.");
    }
    isPattern_ = true;
    std::string name;
    within(tokens, [&] {
      if (!startsType()) unknownType(now());
      TypeName result = type();
      pointers(result);
      name = now().isName("operator") ? operatorName(result) : newName("a function");
      if (!now().is("(")) fail(line, "Templates are only possible for functions and classes.");
      for (const Variable &p : parameters("this function")) {
        pattern.parameters.push_back(p.type);
        if (!p.start) pattern.least = pattern.parameters.size();
      }
    });
    isPattern_ = false;
    patternNumbers_.clear();
    for (const std::string &n : added) types_.erase(n);
    if (isAnnounced) return;
    Template made = inside ? *inside : Template{};
    if (inside) templatesInside_.insert(name), name = inside->owner + "::" + name;
    made.names = names;
    made.tokens = std::move(tokens);
    functionPatterns_[name].push_back(std::move(pattern));
    functionTemplates_[name].push_back(std::move(made));
  }

  // --- Declarations ---

  void add(Tree::Item::Kind kind, std::size_t index) { tree.items.push_back({kind, index}); }

  void topLevel() {
    const Token &t = now();
    if (t.isName("typedef") || t.isName("using")) return void(otherName());
    if (t.isName("template")) return templates();
    if (t.isName("namespace") || t.isName("union")) fail(t.line, t.text + " is not supported in the simulator yet.");
    if (t.is("}")) fail(t.line, "There is one } too many, or a { is missing before.");
    if ((t.isName("class") || t.isName("struct")) && now(1).kind == TKind::Name && now(2).is(";")) { // only announced
      types_.insert(now(1).text), classes_.insert(now(1).text), tree.announced.insert(now(1).text);
      return void(at_ += 3);
    }
    if (t.isName("class")) return structure();
    if (const std::size_t after = afterOwner(at_); after > 0 && (t_[after].is("~") || t_[after].isName("operator") || t_[after + 1].is("("))) { // no type before it
      const std::string owner = takeOwner();
      if (now().is("~")) return destructor();
      if (now().isName("operator")) {
        TypeName result;
        const std::string name = operatorName(result);
        return keep(functionOf(t.line, result, name, owner));
      }
      ++at_;
      return keep(functionOf(t.line, {}, owner, owner));
    }
    if (t.isName("struct") && (now(1).is("{") || now(2).is("{") || now(2).is(":") || now(2).isName("final"))) return structure();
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
    bool isStatic = false, isExtern = false;
    const TypeName base = type(&isStatic, &isExtern);
    if (accept(";")) return;
    TypeName first = base;
    pointers(first);
    if (startsFunction()) {
      Declarator d = functionPointer(std::move(first));
      if (d.name.empty()) fail(d.line, "The name of a variable is missing.");
      variables(tree.variables, base, std::move(d), isStatic, isExtern);
      return expect(";", "this variable");
    }
    const int line = now().line;
    const std::string owner = afterOwner(at_) > 0 ? takeOwner() : "";
    std::string name = now().isName("operator") ? operatorName(first) : newName("a variable or function");
    // int x(5); is a variable, int f(int a) and int f() are functions.
    if (now().is("(") && (name.starts_with("operator") || now(1).is(")") || (startsType(1) && (!now(2).is("(") || now(3).is("*"))))) return keep(functionOf(line, std::move(first), name, owner));
    if (!owner.empty()) name = owner + "::" + name;
    variables(tree.variables, base, {line, std::move(first), std::move(name)}, isStatic, isExtern);
    expect(";", "this variable");
  }

  void keep(Function f) {
    f.isLazy = lazy_ && !f.isVirtual;
    add(Tree::Item::Kind::Function, tree.functions.size());
    tree.functions.push_back(std::move(f));
  }

  // At the word operator. One that converts gets its type as its result.
  std::string operatorName(TypeName &result) {
    const Token &sign = now(1);
    at_ += 2;
    if (sign.is("(") && accept(")")) return "operator()";
    if (sign.is("[") && accept("]")) return "operator[]";
    if (sign.kind == TKind::Sign && !sign.is("(") && !sign.is("[") && !sign.is("::") && !sign.is(".") && !sign.is(";")) return "operator" + sign.text;
    --at_;
    if (!startsType() || now().isName("new") || now().isName("delete")) fail(sign.line, "This operator is not supported in the simulator.");
    result = type();
    pointers(result);
    return "operator " + spelled(result);
  }

  // At the ~. Nothing ends an object here, so it can only be empty.
  void destructor() {
    const int line = now().line;
    ++at_;
    ++at_;
    expect("(", "this function");
    acceptName("void");
    expect(")", "this function");
    while (acceptName("override") || acceptName("noexcept") || acceptName("final")) {}
    if (accept(";")) return;
    if (accept("=")) return ++at_, expect(";", "this function");
    expect("{", "this function");
    if (!accept("}")) fail(line, kNoDestructor);
  }

  [[noreturn]] void unknownType(const Token &t) const {
    const std::string_view header = headerOf(t.text);
    fail(t.line, "The type " + t.text + " is unknown." + (header.empty() ? "" : " It needs its library. Write at the top: #include <" + std::string(header) + ">"));
  }

  // typedef struct { ... } Name;   typedef int Name;   using Name = int;
  // Gives the name.
  std::string otherName() {
    const int line = now().line;
    if (acceptName("using")) {
      if (now().isName("namespace")) fail(line, "Only the namespace std is known in the simulator.");
      const std::string name = newName("a type");
      expect("=", "using");
      if (!startsType()) unknownType(now());
      TypeName type_ = type();
      pointers(type_);
      if (startsFunction()) type_ = functionPointer(std::move(type_)).type;
      types_.insert(name);
      aliases_[name] = type_;
      expect(";", "using");
      return name;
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
        if (now(1).kind == TKind::Name && now(1).text != after.text) { // its other name, which its own fields can use
          TypeName same;
          same.name = after.text;
          types_.insert(now(1).text);
          aliases_[now(1).text] = same;
        }
        structure(after.text);
      } else {
        TypeName base = enumeration("");
        types_.insert(after.text);
        aliases_[after.text] = base;
      }
      ++at_; // the name
      expect(";", "this typedef");
      return after.text;
    }
    if (!startsType()) unknownType(now());
    TypeName base = type();
    Declarator d = declarator(std::move(base), "a type");
    base = std::move(d.type);
    const std::string name = std::move(d.name);
    if (now().is("(") && !base.function) base = shape(std::move(base), false); // typedef void Name(int);
    const bool isList = !d.sizes.empty(); // typedef void (*Names[])();
    if (d.sizes.size() > 1) fail(line, "This typedef can have only one [ ].");
    if (isList && d.sizes[0]) base.array = static_cast<std::uint32_t>(std::clamp<std::int64_t>(known(*d.sizes[0]), 1, 65536));
    if (isList && !d.sizes[0]) base.isOpenArray = true;
    if (!isList && accept("[")) {
      if (now().kind != TKind::Whole || now().whole < 1 || now().whole > 65536) fail(line, "This typedef needs a number in its [ ].");
      base.array = static_cast<std::uint32_t>(now().whole);
      ++at_;
      expect("]", "this typedef");
    }
    types_.insert(name);
    aliases_[name] = base;
    expect(";", "this typedef");
    return name;
  }

  // The ( ) of a function.
  std::vector<Variable> parameters(const std::string &where) {
    std::vector<Variable> all;
    expect("(", where);
    if (now().isName("void") && now(1).is(")")) ++at_;
    while (!now().is(")")) {
      if (!startsType()) {
        if (now().kind == TKind::Name && now(1).kind == TKind::Name && !kKeywords.contains(now().text)) unknownType(now());
        fail(now().line, "A type is missing before " + shown(now()) + ".");
      }
      Variable p;
      p.type = type();
      pointers(p.type);
      p.line = now().line;
      if (p.type.isOpenArray) fail(p.line, "An array of functions is not supported as a parameter.");
      if (startsFunction()) {
        Declarator d = functionPointer(std::move(p.type));
        p.type = std::move(d.type), p.name = std::move(d.name);
      } else if (now().is("(") && now(1).is("&")) { // T (&all)[N]
        at_ += 2;
        if (now().kind == TKind::Name) p.name = newName("a parameter");
        expect(")", where);
        expect("[", where);
        const TypeName size = argument(true);
        p.type.array = static_cast<std::uint32_t>(std::clamp<std::int64_t>(size.number, 0, 1 << 20)), p.type.arrayName = size.name;
        p.type.isReference = true;
        expect("]", where);
      } else {
        if (now().kind == TKind::Name) p.name = newName("a parameter");
        if (now().is("(")) p.type = shape(std::move(p.type), false); // int f(int)
      }
      if (now().is("[")) { // the same as a pointer
        std::vector<ExpressionPtr> all_;
        sizes(all_);
        if (all_.size() > 1) fail(p.line, "Only one [] is supported for a parameter.");
        if (p.type.function) fail(p.line, "An array of functions is not supported as a parameter.");
        ++p.type.pointers;
      }
      if (accept("=")) p.start = now().is("{") ? list_() : assignment();
      all.push_back(std::move(p));
      if (!accept(",")) break;
    }
    expect(")", where);
    return all;
  }

  // The types inside of a class are known in its functions, also in those outside of it.
  Function functionOf(int line, TypeName result, const std::string &name, const std::string &owner) {
    const Inside inside(*this, owner);
    return function(line, std::move(result), name, owner);
  }
  struct Inside {
    Inside(Parser &p, const std::string &owner) : parser(p) {
      for (std::string name = owner; !name.empty(); name = p.baseOf_.contains(name) ? p.baseOf_.at(name) : "")
        if (const auto it = p.inner_.find(name); it != p.inner_.end())
          for (const std::string &inner : it->second) show(inner, name + "::" + inner);
    }
    ~Inside() {
      for (auto it = before.rbegin(); it != before.rend(); ++it) {
        if (it->alias) parser.aliases_[it->name] = *it->alias;
        else parser.aliases_.erase(it->name);
        if (!it->wasType) parser.types_.erase(it->name);
      }
    }
    Inside(const Inside &) = delete;
    Inside &operator=(const Inside &) = delete;
    void show(const std::string &name, const std::string &full) {
      const auto alias = parser.aliases_.find(name);
      before.push_back({name, parser.types_.contains(name), alias == parser.aliases_.end() ? std::nullopt : std::optional(alias->second)});
      TypeName type;
      type.name = full;
      if (const auto other = parser.aliases_.find(full); other != parser.aliases_.end()) type = other->second;
      parser.types_.insert(name);
      parser.aliases_[name] = type;
    }
    struct Before {
      std::string name;
      bool wasType;
      std::optional<TypeName> alias;
    };
    Parser &parser;
    std::vector<Before> before = {};
  };

  // After the name. The same for functions of a class; a constructor has the name of its class.
  Function function(int line, TypeName result, const std::string &name, const std::string &owner) {
    Function f{line, std::move(result), name};
    f.owner = owner;
    f.parameters = parameters("this function");
    skipIgnored();
    if (!owner.empty())
      for (;;) {
        if (acceptName("const")) f.isConst = true;
        else if (acceptName("override")) f.isOverride = true;
        else if (!acceptName("noexcept") && !acceptName("final")) break;
      }
    if (f.isConstructor() && accept(":")) {
      do {
        Function::Start start{now().line, startsType() ? type().name : newName("a field"), {}};
        if (now().kind != TKind::Sign || (now().text != "(" && now().text != "{")) fail(now().line, "The field " + start.field + " needs its value in ( ).");
        const std::string_view end = now().is("(") ? ")" : "}";
        ++at_;
        while (!now().is(end)) {
          start.values.push_back(now().is("{") ? list_() : assignment());
          if (!accept(",")) break;
        }
        expect(end, "the value of " + start.field);
        f.starts.push_back(std::move(start));
      } while (accept(","));
      if (!now().is("{")) fail(lineBefore(), "A { is missing after the values of the fields.");
    }
    if (accept("=")) { // = 0, = default, = delete
      if (now().kind == TKind::Whole && now().whole == 0) f.isAbstract = true;
      else if (now().isName("default")) f.body = makeStatement(SKind::Block, line);
      else if (now().isName("delete")) f.isDeleted = true;
      else fail(line, "Only = 0, = default or = delete can stand here.");
      ++at_;
      expect(";", "this function");
    } else if (!accept(";")) {
      if (!now().is("{")) fail(lineBefore(), "A { is missing after the head of the function " + name + ".");
      f.body = block("the function " + name);
    }
    return f;
  }

  void sizes(std::vector<ExpressionPtr> &all) {
    while (accept("[")) {
      all.push_back(now().is("]") ? nullptr : expression());
      expect("]", "the size of an array");
      skipIgnored(); // PROGMEM
    }
  }

  // The rest after type and name of the first one.
  bool kept_ = false; // RTC_DATA_ATTR was read
  template <typename List> void variables(List &list, const TypeName &base, Declarator first, bool isStatic, bool isExtern = false) {
    for (Declarator d = std::move(first);;) {
      Variable v{d.line, std::move(d.type), std::move(d.name), std::move(d.sizes), nullptr, isStatic};
      if (std::exchange(v.type.isOpenArray, false)) v.sizes.push_back(nullptr);
      sizes(v.sizes);
      if (accept("=")) v.start = now().is("{") ? list_() : assignment();
      else if (now().is("{")) v.start = list_();
      else if (accept("(")) {
        v.start = make(EKind::Cast, v.line);
        v.start->type = v.type;
        arguments(*v.start);
        const bool isObject = v.type.name == "String" || (classes_.contains(v.type.name) && v.type.pointers == 0);
        if (!isObject && v.start->parts.size() == 1 && v.sizes.empty()) v.start = std::move(v.start->parts[0]);
      }
      v.isExtern = isExtern && !v.start;
      v.isKept = kept_;
      if constexpr (std::is_same_v<List, std::deque<Variable>>) {
        add(Tree::Item::Kind::Variable, list.size());
        if (v.type.isConst && v.start && v.sizes.empty() && v.type.pointers == 0) learn(v.name, *v.start);
      }
      list.push_back(std::move(v));
      if (!accept(",")) return void(kept_ = false);
      d = declarator(base, "a variable");
    }
  }
  // Numbers can be used between < >.
  void learn(const std::string &name, const Expression &value) {
    const auto v = constantOf(value, [this](const std::string &n) {
      const auto it = numbers_.find(n);
      return it == numbers_.end() ? std::nullopt : std::optional(it->second);
    });
    if (v) numbers_[name] = *v;
  }

  // `chosen`: the name that a typedef gives it at its end, which is still to come,
  // or that of a class made from a template. There `self` is what it calls itself.
  void structure(const std::string &chosen = {}, const std::string &self = {}, const std::string &pattern = {}, const std::vector<TypeName> &given = {}) {
    const Deeper deeper(*this);
    const int line = now().line;
    enum class Access : std::uint8_t { Public, Protected, Private } access = now().isName("class") ? Access::Private : Access::Public;
    ++at_;
    std::string tag = now().is("{") ? "" : newName("a struct");
    if (!chosen.empty()) tag = chosen;
    Structure s{line, std::move(tag)};
    s.pattern = pattern;
    s.arguments = given;
    if (s.name.empty()) fail(line, "A struct needs a name.");
    acceptName("final");
    if (accept(":")) {
      if (!acceptName("public") && !acceptName("private")) acceptName("protected");
      if (!startsType()) {
        if (const std::string_view header = headerOf(now().text); !header.empty()) fail(line, now().text + " needs its library. Write at the top: #include <" + std::string(header) + ">");
        fail(line, "The class " + shown(now()) + " is unknown. It must be written before " + s.name + ".");
      }
      s.base = type().name;
      if (!defined_.contains(s.base)) fail(line, "The class " + s.base + " is unknown. It must be written before " + s.name + ".");
      if (now().is(",")) fail(line, "A class that is made from two others is not supported in the simulator. Make it from one, and give it the other one as a field.");
      baseOf_[s.name] = s.base;
    }
    if (!defined_.insert(s.name).second || (types_.contains(s.name) && !classes_.contains(s.name))) fail(line, s.name + " is defined twice.");
    types_.insert(s.name);
    classes_.insert(s.name);
    const Inside visible(*this, s.base);
    const int firstLine = now().line;
    expect("{", "this struct");
    const std::string own = self.empty() ? shortName(s.name) : self;
    std::vector<Function> functions;
    std::vector<std::string> inside; // structs and other names of types inside of this one
    struct Hidden {
      std::string name;
      std::optional<TypeName> before; // what it stood for
    };
    std::vector<Hidden> others;
    const auto take = [&](Function f, bool isStatic, bool isVirtual) {
      if (f.isDeleted) return;
      f.isInside = true;
      f.isStatic = isStatic;
      f.isVirtual = isVirtual;
      f.isPrivate = access == Access::Private;
      f.isProtected = access == Access::Protected;
      s.hasVirtual = s.hasVirtual || isVirtual;
      functions.push_back(std::move(f));
    };
    while (true) {
      if (accept("}")) break;
      if (now().kind == TKind::End) expect("}", "the struct " + s.name);
      if ((now().isName("public") || now().isName("private") || now().isName("protected")) && now(1).is(":")) {
        access = now().isName("public") ? Access::Public : now().isName("private") ? Access::Private : Access::Protected;
        at_ += 2;
        continue;
      }
      if (accept(";")) continue;
      if (now().isName("using") && afterOwner(at_ + 1) > 0) { // using Print::write;
        ++at_;
        takeOwner();
        TypeName none;
        const std::string name = now().isName("operator") ? operatorName(none) : t_[at_++].text;
        s.uses.push_back(name);
        expect(";", "using");
        continue;
      }
      if (acceptName("friend")) {
        if (acceptName("class") || acceptName("struct") || now(1).is(";")) {
          s.friends.push_back(t_[at_++].text);
          expect(";", "friend");
          continue;
        }
        skipIgnored();
        if (!startsType()) unknownType(now());
        TypeName result = type();
        pointers(result);
        const int at = now().line;
        const std::string name = now().isName("operator") ? operatorName(result) : newName("a function");
        s.friends.push_back(name);
        functions.push_back(function(at, std::move(result), name, ""));
        continue;
      }
      if (now().isName("typedef") || now().isName("using")) { // outside, only Owner::Name counts
        const Token &named = now().isName("using") ? now(1) : now();
        const auto known = aliases_.find(named.text);
        Hidden hidden{"", known == aliases_.end() ? std::nullopt : std::optional(known->second)};
        hidden.name = otherName();
        const std::string full = s.name + "::" + hidden.name;
        const auto alias = aliases_.find(hidden.name);
        TypeName type;
        type.name = hidden.name;
        if (alias != aliases_.end()) type = alias->second;
        aliases_[full] = type;
        types_.insert(full);
        inside.push_back(hidden.name);
        others.push_back(std::move(hidden));
        continue;
      }
      if (now().isName("template")) {
        std::size_t head = 0;
        for (std::size_t i = at_ + 1; head == 0 && t_[i].kind != TKind::End; ++i) head = t_[i].is("<") ? afterAngle(i) : i;
        templates(std::make_unique<Template>(Template{{}, {}, s.name, t_[head].isName("static"), access == Access::Private, access == Access::Protected}).get());
        continue;
      }
      for (const char *word : {"union", "class"})
        if (now().isName(word)) fail(now().line, std::string(word) + " inside of a class is not supported in the simulator yet.");
      if (now().isName("struct") && now(1).kind == TKind::Name && now(2).is("{")) { // its full name is Owner::Name
        const std::string inner = now(1).text, full = s.name + "::" + inner;
        if (types_.contains(inner) && !aliases_.contains(inner)) fail(now().line, "The name " + inner + " is used twice for a type. Choose another one for the struct inside of " + s.name + ".");
        TypeName type;
        type.name = full;
        types_.insert(inner); // its own fields can name it
        aliases_[inner] = type;
        structure(full);
        inside.push_back(inner);
        continue;
      }
      bool isVirtual = false, isExplicit = false;
      for (; now().kind == TKind::Name && kIgnored.contains(now().text); ++at_) {
        isVirtual = isVirtual || now().isName("virtual");
        isExplicit = isExplicit || now().isName("explicit");
      }
      if (now().is("~")) {
        destructor();
        continue;
      }
      if (now().isName(own) && now(1).is("(")) {
        const int at = now().line;
        ++at_;
        Function f = function(at, {}, s.name, s.name);
        s.hasConstructor = s.hasConstructor || !f.isDeleted;
        take(std::move(f), false, false);
        continue;
      }
      if (now().isName("operator")) { // operator bool()
        const int at = now().line;
        TypeName result;
        const std::string name = operatorName(result);
        Function f = function(at, result, name, s.name);
        f.isExplicit = isExplicit;
        take(std::move(f), false, isVirtual);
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
      Declarator field;
      if (startsFunction()) {
        field = functionPointer(std::move(first));
        if (field.name.empty()) fail(field.line, "The name of a field is missing.");
      } else {
        const int fieldLine = now().line;
        const std::string name = now().isName("operator") ? operatorName(first) : newName("a field");
        if (now().is("(")) {
          take(function(fieldLine, std::move(first), name, s.name), isStatic, isVirtual);
          continue;
        }
        field = {fieldLine, std::move(first), name};
      }
      const std::size_t before = s.fields.size();
      variables(s.fields, base, std::move(field), isStatic);
      for (std::size_t i = before; i < s.fields.size(); ++i) s.fields[i].isPrivate = access == Access::Private, s.fields[i].isProtected = access == Access::Protected;
      expect(";", "this field");
    }
    inner_[s.name] = inside;
    if (firstLine == 0 || !pattern.empty()) // of a library or a template: outside, only the full name counts
      for (const std::string &name : inside) types_.erase(name), aliases_.erase(name);
    for (const Hidden &other : others) {
      if (other.before) aliases_[other.name] = *other.before;
      else types_.erase(other.name), aliases_.erase(other.name);
    }
    TypeName type;
    type.name = s.name;
    add(Tree::Item::Kind::Structure, tree.structures.size());
    tree.structures.push_back(std::move(s));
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
      if (value) numbers_.erase(name), learn(name, *value);
      else if (e.values.empty()) numbers_[name] = 0;
      else if (const auto last = numbers_.find(e.values.back().first); last != numbers_.end()) numbers_[name] = last->second + 1;
      e.values.emplace_back(std::move(name), std::move(value));
      if (!accept(",")) break;
    }
    expect("}", "this enum");
    TypeName base;
    base.name = e.name.empty() ? "int" : e.name;
    add(Tree::Item::Kind::Enumeration, tree.enumerations.size());
    tree.enumerations.push_back(std::move(e));
    return base;
  }

  // struct A { ... } a, b;
  void variablesOf(const TypeName &base, const std::string &what) {
    if (now().kind != TKind::Name && !now().is("*")) fail(lineBefore(), "A semicolon ; is missing after the } of the " + what + ".");
    variables(tree.variables, base, declarator(base, "a variable"), false);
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
    Declarator first = declarator(base, "a variable");
    const int line = first.line;
    const std::string &name = first.name;
    if (now().is("(") && now(1).is(")") && now(2).is("{")) fail(line, "The function " + name + " is inside of another one. A } is missing before it.");
    if (now().is("(") && startsType(1)) fail(line, "The function " + name + " is inside of another one. A } is missing before it.");
    if (now().is("(") && now(1).is(")")) fail(line, "A variable has no () after its name.");
    variables(s->variables, base, std::move(first), isStatic);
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
      for (const char *word : {"goto", "try", "throw", "typedef", "using", "class", "asm"})
        if (t.isName(word)) fail(line, t.text + " is not supported in the simulator yet.");
      const std::size_t after = afterOwner(at_); // Name::function();
      if (startsType() && !((now(1).is("(") && !now(2).is("*")) || now(1).is(".") || (after > 0 && t_[after + 1].is("(")))) {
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
    if (acceptName("new")) return postfix(creation(line));
    if (acceptName("delete")) {
      const bool isArray = accept("[");
      if (isArray) expect("]", "delete");
      ExpressionPtr e = make(EKind::Delete, line, "", unary());
      e->arrow = isArray;
      return e;
    }
    return postfix(primary());
  }

  // After new.
  ExpressionPtr creation(int line) {
    ExpressionPtr e = make(EKind::New, line);
    if (now().is("(") && !startsType(1)) {
      ++at_;
      e->kind = EKind::NewAt;
      add(*e, expression());
      expect(")", "new");
    }
    if (!startsType()) unknownType(now());
    e->type = type();
    while (accept("*")) ++e->type.pointers;
    if (accept("[")) {
      e->arrow = true;
      add(*e, expression());
      expect("]", "new");
      if (accept("(")) expect(")", "new");
      if (now().is("{")) fail(line, "Values for an array made with new are not supported in the simulator. Store them one by one.");
    } else if (accept("(")) {
      arguments(*e);
    } else if (now().is("{")) {
      add(*e, list_());
    }
    return e;
  }

  // [a, &b](int x) { return a + x; }
  ExpressionPtr lambda() {
    const Deeper deeper(*this);
    const int line = now().line;
    ExpressionPtr e = make(EKind::Lambda, line);
    auto l = std::make_shared<Lambda>();
    l->function.line = line;
    l->function.result.name = "auto";
    expect("[", "this function");
    while (!now().is("]")) {
      if (accept("=")) {
        l->all = true;
      } else if (accept("&")) {
        if (now().kind != TKind::Name) l->allByReference = true;
        else l->captures.push_back({now().line, newName("a variable"), true});
      } else if (acceptName("this")) {
        l->hasThis = true;
      } else {
        l->captures.push_back({now().line, newName("a variable"), false});
        if (now().is("=")) fail(line, "A new variable between [ ] is not supported in the simulator. Make it before this line.");
      }
      if (!accept(",")) break;
    }
    expect("]", "this function");
    if (now().is("(")) l->function.parameters = parameters("this function");
    skipIgnored();
    while (now().isName("mutable") || now().isName("noexcept")) l->isMutable = l->isMutable || now().isName("mutable"), ++at_;
    if (accept("->")) {
      l->hasResult = true;
      l->function.result = type();
      pointers(l->function.result);
    }
    if (!now().is("{")) fail(lineBefore(), "A { is missing after the head of this function without a name.");
    l->function.body = block("this function without a name");
    e->lambda = std::move(l);
    return e;
  }

  void arguments(Expression &e) { // after the (
    while (!now().is(")")) {
      add(e, now().is("{") ? list_() : assignment());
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
        if (now().is("<") && templatesInside_.contains(e->text) && afterAngle(at_) > 0 && t_[afterAngle(at_)].is("(")) e->arguments = argumentsFor(namesFor(e->text), e->text, true);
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
      closeAngle("this conversion");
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
      if (now(1).is("<") && startsType()) { // vector<int>(3), or Ring<int>::kSize
        const TypeName made = type();
        if (accept("::")) {
          if (now().kind != TKind::Name) fail(line, "A name is missing after ::");
          return make(EKind::Name, line, made.name + "::" + t_[at_++].text);
        }
        ExpressionPtr e = make(EKind::Cast, line);
        e->type = made;
        if (now().is("{")) return add(*e, list_()), std::move(e);
        expect("(", "this conversion");
        arguments(*e);
        return e;
      }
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
        if (now().is("::")) name = resolved(name);
        if (const auto f = functionTemplates_.find(name); f != functionTemplates_.end() && now().is("<")) {
          ExpressionPtr e = make(EKind::Name, line, name);
          e->arguments = argumentsFor(f->second[0].names, name, true);
          return e;
        }
        if (now().is("<") && templatesInside_.contains(name) && afterAngle(at_) > 0 && t_[afterAngle(at_)].is("(")) {
          ExpressionPtr e = make(EKind::Name, line, name);
          e->arguments = argumentsFor(namesFor(name), name, true);
          return e;
        }
        for (int count = 0; now().is("::") && count < 3; ++count) {
          ++at_;
          if (now().kind != TKind::Name) fail(line, "A name is missing after ::");
          name += "::" + t_[at_++].text;
        }
        ExpressionPtr e = make(EKind::Name, line, name);
        if (const auto f = functionTemplates_.find(name); f != functionTemplates_.end() && now().is("<")) e->arguments = argumentsFor(f->second[0].names, name, true);
        return e;
      }
    case TKind::Sign:
      if (accept("(")) {
        ExpressionPtr e = expression();
        expect(")", "this calculation");
        return e;
      }
      if (t.text == "[") return lambda();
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
      if (now().is(".") != !e->text.empty() && !e->parts.empty()) fail(now().line, "Either all values of this list have names, or none.");
      if (accept(".")) {
        e->text += newName("a value") + " ";
        if (!now().is("{")) expect("=", "this list");
      }
      add(*e, now().is("{") ? list_() : assignment());
      if (!accept(",")) break;
    }
    expect("}", "this list");
    return e;
  }

  const Board &board_;
  std::vector<Token> t_;
  std::size_t at_ = 0;
  int depth_ = 0;
  static constexpr const char *kNoDestructor = "A function that ends an object, with ~, is not supported in the simulator yet. Only an empty one is possible.";

  // Joins std::name to one name, and finds those that using namespace std; leaves out.
  static std::vector<Token> standard(std::vector<Token> in) {
    const auto at = [&](std::size_t i) -> const Token & { return in[std::min(i, in.size() - 1)]; };
    std::set<std::string, std::less<>> there{"function", "move"}, own; // in the libraries that the program includes; functions of the program itself
    for (std::size_t i = 0; i + 1 < in.size(); ++i) {
      if (in[i].line == 0 && in[i].isName("std") && at(i + 1).is("::")) there.insert(at(i + 2).text);
      if (in[i].line > 0 && in[i].kind == TKind::Name && !kKeywords.contains(in[i].text) && at(i + 1).kind == TKind::Name) own.insert(at(i + 1).text);
    }
    std::vector<Token> out;
    out.reserve(in.size());
    bool everywhere = false;
    for (std::size_t i = 0; i < in.size(); ++i) {
      Token &t = in[i];
      if (t.isName("using") && at(i + 1).isName("namespace") && at(i + 2).isName("std")) {
        everywhere = true;
        i += 2;
        continue;
      }
      // The names of FS.h.
      if (t.isName("using") && at(i + 1).isName("namespace") && at(i + 2).isName("fs")) {
        i += 2;
        continue;
      }
      if (t.isName("fs") && at(i + 1).is("::")) {
        ++i;
        continue;
      }
      if (t.isName("std") && at(i + 1).is("::") && at(i + 2).kind == TKind::Name) {
        const std::string name = at(i + 2).text;
        i += 2;
        out.push_back(in[i]);
        out.back().line = t.line;
        if (const auto known = kStandard.find(name); known != kStandard.end()) {
          if (!there.contains(name)) fail(t.line, "std::" + name + " needs its library. Write at the top: #include <" + known->second + ">");
          out.back().text = "std." + name;
        } else if (!kSimpleTypes.contains(name) && !findFunction(name) && name != "min" && name != "max" && name != "abs" && name != "round") {
          fail(t.line, "std::" + name + " is not available in the simulator yet.");
        }
        continue;
      }
      if (everywhere && t.line > 0 && t.kind == TKind::Name && kStandard.contains(t.text) && there.contains(t.text) && !own.contains(t.text) && (at(i + 1).is("<") || at(i + 1).is("(")) &&
          (i == 0 || !(at(i - 1).is(".") || at(i - 1).is("->") || at(i - 1).is("::"))))
        t.text = "std." + t.text;
      out.push_back(std::move(t));
    }
    return out;
  }

  std::set<std::string, std::less<>> types_; // structs, enums and typedefs so far
  std::set<std::string, std::less<>> classes_; // of those the structs and classes
  std::set<std::string, std::less<>> defined_; // of those the ones with their { }
  std::map<std::string, std::string> baseOf_;  // the class that one is made from
  std::map<std::string, std::vector<std::string>> inner_; // the structs inside of a class
  std::map<std::string, std::int64_t> numbers_; // constants, for < >
  std::map<std::string, TypeName, std::less<>> aliases_; // what a typedef stands for

  std::map<std::string, ClassTemplate, std::less<>> classTemplates_;
  std::map<std::string, std::vector<FunctionTemplate>> functionTemplates_;
  std::map<std::string, std::vector<Pattern>> functionPatterns_; // the heads of the same
  std::set<std::string> templatesInside_; // names of those in classes, without the class
  std::set<std::string> made_; // from templates
  std::set<std::string> patternNumbers_;
  std::size_t instanceTokens_ = 0;
  int instanceDepth_ = 0;
  bool isPattern_ = false; // the head of a template is read, where its names stand for themselves
  bool lazy_ = false;      // functions are translated only if something uses them
};

} // namespace

std::unique_ptr<Source> parse(std::vector<Token> tokens, const Board &board) { return std::make_unique<Parser>(std::move(tokens), board); }

} // namespace mcu
