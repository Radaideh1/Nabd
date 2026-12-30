// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace mcu {

// A program as the parser found it, before anything is known about its names.

struct Expression;
struct Lambda;
using ExpressionPtr = std::unique_ptr<Expression>;

struct FunctionShape;
struct TypeName {
  std::string name = {}; // "int", "unsigned char", "String", "auto" or that of a struct or enum
  bool isConst = false;
  int pointers = 0;
  bool isReference = false;
  std::uint32_t array = 0; // of a typedef with [ ]: how many
  bool isOpenArray = false; // of a typedef with an empty [ ]: the values of a variable tell how many
  std::shared_ptr<const FunctionShape> function = {}; // of a pointer to a function; `name` is empty then
  // Only inside of < >: a number, or a class template that is not filled in yet.
  bool isNumber = false;
  std::int64_t number = 0;
  std::string arrayName = {}; // T (&all)[N]
  std::vector<TypeName> arguments = {};
};
struct FunctionShape {
  TypeName result = {};
  std::vector<TypeName> parameters = {};
  bool holds = false; // std::function, which can also keep a function with variables in its [ ]
};
// How it is written, so that the same types have the same text.
std::string spelled(const TypeName &type);
// Of Owner::name. An owner can have :: between its < >.
std::string shortName(std::string_view name);
std::string ownerOf(std::string_view name); // or empty

struct Expression {
  enum class Kind : std::uint8_t {
    Whole, Real, Character, Text,
    Name,
    Unary,       // sign, one part; also * and &
    Before, After, // ++ or --, one part
    Binary,      // also && and ||
    Assign,      // sign without its =, or empty
    Choice,      // ? :
    Call,        // the function, then the arguments
    Member,      // text is the name after . or ->
    Index,
    Cast,        // type, one part; also int(x) and String(x, y)
    SizeOfType, SizeOfValue,
    List,        // { ... }; text: the names of .name = value, each with a space behind it
    Comma,
    Lambda,      // [ ] ( ) { }
    New,         // type; the values for its start, or with `arrow` how many
    NewAt,       // the place, then the same
    Delete,
    Held,        // made by the compiler: a value that it has already, number `whole`
  };
  Kind kind;
  int line;
  std::string text = {}; // name, sign or content
  std::uint64_t whole = 0;
  double real = 0;
  bool isUnsigned = false, isLong = false, isFloat = false;
  bool arrow = false;
  TypeName type = {};
  std::vector<ExpressionPtr> parts = {};
  std::vector<TypeName> arguments = {}; // of a name with < > after it
  std::shared_ptr<Lambda> lambda = {};
  int height = 1; // of the tree below, which the compiler walks through
};

// A whole number of 32 bits that is known before the program runs.
std::optional<std::int64_t> constantOf(const Expression &e, const std::function<std::optional<std::int64_t>(const std::string &)> &named);

struct Variable {
  int line;
  TypeName type = {};
  std::string name = {};
  std::vector<ExpressionPtr> sizes = {}; // of an array; null for []
  ExpressionPtr start = {};              // null without a value
  bool isStatic = false;
  bool isPrivate = false, isProtected = false; // of a field
  bool isExtern = false; // it is made somewhere else
  bool isKept = false;   // RTC_DATA_ATTR: it stays during a deep sleep
};

struct Statement;
using StatementPtr = std::unique_ptr<Statement>;
struct Statement {
  enum class Kind : std::uint8_t { Block, If, While, DoWhile, For, ForEach, Switch, Case, Default, Break, Continue, Return, Value, Declaration, Empty };
  Kind kind;
  int line;
  ExpressionPtr value = {};               // condition, result, or what is executed
  ExpressionPtr after = {};               // of a for
  std::vector<StatementPtr> inner = {};   // If: then, else. For: start, body
  std::vector<Variable> variables = {};
};

struct Function {
  int line;
  TypeName result = {};
  std::string name = {};
  std::vector<Variable> parameters = {};
  StatementPtr body = {}; // null: only announced

  // Of one that belongs to a class.
  std::string owner = {};
  bool isInside = false; // written in the { } of the class
  bool isStatic = false, isPrivate = false, isProtected = false;
  bool isConst = false; // it does not change its object
  bool isVirtual = false, isAbstract = false, isOverride = false;
  bool isExplicit = false; // a conversion that only a condition or X(...) uses
  bool isDeleted = false; // = delete
  bool isLazy = false; // of a library or a template: only translated if something calls it
  struct Start { // Name(int a) : field(a) { }
    int line;
    std::string field;
    std::vector<ExpressionPtr> values;
  };
  std::vector<Start> starts = {};
  bool isConstructor() const { return !owner.empty() && name == owner; }
};

struct Lambda {
  struct Capture {
    int line;
    std::string name = {};
    bool isReference = false;
  };
  std::vector<Capture> captures = {};
  bool all = false, allByReference = false, hasThis = false; // [=], [&], [this]
  bool hasResult = false; // -> type
  bool isMutable = false;
  Function function;
};

struct Structure {
  int line;
  std::string name = {};
  std::string base = {}; // the class before the :
  std::vector<std::string> uses = {}; // using Base::name;
  std::vector<std::string> friends = {}; // functions and classes
  bool hasVirtual = false;
  std::string pattern = {}; // the template that it was made from, with `arguments`
  std::vector<TypeName> arguments = {};
  std::vector<Variable> fields = {};
  bool hasConstructor = false;
};

struct Enumeration {
  int line;
  std::string name = {}; // can be empty
  std::string owner = {}; // the class around it
  bool isClass;
  std::vector<std::pair<std::string, ExpressionPtr>> values = {};
};

struct Tree {
  // In the order of the program, because later ones use earlier ones.
  struct Item {
    enum class Kind : std::uint8_t { Structure, Enumeration, Variable, Function } kind;
    std::size_t index;
  };
  std::vector<Item> items = {};
  // Their addresses stay when templates add more of them.
  std::deque<Structure> structures = {};
  std::set<std::string, std::less<>> announced = {}; // class Name; and nothing more yet
  std::deque<Enumeration> enumerations = {};
  std::deque<Variable> variables = {};
  std::deque<Function> functions = {};
};

// Templates of functions. Which types they need is known only while the calls are
// translated, so the parser stays there until the end.
class Source {
public:
  struct Pattern {
    std::vector<std::string> names = {}; // of its parameters in < >
    std::vector<TypeName> defaults = {}; // for each of them; without a name if there is none
    std::vector<TypeName> parameters = {}; // of the function
    std::size_t least = 0; // of the values that a call needs
    std::vector<bool> isNumber = {}; // of `names`
  };
  virtual ~Source() = default;
  virtual const std::vector<Pattern> *patterns(const std::string &name) const = 0;
  // Adds the function to the tree, if it is not there. Gives its name.
  virtual std::string make(const std::string &name, std::size_t pattern, const std::vector<TypeName> &arguments, int line) = 0;
  Tree tree = {};
};

} // namespace mcu
