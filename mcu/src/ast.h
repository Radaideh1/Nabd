// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mcu {

// A program as the parser found it, before anything is known about its names.

struct Expression;
using ExpressionPtr = std::unique_ptr<Expression>;

struct TypeName {
  std::string name = {}; // "int", "unsigned char", "String", "auto" or that of a struct or enum
  bool isConst = false;
  int pointers = 0;
  bool isReference = false;
  std::uint32_t array = 0; // of a typedef with [ ]: how many
};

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
    List,        // { ... }
    Comma,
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
  int height = 1; // of the tree below, which the compiler walks through
};

struct Variable {
  int line;
  TypeName type = {};
  std::string name = {};
  std::vector<ExpressionPtr> sizes = {}; // of an array; null for []
  ExpressionPtr start = {};              // null without a value
  bool isStatic = false;
  bool isPrivate = false; // of a field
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
  bool isStatic = false, isPrivate = false;
  struct Start { // Name(int a) : field(a) { }
    int line;
    std::string field;
    std::vector<ExpressionPtr> values;
  };
  std::vector<Start> starts = {};
  bool isConstructor() const { return !owner.empty() && name == owner; }
};

struct Structure {
  int line;
  std::string name = {};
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
  std::vector<Structure> structures = {};
  std::vector<Enumeration> enumerations = {};
  std::vector<Variable> variables = {};
  std::vector<Function> functions = {};
};

} // namespace mcu
