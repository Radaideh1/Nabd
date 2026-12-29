// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Inside of the translation only: turns the tree of the parser into instructions.
// The definitions are in compiler.cpp (the program, its classes and functions),
// compiler_names.cpp, compiler_values.cpp, compiler_expressions.cpp,
// compiler_calls.cpp and compiler_statements.cpp.

#include "ast.h"
#include "code.h"
#include "lexer.h"
#include "library.h"
#include "parser.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <map>
#include <numbers>
#include <memory>
#include <optional>
#include <set>
#include <utility>

namespace mcu::translation {

using EKind = Expression::Kind;
using SKind = Statement::Kind;

constexpr std::size_t kMaxCode = 2'000'000;

struct Record;
struct Shape;
struct Type {
  enum class Kind : std::uint8_t { Void, Simple, Text, Pointer, Array, Record, Function } kind;
  Form form = Form::None; // of Simple
  const Type *of = nullptr;
  std::uint32_t count = 0;
  const Record *record = nullptr;
  const Shape *shape = nullptr; // of a function as a value

  std::uint32_t size() const;
  std::uint32_t alignment() const;
  Form memoryForm() const { return kind == Kind::Simple ? form : kind == Kind::Text ? Form::Text : kind == Kind::Pointer || kind == Kind::Function ? Form::Address : Form::None; }
  bool isWhole() const { return kind == Kind::Simple && !isReal(form); }
  bool isNumber() const { return kind == Kind::Simple; }
  bool isRecord() const { return kind == Kind::Record; }
  bool isFunction() const { return kind == Kind::Function; }
};
struct Shape {
  struct Parameter {
    const Type *type;
    bool isReference = false, isConst = false;
    bool operator==(const Parameter &) const = default;
  };
  Parameter result = {};
  std::vector<Parameter> parameters = {};
  bool holds = false; // std::function
  bool operator==(const Shape &) const = default;
};
struct Symbol {
  const Type *type = nullptr;
  bool isStatic = false;    // in memory for all of the time, else in the frame
  bool isReference = false; // the memory holds an address
  bool isConst = false;
  std::uint32_t address = 0;
  std::optional<std::int64_t> constant = {};
  // Of a class: a field lies at `address` in each object.
  bool isField = false, isPrivate = false, isProtected = false;
  const Record *owner = nullptr;
  bool isCaptured = false; // by a function without a name: lies at `address` in its closure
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

  const Type *base = nullptr; // the class that it is made from, which lies at its start
  const Structure *source = nullptr; // null: a function without a name
  // With virtual functions each object says of which class it is.
  std::uint32_t id = 0, idAt = 0;
  struct Virtual {
    std::string name = {};
    std::vector<const Type *> types = {};
    bool isConst = false, isAbstract = false;
    std::uint32_t number = 0;
  };
  std::vector<Virtual> virtuals = {};
  mutable bool isMade = false;
  mutable std::array<std::uint32_t, 2> copiers{}; // functions that copy one: into a new one, into an old one
  const Record *parent() const { return base ? base->record : nullptr; }
  // How many steps there are to a class that it is made from, or -1.
  int stepsTo(const Record *other) const {
    int steps = 0;
    for (const Record *r = this; r; r = r->parent(), ++steps)
      if (r == other) return steps;
    return -1;
  }
};

inline std::uint32_t Type::size() const {
  switch (kind) {
  case Kind::Array: return of->size() * count;
  case Kind::Record: return record->size;
  default: return sizeOf(memoryForm());
  }
}
inline std::uint32_t Type::alignment() const { return kind == Kind::Array ? of->alignment() : kind == Kind::Record ? record->alignment : std::max(1U, size()); }
// Where the result of an expression is.
struct Value {
  enum class Where : std::uint8_t {
    Stack,      // the value itself
    Place,      // its address is on the stack
    Local, Static, // at `address`, nothing is on the stack
    Member,     // `address` behind the one that lies at `slot` in the frame; nothing is on the stack
    Letter,     // of a String: the address of the String and the index are on the stack
  };
  const Type *type;
  Where where = Where::Stack;
  std::uint32_t address = 0;
  bool isConst = false;
  std::uint32_t slot = 0;
  bool isNew = false; // nobody else has this object, so it can move without a copy
};

struct Closure;
struct Signature {
  int line;
  const Type *result;
  std::vector<const Type *> types = {};
  const Function *function; // the one with a body, if there is one
  std::uint32_t number;
  const Function *head; // with the values for parameters that are left out
  const Record *owner = nullptr;
  bool isStatic = false, isPrivate = false, isProtected = false;
  bool isReference = false, isConstResult = false; // what it gives
  bool isConst = false;
  int slot = -1; // of a virtual one
  bool isInherited = false; // using Base::name;
  Closure *closure = nullptr;
  bool hasThis() const { return owner && !isStatic; }
};

using Scope = std::map<std::string, Symbol>;
struct Loop {
  std::vector<std::size_t> breaks = {}, continues = {};
  bool isSwitch = false;
};
// What belongs to the function that is being translated.
struct Context {
  std::uint32_t number = 0;
  std::string name = {};
  const Type *result = nullptr; // null: not known yet, of a function without a name
  bool isReference = false, isConstResult = false; // the result
  const Record *owner = nullptr; // the class that it belongs to
  bool hasThis = false;
  std::uint32_t thisAt = 0; // where the address of the object is in the frame
  std::uint32_t frame = 0, largest = 0;
  int depth = 0, deepest = 0;
  int guesses = 0;
  std::vector<Loop> loops = {};
  int line = 0;
  std::vector<Scope> scopes = {}; // without that of the program
  Closure *closure = nullptr;
  std::uint32_t closureAt = 0;
};
// A function without a name.
struct Closure {
  const Lambda *source;
  Record *record = nullptr; // its variables; null without [ ]
  const Type *type = nullptr;
  std::string name = {}; // in the list of functions
  mutable Scope names = {}; // what it can use of the function around it
  const Context *around = nullptr; // while that is still to be found out
  const Record *owner = nullptr;
  std::optional<std::uint32_t> thisAt = {}; // in the closure
  bool dropsResult = false; // what it returns is wanted by nobody
};

// How many letters have to be changed from one word to the other.
std::size_t apart(std::string_view a, std::string_view b);
class Compiler {
public:
  Compiler(Source &source, const Board &board) : source_(source), tree_(source.tree), board_(board), program_(std::make_shared<Program>()) {}

  std::shared_ptr<Program> run();

private:
  using Arguments = std::vector<const Expression *>;

  // Removes the places where nothing had to be converted.
  void compact();

  static void align(std::vector<std::uint8_t> &memory, std::size_t to) { memory.resize((memory.size() + to - 1) / to * to); }

  // --- Types ---

  const Type *make(Type type);
  const Type *simple(Form form) { return make({Type::Kind::Simple, form}); }
  const Type *whole() { return simple(Form::I32); }
  const Type *text() { return make({Type::Kind::Text}); }
  const Type *nothing() { return make({Type::Kind::Void}); }
  const Type *pointerTo(const Type *of) { return make({Type::Kind::Pointer, Form::None, of}); }
  const Type *letters() { return pointerTo(simple(Form::Char)); }
  static bool isLetters(const Type *t) { return t->kind == Type::Kind::Pointer && t->of->kind == Type::Kind::Simple && t->of->form == Form::Char; }

  const Type *functionType(Shape shape);
  const Type *recordType(const Record *r) { return make({Type::Kind::Record, Form::None, nullptr, 0, r}); }
  const Type *functionType(const Signature &f);
  static bool fits(const Shape &from, const Shape &to); // one can stand for the other

  const Type *resolve(const TypeName &name, int line);
  // The opposite of it.
  static TypeName nameOf(const Type *type, int line);

  static std::string shown(const Type *t);

  // --- Names ---

  void collect();

  void structure(const Structure &s);

  void enumeration(const Enumeration &e);

  void announce(const Function &f);

  // The one without parameters, or null.
  const Signature *plain(const std::string &name) const;

  void add(const std::string &name, Symbol symbol, int line);
  // What is nearer hides the rest: variables of the function, then the class, then the program.
  const Symbol *find(const std::string &name) const;
  const Symbol *findLocal(const Context &c, const std::string &name) const;
  const Symbol *findIn(const Closure &c, const std::string &name) const;
  const Symbol *findStatic(const std::string &name) const; // also Class::name of a class that Class is made from
  const Record *recordOf(const std::string &name) const;
  // The functions of a class with this name, or of the nearest one that it is made from.
  const std::vector<Signature> *methods(const Record *r, const std::string &name) const;
  // The same for those that are templates: Owner::name, or empty.
  std::string methodPattern(const Record *r, const std::string &name) const;
  // One of `all` whose types are just those of the values.
  const Signature *exact(const std::vector<Signature> &all, const Arguments &given);
  bool isFunctionName(const Expression &e) const;
  void checkAccess(bool isPrivate, bool isProtected, const Record *owner, const std::string &name, int line) const;

  [[noreturn]] void unknown(const std::string &name, int line) const;

  // --- Numbers that are known now ---

  static std::int64_t fit(std::int64_t v, Form form);

  std::optional<std::int64_t> named(const std::string &name) const;

  // Only of whole numbers with 32 bits, which is enough for sizes and cases.
  std::optional<std::int64_t> constant(const Expression &e) const;
  std::int64_t wholeConstant(const Expression &e, const std::string &what) const;

  std::uint32_t checkedSize(std::uint64_t bytes, int line) const;

  // The type of a variable with its [ ].
  const Type *sized(const Variable &v, const Type *type);

  // --- Instructions ---

  std::size_t here() const { return program_->code.size(); }

  // `effect`: how many values the stack has more afterwards.
  std::size_t emit(Op op, int effect, Form form = Form::None, std::int32_t value = 0, std::uint16_t count = 0);
  void jumpTo(std::size_t jump, std::size_t target) { program_->code[jump].value = static_cast<std::int32_t>(target); }
  void jumpHere(std::size_t jump) { jumpTo(jump, here()); }
  void pushWhole(std::int64_t v);
  void pushReal(double v);
  void pushCell(Cell c);
  void pushText(const std::string &s) { texts_[s.substr(0, s.find('\0'))].push_back(emit(Op::Whole, 1)); }
  void library(Lib id, int arguments, bool result) { emit(Op::Library, (result ? 1 : 0) - arguments, Form::None, static_cast<std::int32_t>(id), static_cast<std::uint16_t>(arguments)); }

  void begin(std::uint32_t number);
  void finish();

  std::uint32_t reserve(const Type *type) { // in the frame
    const std::uint32_t a = type->alignment();
    const std::uint32_t at = (c_.frame + a - 1) / a * a;
    c_.frame = at + type->size();
    c_.largest = std::max(c_.largest, c_.frame);
    if (c_.largest > kStackBytes) fail(c_.line, "The variables of this function need more than 8192 bytes. Put large arrays outside of the functions.");
    return at;
  }
  std::uint32_t reserveStatic(const Type *type);

  // --- Values ---

  static Value stacked(const Type *type) { return {type, Value::Where::Stack}; }
  Value inObject(const Type *type, std::uint32_t address) const { return {type, Value::Where::Member, address, false, c_.thisAt}; }
  static Value part(const Value &v, const Type *type, std::uint32_t offset) { return {type, v.where, v.address + offset, v.isConst, v.slot}; }
  void storeSlot(std::uint32_t slot) { emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(slot)); }
  void loadSlot(std::uint32_t slot) { emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(slot)); }
  // Keeps a value or its address in the frame, so that it can be used several times.
  Value hold(const Value &v, int line);
  Expression heldAs(const Value &v, int line);

  void pushAddress(const Value &v, int line);

  // Turns a place into its value. An array becomes a pointer to its first element,
  // a struct stays an address.
  const Type *load(const Value &v, int line);

  // The value is on the stack, above the address if there is one.
  void store(const Value &to, bool keep);

  void convertNumber(Form from, Form to);

  // Of the value on the stack.
  void convert(const Type *from, const Type *to, int line, const char *what = "This place");

  const Type *value(const Expression &e) { return load(expression(e), e.line); }
  void valueAs(const Expression &e, const Type *to, const char *what = "This place");
  static bool isNull(const Expression &e) { return (e.kind == EKind::Whole && e.whole == 0) || (e.kind == EKind::Name && (e.text == "NULL" || e.text == "nullptr")); }

  // For if and the like: zero or not zero.
  void test(const Expression &e);
  void testOf(const Type *t, int line); // of the value on the stack
  Value clearedValue(const Type *t); // int()

  static Form common(Form a, Form b);

  // Both numbers are on the stack with this form.
  const Type *calculate(const std::string &s, Form f, int line);

  Value binary(const Expression &e);

  // The left value is on the stack.
  Value operate(const std::string &s, const Type *left, const Expression &b, bool nullB, int line);

  // Operators of classes. The left value has the type of a class.
  Value overloaded(const std::string &s, const Value &left, const Expression &b, int line);
  std::optional<Value> freeOperator(const std::string &s, const Arguments &given, int line);
  std::optional<Value> unaryOperator(const std::string &s, const Value &v, const Expression *second, int line);
  // The function that makes something else of an object, or null if there is none.
  const Signature *conversion(const Record *r, const Type *to, bool isWritten = false) const; // isWritten: also the explicit ones
  // An object whose address is on the stack becomes what it converts to, if there is one.
  const Type *simplified(const Type *t);
  const Type *plainValue(const Expression &e) { return simplified(value(e)); }

  // Two Strings are on the stack.
  const Type *texts(const std::string &s, int line);

  // As String(x) does. With one more value: base or digits.
  void asText(const Type *from, int line, const Expression *second = nullptr);

  // --- Expressions ---

  // Something is translated only to see its type. What is inside of each other
  // more often than this would take too long.
  struct Guess {
    explicit Guess(Compiler &c, int line) : count(c.c_.guesses) {
      if (++count > 8) fail(line, "This line is too complicated. Use variables for its parts.");
    }
    ~Guess() { --count; }
    Guess(const Guess &) = delete;
    Guess &operator=(const Guess &) = delete;
    int &count;
  };
  template <typename Run> const Type *typeOnly(Run run) {
    // This happens once more, and then for real.
    const std::size_t code = here(), constants = program_->constants.size(), kinds = program_->kinds.size();
    const int depth = c_.depth, line = c_.line;
    const std::uint32_t frame = c_.frame;
    const Type *type = run();
    for (auto &[content, uses] : texts_)
      while (!uses.empty() && uses.back() >= code) uses.pop_back();
    program_->code.resize(code), program_->lines.resize(code), program_->constants.resize(constants), program_->kinds.resize(kinds);
    c_.depth = depth, c_.line = line, c_.frame = frame;
    return type;
  }

  // `wanted`: its value is used.
  Value expression(const Expression &e, bool wanted = true);

  Value compile(const Expression &e, bool wanted);

  Value name(const Expression &e);

  Value variable(const Symbol &s, const std::string &name, int line);

  Value lambda(const Expression &e);
  Closure &closureOf(const Expression &e);

  Value creation(const Expression &e);

  void checkPrivate(const Symbol &s, const Expression &e) const;

  Value unary(const Expression &e);

  void checkChange(const Value &v, const Expression &e);

  // ++ and --
  Value step(const Expression &e, bool wanted);

  Value assign(const Expression &e, bool wanted);

  Value place(const Expression &e); // also of a ? b : c, if both are variables of the same type
  const Type *choice(const Expression &e);

  // The left side of . or ->, which must be a struct.
  Value object(const Expression &e);

  Value member(const Expression &e);

  Value index(const Expression &e);

  Value cast(const Expression &e);

  // --- Calls ---

  void checkCount(const Expression &e, const std::string &name, std::size_t least, std::size_t most) { checkCount(e.line, name, e.parts.size() - 1, least, most); }
  void checkCount(int line, const std::string &name, std::size_t given, std::size_t least, std::size_t most);

  Value call(const Expression &e);

  static Arguments argumentsOf(const Expression &e);
  static std::size_t least(const Signature &f) { // of the values that must be given
    std::size_t count = f.head->parameters.size();
    while (count > 0 && f.head->parameters[count - 1].start) --count;
    return count;
  }

  // How badly a value fits; empty if it does not at all.
  std::optional<int> misfit(const Type *from, const Type *to, const Variable &parameter) const;

  // Of several functions with one name the one that fits the values best.
  const Signature &chosen(const std::string &name, const std::vector<Signature> &all, const Arguments &given, int line, bool isConst = false);
  const Signature *best(const std::vector<const Signature *> &possible, const Arguments &given, int line, bool isConst);
  std::vector<const Type *> typesOf(const Arguments &given); // null for those that fit to many
  // A function of a template for these values, or null without one with this name.
  const Signature *templated(const std::string &name, const std::vector<TypeName> &types, const Arguments &given, int line, bool hasOthers = false); // null only if there are other functions to try
  std::string deduce(const Source::Pattern &p, const TypeName &pattern, const Type *type, std::vector<TypeName> &found, int line);
  void collectNew();

  // The object is on the stack already, if the function has one.
  // `direct`: the class of the object is known, so also that of a virtual function.
  Value own(const Signature &f, const std::string &fullName, const Arguments &arguments, int line, bool direct = true);
  Value called(const Shape::Parameter &result);
  Value callValue(const Type *type, const Arguments &given, const std::string &name, int line);
  Value callObject(const Value &object, const Arguments &given, const std::string &name, int line);

  // Serial has functions of its own. Where a program hands it on, for example to a
  // function with a Stream &, an object of HardwareSerial.h stands for it.
  bool isSerial(const Expression &e) const { return e.kind == EKind::Name && e.text == "Serial" && !find("Serial") && find("__serial0"); }
  Value serialObject() const;

  void argument(const Shape::Parameter &p, const Expression &given, const std::string &name);

  // Those that Arduino makes with macros or templates, for numbers of every type.
  std::optional<Value> inlined(const Expression &e, const std::string &name);

  // `below`: how many values of it are on the stack already.
  Value libraryCall(const Expression &e, const LibraryFunction &f, const std::string &name, std::size_t below);

  Value ofClass(const Expression &e, const std::string &name, const Value &v, bool direct);

  Value method(const Expression &e, const Expression &what);

  Value print(const Expression &e, bool line);

  // --- Variables ---

  void ignore(const Expression &e);

  static bool mustStart(const Type *t);

  // A new variable without a value. Its memory is 0 already.
  void init(const Value &v, int line);

  void checkMade(const Type *type, int line, bool isNow = true) const; // isNow: not only as a type of a function

  // Its class says how.
  const Signature *copierOf(const Record &r, bool intoOld) const;
  bool isCopied(const Type *type, bool intoOld) const;
  // Two addresses are on the stack: to, from.
  void copy(const Type *type, bool intoOld);
  void copier(const Record &r, bool intoOld);
  // A new object of `type` from the one whose address is on the stack. Its own address is there then.
  void copyOfStack(const Type *type);
  template <typename Run> void each(std::uint32_t at, std::uint32_t end, std::uint32_t size, Run run) {
    const std::size_t start = here();
    loadSlot(at), loadSlot(end);
    emit(Op::Less, -1);
    const std::size_t out = emit(Op::JumpIfZero, -1);
    run();
    loadSlot(at);
    emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(size));
    storeSlot(at);
    jumpTo(emit(Op::Jump, 0), start);
    jumpHere(out);
  }

  void construct(const Value &v, const Arguments &given, int line);

  // Gives a new variable its first value. Its memory is 0 before.
  void fill(const Value &to, const Expression &from);
  static bool isList(const Record &r) { return r.source && r.source->pattern == "std.initializer_list"; }
  void fillValues(const Value &to, const Arguments &given, int line);
  void fillList(const Value &to, const Expression &from);
  // From a value of another type, whose expression was translated already.
  void fillFrom(const Value &to, const Value &from, int line);

  void clear(const Value &v);

  const Type *typeOf(const Variable &v);

  void checkVariable(const Variable &v, const Type *type);
  // A const number can be a size or a case.
  void findConstantOf(const Variable &v, Symbol &s);

  void global(const Variable &v);

  // int Counter::count = 0;
  void staticField(const Variable &v, const std::string &owner);

  void local(const Variable &v);

  // --- Statements ---

  template <typename Run> void scoped(Run run) {
    const std::uint32_t frame = c_.frame;
    c_.scopes.emplace_back();
    run();
    c_.scopes.pop_back();
    c_.frame = frame;
  }

  void statement(const Statement &s);

  void perform(const Statement &s);

  Loop body(const Statement &s);
  void leave(const Loop &loop);

  // for (int x : array)
  void forEach(const Statement &s);
  Value listAsArray(const Expression &e);

  void choose(const Statement &s);

  // True if every way through it ends with return.
  static bool returns(const Statement &s);

  void giveBack(const Statement &s); // return

  void function(const Signature &f);

  // The object is a parameter before all others: its address.
  Procedure::Parameter startThis();

  // The first values of the fields of a new object, in their order.
  void startFields(const Record &r, const std::vector<Function::Start> &starts);

  void starter(const Record &r);

  Source &source_;
  const Tree &tree_;
  const Board &board_;
  std::shared_ptr<Program> program_;
  std::deque<Type> types_; // their addresses stay
  std::deque<Shape> shapes_;
  std::map<std::string, Record> records_;
  std::set<std::string> enums_;
  std::map<std::string, std::vector<Signature>> functions_; // those of a class as Class::name
  std::uint32_t numbers_ = 0; // of functions so far
  std::set<std::uint32_t> used_;
  std::vector<std::pair<const Record *, const Variable *>> staticFields_;
  std::map<std::string, std::int64_t> early_; // const numbers, while the structs are read
  Scope globals_; // those outside of the functions
  std::map<std::string, std::vector<std::size_t>> texts_; // and the instructions that need their address
  std::size_t collected_ = 0; // of the items of the tree
  std::map<const Lambda *, Closure> closures_;
  std::map<const Variable *, std::pair<std::uint32_t, std::uint32_t>> statics_; // of the functions: where they are, and whether they have their value
  std::deque<Value> held_; // see heldAs()
  std::vector<std::pair<const Record *, bool>> copiersToMake_;
  std::vector<const Variable *> late_; // variables that came with a template
  const Type *resultOfLambda_ = nullptr; // that was translated last
  bool started_ = false; // the variables of the program have their code
  Context c_;
};

} // namespace mcu::translation
