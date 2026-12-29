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

void Compiler::checkCount(int line, const std::string &name, std::size_t given, std::size_t least, std::size_t most) {
  if (given >= least && given <= most) return;
  const std::string wanted = least == most ? std::to_string(least) : std::to_string(least) + " to " + std::to_string(most);
  fail(line, name + "() needs " + (most == 0 ? std::string("no value") : wanted + (most == 1 ? " value" : " values")) + ", but " + (given == 0 ? std::string("none is") : std::to_string(given) + (given == 1 ? " is" : " are")) + " given.");
}

Value Compiler::call(const Expression &e) {
  const Expression &what = *e.parts[0];
  if (what.kind == EKind::Member) return method(e, what);
  const Arguments given = argumentsOf(e);
  if (what.kind != EKind::Name) {
    const Value v = expression(what);
    if (v.type->isRecord()) return callObject(v, given, "This object", e.line);
    if (!v.type->isFunction()) fail(e.line, "Only a function can be called with ( ).");
    return callValue(load(v, e.line), given, "This function", e.line);
  }
  const std::string &name = what.text;
  // Something with a shorter reach hides what has the same name outside.
  const Symbol *const s = find(name);
  const bool isNear = s && (!c_.owner || findLocal(c_, name) || !methods(c_.owner, name));
  if (s && isNear) {
    if (s->type->isFunction() || s->type->isRecord()) {
      checkPrivate(*s, what);
      const Value v = variable(*s, name, e.line);
      return v.type->isRecord() ? callObject(v, given, name, e.line) : callValue(load(v, e.line), given, name, e.line);
    }
    if (!functions_.contains(name)) fail(e.line, name + " is a variable and not a function.");
  }
  const auto inThis = [&](const std::vector<Signature> &all, bool direct) {
    const Signature &f = chosen(name, all, given, e.line);
    if (f.hasThis()) {
      if (!c_.hasThis) fail(e.line, name + "() belongs to an object, which a static function does not have.");
      loadSlot(c_.thisAt);
    }
    return own(f, name, given, e.line, direct);
  };
  if (c_.owner && name != c_.owner->name)
    if (const std::string pattern = methodPattern(c_.owner, name); !pattern.empty()) {
      const auto *all = methods(c_.owner, name);
      const Signature *found = all && what.arguments.empty() ? exact(*all, given) : nullptr;
      if (!found) found = templated(pattern, what.arguments, given, e.line, all && what.arguments.empty());
      const Signature &f = found ? *found : chosen(name, *all, given, e.line);
      if (f.hasThis()) {
        if (!c_.hasThis) fail(e.line, name + "() belongs to an object, which a static function does not have.");
        loadSlot(c_.thisAt);
      }
      return own(f, name, given, e.line);
    }
  if (c_.owner && name != c_.owner->name)
    if (const auto *all = methods(c_.owner, name)) return inThis(*all, false);
  if (const auto it = functions_.find(name); it != functions_.end()) {
    const Record *of = it->second[0].owner;
    if (of && c_.owner && c_.owner->stepsTo(of) >= 0) return inThis(it->second, true); // Base::show()
    if (!source_.patterns(name) || !e.parts[0]->arguments.empty()) {
      const Signature &f = chosen(name, it->second, given, e.line);
      if (f.hasThis()) fail(e.line, shortName(name) + "() needs an object: write the name of a variable and a point before it.");
      return own(f, name, given, e.line);
    }
    // There are templates with this name, too. A function that fits exactly comes first.
    const Signature *f = exact(it->second, given);
    if (!f) f = templated(name, {}, given, e.line, true);
    if (!f) f = &chosen(name, it->second, given, e.line);
    if (!f->hasThis()) return own(*f, name, given, e.line);
  }
  if (const std::string owner = ownerOf(name); !owner.empty())
    if (const Record *r = recordOf(owner))
      if (const auto *all = methods(r, shortName(name))) {
        if (c_.owner && c_.owner->stepsTo(r) >= 0) return inThis(*all, true);
        const Signature &f = chosen(name, *all, given, e.line);
        if (f.hasThis()) fail(e.line, shortName(name) + "() needs an object: write the name of a variable and a point before it.");
        return own(f, name, given, e.line);
      }
  if (const Signature *f = templated(name, what.arguments, given, e.line)) {
    if (f->hasThis()) fail(e.line, shortName(name) + "() needs an object: write the name of a variable and a point before it.");
    return own(*f, name, given, e.line);
  }
  if (name == "std.move") return checkCount(e, "std::move", 1, 1), expression(*e.parts[1]);
  if (name == "F" || name == "digitalPinToInterrupt" || name == "PSTR") return checkCount(e, name, 1, 1), expression(*e.parts[1]);
  if (const auto v = inlined(e, name)) return *v;
  if (const LibraryFunction *f = findFunction(name)) return libraryCall(e, *f, name, 0);
  if (named(name)) fail(e.line, name + " is a number and not a function.");
  unknown(name, e.line);
}

const Signature *Compiler::exact(const std::vector<Signature> &all, const Arguments &given) {
  const std::vector<const Type *> types = typesOf(given);
  for (const Signature &f : all) {
    bool isExact = f.types.size() == given.size();
    for (std::size_t i = 0; i < given.size() && isExact; ++i) isExact = types[i] == f.types[i];
    if (isExact) return &f;
  }
  return nullptr;
}

Value Compiler::called(const Shape::Parameter &result) {
  if (result.isReference) return {result.type, Value::Where::Place, 0, result.isConst};
  if (!result.type->isRecord()) return stacked(result.type);
  // It still lies in the frame of the function, where the next call would overwrite it.
  const std::uint32_t from = reserve(simple(Form::Address)), at = reserve(result.type);
  storeSlot(from);
  emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
  loadSlot(from);
  emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(result.type->size()));
  return {result.type, Value::Where::Local, at, false, 0, true};
}

Value Compiler::callValue(const Type *type, const Arguments &given, const std::string &name, int line) {
  const Shape &shape = *type->shape;
  checkCount(line, name, given.size(), shape.parameters.size(), shape.parameters.size());
  for (std::size_t i = 0; i < given.size(); ++i) argument(shape.parameters[i], *given[i], name);
  const bool result = shape.result.type->kind != Type::Kind::Void;
  emit(Op::CallValue, (result ? 0 : -1) - static_cast<int>(given.size()), Form::None, 0, static_cast<std::uint16_t>(given.size()));
  return called(shape.result);
}

Value Compiler::callObject(const Value &object, const Arguments &given, const std::string &name, int line) {
  const auto *all = methods(object.type->record, "operator()");
  if (!all) fail(line, name + " is a variable and not a function.");
  const Signature &f = chosen("operator()", *all, given, line, object.isConst);
  if (object.where != Value::Where::Place && object.where != Value::Where::Stack) pushAddress(object, line);
  return own(f, name, given, line, false);
}

Compiler::Arguments Compiler::argumentsOf(const Expression &e) {
  Arguments all;
  for (std::size_t i = 1; i < e.parts.size(); ++i) all.push_back(e.parts[i].get());
  return all;
}

std::optional<int> Compiler::misfit(const Type *from, const Type *to, const Variable &parameter) const {
  if (from == to) return 0;
  if (from->isRecord() && to->isRecord())
    if (const int steps = from->record->stepsTo(to->record); steps > 0) return steps;
  if (parameter.type.isReference && !parameter.type.isConst) return std::nullopt;
  if (to->isRecord()) { // made from it
    if (from->isRecord() && conversion(from->record, to)) return 8;
    if (const auto it = functions_.find(to->record->name + "::" + to->record->name); it != functions_.end())
      for (const Signature &f : it->second)
        if (least(f) <= 1 && !f.types.empty() && !f.types[0]->isRecord() && misfit(from, f.types[0], f.head->parameters[0])) return 8;
    return std::nullopt;
  }
  if (from->isRecord()) {
    if (to->isFunction() && to->shape->holds && methods(from->record, "operator()")) return 3;
    return conversion(from->record, to) ? std::optional(8) : std::nullopt;
  }
  if (to->isFunction()) return from->isFunction() && fits(*from->shape, *to->shape) ? std::optional(1) : std::nullopt;
  if (from->isNumber() && to->isNumber()) return isReal(from->form) == isReal(to->form) ? sizeOf(from->form) <= sizeOf(to->form) ? 1 : 2 : 4;
  if (to->kind == Type::Kind::Text) return isLetters(from) ? std::optional(3) : from->isNumber() && from->form == Form::Char ? std::optional(5) : std::nullopt;
  if (to->kind == Type::Kind::Pointer && from->kind == Type::Kind::Pointer) {
    if (from->of == to->of) return 0;
    if (from->of->isRecord() && to->of->isRecord())
      if (const int steps = from->of->record->stepsTo(to->of->record); steps > 0) return steps;
    if (from->of->kind == Type::Kind::Void || to->of->kind == Type::Kind::Void || (to->of->isNumber() && sizeOf(to->of->form) == 1)) return 3;
    return std::nullopt;
  }
  if (to->isNumber() && to->form == Form::Bool && (from->kind == Type::Kind::Pointer || from->isFunction())) return 6;
  return std::nullopt;
}

std::vector<const Type *> Compiler::typesOf(const Arguments &given) {
  const Guess guess(*this, c_.line);
  std::vector<const Type *> types;
  for (const Expression *e : given) {
    const auto several = isFunctionName(*e) ? functions_.find(e->kind == EKind::Unary ? e->parts[0]->text : e->text) : functions_.end();
    if (e->kind == EKind::List || isNull(*e) || (several != functions_.end() && several->second.size() > 1)) types.push_back(nullptr);
    else types.push_back(isSerial(*e) ? serialObject().type : typeOnly([&] { return value(*e); }));
  }
  return types;
}

const Signature *Compiler::best(const std::vector<const Signature *> &possible, const Arguments &given, int line, bool isConst) {
  if (possible.size() < 2) return possible.empty() ? nullptr : possible[0];
  // X &at(int) and const X &at(int) const
  if (std::all_of(possible.begin(), possible.end(), [&](const Signature *f) { return f->types == possible[0]->types; })) {
    const auto it = std::find_if(possible.begin(), possible.end(), [&](const Signature *f) { return f->isConst == isConst; });
    return it == possible.end() ? possible[0] : *it;
  }
  c_.line = line;
  const std::vector<const Type *> types = typesOf(given);
  const Signature *found = nullptr;
  int least = 0;
  for (const Signature *f : possible) {
    int sum = f->isConst == isConst ? 0 : 1;
    bool fits = true;
    for (std::size_t i = 0; i < given.size() && fits; ++i) {
      const Type *to = f->types[i];
      std::optional<int> m;
      if (types[i]) m = misfit(types[i], to, f->head->parameters[i]);
      else if (given[i]->kind == EKind::List) m = to->isRecord() ? std::optional(1) : given[i]->parts.size() == 1 ? std::optional(2) : std::nullopt;
      else if (isNull(*given[i])) m = to->isNumber() ? given[i]->kind == EKind::Whole ? 0 : 9 : to->isRecord() ? 9 : 1;
      else m = to->isFunction() ? std::optional(1) : std::nullopt;
      fits = m.has_value();
      sum += 2 * m.value_or(0);
    }
    if (fits && (!found || sum < least)) found = f, least = sum;
  }
  return found;
}

const Signature &Compiler::chosen(const std::string &name, const std::vector<Signature> &all, const Arguments &given, int line, bool isConst) {
  if (all.size() == 1) return all[0];
  std::vector<const Signature *> possible;
  for (const Signature &f : all)
    if (given.size() >= least(f) && given.size() <= f.types.size()) possible.push_back(&f);
  if (possible.empty()) fail(line, "There is no " + shortName(name) + "() for " + (given.empty() ? std::string("no value") : std::to_string(given.size()) + (given.size() == 1 ? " value" : " values")) + ".");
  const Signature *f = best(possible, given, line, isConst);
  if (!f) fail(line, "None of the functions " + shortName(name) + "() fits these values.");
  return *f;
}

std::string Compiler::deduce(const Source::Pattern &p, const TypeName &pattern, const Type *type, std::vector<TypeName> &found, int line) {
  const auto indexOf = [&](const std::string &name) { return static_cast<std::size_t>(std::find(p.names.begin(), p.names.end(), name) - p.names.begin()); };
  const auto bind = [&](std::size_t i, TypeName value) -> std::string {
    value.isConst = value.isReference = false;
    TypeName &old = found[i];
    if (old.name.empty() && !old.isNumber && !old.function) return old = std::move(value), "";
    if (spelled(old) == spelled(value)) return "";
    return p.names[i] + " cannot be " + spelled(old) + " and " + spelled(value) + " at once. Give the values the same type, or write it between < >.";
  };
  if (!pattern.arrayName.empty() || pattern.array > 0) {
    if (type->kind != Type::Kind::Array) return "This needs an array.";
    TypeName number;
    number.isNumber = true, number.number = type->count;
    if (!pattern.arrayName.empty())
      if (const std::string error = bind(indexOf(pattern.arrayName), number); !error.empty()) return error;
    TypeName inner = pattern;
    inner.array = 0, inner.arrayName.clear();
    return deduce(p, inner, type->of, found, line);
  }
  if (type->kind == Type::Kind::Array) type = pointerTo(type->of);
  for (int i = 0; i < pattern.pointers; ++i) {
    if (type->kind != Type::Kind::Pointer) return "This needs a pointer.";
    type = type->of;
  }
  if (pattern.function) {
    if (!type->isFunction() || type->shape->parameters.size() != pattern.function->parameters.size()) return "This needs a function.";
    if (const std::string error = deduce(p, pattern.function->result, type->shape->result.type, found, line); !error.empty()) return error;
    for (std::size_t i = 0; i < type->shape->parameters.size(); ++i)
      if (const std::string error = deduce(p, pattern.function->parameters[i], type->shape->parameters[i].type, found, line); !error.empty()) return error;
    return "";
  }
  if (const std::size_t i = indexOf(pattern.name); i < p.names.size()) return bind(i, nameOf(type, line));
  if (pattern.arguments.empty()) return "";
  const Record *r = type->isRecord() ? type->record : nullptr;
  while (r && !(r->source && r->source->pattern == pattern.name)) r = r->parent();
  if (!r) return "This needs a " + pattern.name + "<...>, but it is " + shown(type) + ".";
  for (std::size_t i = 0; i < pattern.arguments.size() && i < r->source->arguments.size(); ++i) {
    const TypeName &inner = pattern.arguments[i], &given = r->source->arguments[i];
    std::string error;
    if (!given.isNumber) error = deduce(p, inner, resolve(given, line), found, line);
    else if (const std::size_t n = indexOf(inner.name); n < p.names.size()) error = bind(n, given);
    else if (inner.number != given.number) error = "This is another " + pattern.name + "<...>.";
    if (!error.empty()) return error;
  }
  return "";
}

const Signature *Compiler::templated(const std::string &name, const std::vector<TypeName> &types, const Arguments &given, int line, bool hasOthers) {
  const auto *patterns = source_.patterns(name);
  if (!patterns) return nullptr;
  const Guess guess(*this, line);
  std::string error;
  for (std::size_t n = 0; n < patterns->size(); ++n) {
    const Source::Pattern &p = (*patterns)[n];
    if (types.size() > p.names.size()) continue;
    const bool isCall = !given.empty() || p.parameters.empty() || types.size() < p.names.size();
    if (isCall && (given.size() < p.least || given.size() > p.parameters.size())) {
      if (error.empty()) error = "There is no " + name + "() for " + std::to_string(given.size()) + (given.size() == 1 ? " value." : " values.");
      continue;
    }
    std::vector<TypeName> found(p.names.size());
    std::copy_n(types.begin(), std::min(types.size(), found.size()), found.begin());
    std::string wrong;
    for (std::size_t i = 0; i < given.size() && wrong.empty(); ++i) {
      const TypeName &wanted = p.parameters[i];
      if (given[i]->kind == EKind::List || (isNull(*given[i]) && (given[i]->kind != EKind::Whole || wanted.pointers > 0))) continue;
      // What stands in the < > already does not have to come from the values.
      const auto direct = std::find(p.names.begin(), p.names.end(), wanted.name);
      if (direct != p.names.end() && static_cast<std::size_t>(direct - p.names.begin()) < types.size()) continue;
      const Type *type = isSerial(*given[i]) ? serialObject().type : typeOnly([&] { return expression(*given[i]).type; });
      wrong = deduce(p, wanted, type, found, given[i]->line);
    }
    for (std::size_t i = 0; i < found.size() && wrong.empty(); ++i) {
      if (!found[i].name.empty() || found[i].isNumber || found[i].function) continue;
      found[i] = p.defaults[i];
      if (found[i].name.empty() && !found[i].isNumber && !found[i].function) wrong = p.names[i] + " cannot be found out from these values. Write it between < >: " + name + "<...>(...)";
    }
    if (!wrong.empty()) {
      error = wrong;
      continue;
    }
    const std::string full = source_.make(name, n, found, line);
    collectNew();
    return &functions_.at(full).back();
  }
  if (hasOthers) return nullptr;
  fail(line, error.empty() ? shortName(name) + "() has too many values between its < >." : error);
}

Value Compiler::own(const Signature &f, const std::string &fullName, const Arguments &arguments, int line, bool direct) {
  const std::string name = f.closure ? fullName : shortName(fullName);
  if (f.owner && !f.closure) checkAccess(f.isPrivate, f.isProtected, f.owner, name + "()", line);
  const bool isVirtual = f.slot >= 0 && !direct;
  if (!isVirtual) used_.insert(f.number);
  const auto &parameters = f.head->parameters;
  checkCount(line, name, arguments.size(), least(f), parameters.size());
  for (std::size_t i = 0; i < parameters.size(); ++i) {
    const bool left = i >= arguments.size();
    const Expression &given = left ? *parameters[i].start : *arguments[i];
    const Record *const caller = c_.owner;
    if (left) c_.owner = f.owner; // where the names of this value belong
    argument({f.types[i], parameters[i].type.isReference, parameters[i].type.isConst}, given, name);
    c_.owner = caller;
  }
  const int effect = (f.result->kind != Type::Kind::Void ? 1 : 0) - static_cast<int>(parameters.size()) - (f.hasThis() ? 1 : 0);
  if (isVirtual) emit(Op::CallVirtual, effect, Form::None, static_cast<std::int32_t>(f.owner->idAt * 256 + parameters.size()), static_cast<std::uint16_t>(f.slot));
  else emit(Op::Call, effect, Form::None, static_cast<std::int32_t>(f.number));
  return called({f.result, f.isReference, f.isConstResult});
}

Value Compiler::serialObject() const {
  const Symbol &s = *find("__serial0");
  return {s.type, Value::Where::Static, s.address};
}

void Compiler::argument(const Shape::Parameter &p, const Expression &given, const std::string &name) {
  const Type *type = p.type;
  const std::string what = name + "()";
  const auto temporary = [&] {
    const Value made{type, Value::Where::Local, reserve(type)}; // a variable without a name, until the instruction ends
    if (type->memoryForm() == Form::None) clear(made);
    return made;
  };
  if (p.isReference && !p.isConst && given.kind == EKind::List) fail(given.line, what + " changes this value, so it needs a variable here.");
  if (type->isRecord() && given.kind == EKind::List) {
    const Value made = temporary();
    fill(made, given);
    return pushAddress(made, given.line);
  }
  if (!p.isReference && !type->isRecord()) return valueAs(given, type, what.c_str());
  if (p.isReference && !type->isRecord() && (given.kind == EKind::List || isNull(given) || (type->isFunction() && isFunctionName(given)))) {
    if (!p.isConst) fail(given.line, what + " changes this value, so it needs a variable of the same type here.");
    valueAs(given, type, what.c_str());
    const Value made = temporary();
    store(made, false);
    return pushAddress(made, given.line);
  }
  const Value v = type->isRecord() && isSerial(given) ? serialObject() : p.isReference ? place(given) : expression(given);
  const bool isBelow = v.type->isRecord() && type->isRecord() && v.type->record->stepsTo(type->record) >= 0;
  if (!p.isReference) {
    if (isBelow) {
      if (v.where != Value::Where::Stack) pushAddress(v, given.line);
      if (v.type != type || (!v.isNew && isCopied(type, false))) copyOfStack(type);
      return;
    }
  } else if (v.where != Value::Where::Stack && v.where != Value::Where::Letter && (v.type == type || isBelow)) {
    if (v.isConst && !p.isConst) fail(given.line, what + " would change this, but it is const.");
    return pushAddress(v, given.line);
  } else if (isBelow) {
    return; // its address
  } else if (!p.isConst) {
    fail(given.line, what + " changes this value, so it needs a variable of the same type here.");
  }
  if (type->isRecord()) {
    const Value from = hold(v, given.line), made = temporary();
    fillFrom(made, from, given.line);
    return pushAddress(made, given.line);
  }
  if (type->kind == Type::Kind::Array) fail(given.line, what + " needs an array with " + std::to_string(type->count) + " places of the same type.");
  convert(load(v, given.line), type, given.line, what.c_str());
  const Value made = temporary();
  store(made, false);
  pushAddress(made, given.line);
}

std::optional<Value> Compiler::inlined(const Expression &e, const std::string &name) {
  const auto arg = [&e](std::size_t i) -> const Expression & { return *e.parts[i]; };
  const auto number = [&](std::size_t i) {
    const Type *t = plainValue(arg(i));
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
    const std::uint32_t frame = c_.frame;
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
    c_.frame = frame;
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

Value Compiler::libraryCall(const Expression &e, const LibraryFunction &f, const std::string &name, std::size_t below) {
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
    case 'S': asText(plainValue(a), a.line); break;
    case 'p':
      if (isNull(a)) pushWhole(0);
      else if (const Value v = expression(a); load(v, a.line)->kind != Type::Kind::Pointer) fail(a.line, what + " needs an array or a pointer here.");
      break;
    case 'f': {
      if (isFunctionName(a)) {
        const std::string &wanted = a.kind == EKind::Unary ? a.parts[0]->text : a.text;
        const Signature *f0 = plain(wanted);
        if (!f0 || f0->result->kind != Type::Kind::Void) fail(a.line, "The function " + wanted + " must be void and without parameters to be used here.");
        used_.insert(f0->number);
        pushWhole(f0->number);
        break;
      }
      const Type *const wanted = functionType(Shape{{nothing()}, {}, true});
      if (a.kind == EKind::Lambda) {
        valueAs(a, wanted, what.c_str());
        break;
      }
      const Type *t = value(a);
      if (!t->isFunction() && !(t->isRecord() && methods(t->record, "operator()"))) fail(a.line, a.kind == EKind::Call ? what + " needs only the name of the function, without ( )." : what + " needs the name of a function here.");
      convert(t, wanted, a.line, what.c_str());
      break;
    }
    case 'F': valueAs(a, functionType(Shape{{nothing()}, {{pointerTo(nothing())}}, true}), what.c_str()); break;
    default: fail(a.line, what + " cannot be used like this."); // a letter that is missing here would leave its value out
    }
  }
  if (more) {
    std::string given;
    for (std::size_t i = kinds.size() + 1; i < e.parts.size(); ++i, ++count) {
      const Type *t = plainValue(*e.parts[i]);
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
  case 'l': return stacked(simple(Form::I64));
  case 'b': return stacked(simple(Form::Bool));
  case 'c': return stacked(simple(Form::Char));
  case 'd': return stacked(simple(Form::F64));
  case 'S': return stacked(text());
  case 'p':
  case 's': return stacked(letters());
  case 'P': return stacked(pointerTo(nothing()));
  default: return stacked(nothing());
  }
}

Value Compiler::ofClass(const Expression &e, const std::string &name, const Value &v, bool direct) {
  const Record &r = *v.type->record;
  const auto *const all = shortName(r.name) == name ? nullptr : methods(&r, name);
  // A field that is a function.
  const Record *holder = &r;
  while (holder && !holder->members.contains(name)) holder = holder->parent();
  if (!all && holder && (holder->members.at(name).type->isFunction() || holder->members.at(name).type->isRecord())) {
    const Expression object = heldAs(v, e.line);
    Expression field{EKind::Member, e.line, name};
    field.parts.push_back(std::make_unique<Expression>(Expression{object.kind, object.line, {}, object.whole}));
    const Value f = member(field);
    return f.type->isRecord() ? callObject(f, argumentsOf(e), name, e.line) : callValue(load(f, e.line), argumentsOf(e), name, e.line);
  }
  // printf() of a class that is made from Print: any number of values, which only the table of functions can have.
  if (const auto print = methods(&r, "__text"); name == "printf" && !all && print) {
    const Signature &f = (*print)[0];
    if (v.where != Value::Where::Place && v.where != Value::Where::Stack) pushAddress(v, e.line);
    libraryCall(e, *findFunction("__format"), name, 0);
    used_.insert(f.number);
    emit(Op::Call, -1, Form::None, static_cast<std::int32_t>(f.number));
    return stacked(f.result);
  }
  const std::string pattern = methodPattern(&r, name);
  if (!all && pattern.empty()) {
    if (holder) fail(e.line, name + " is a field of " + r.name + " and not a function. Write it without ( ).");
    std::string best;
    std::size_t least = std::max<std::size_t>(3, name.size() / 2);
    for (const Record *in = &r; in; in = in->parent())
      for (const auto &[other, those] : functions_)
        if (other.starts_with(in->name + "::") && other != in->name + "::" + in->name && !those[0].isPrivate)
          if (const std::size_t d = apart(name, other.substr(in->name.size() + 2)); d < least) least = d, best = other.substr(in->name.size() + 2);
    fail(e.line, r.name + " has no function " + name + "()" + (best.empty() ? "." : ". Do you mean " + best + "()?"));
  }
  const Arguments given = argumentsOf(e);
  const std::vector<TypeName> &types = e.parts[0]->arguments;
  const Signature *found = !pattern.empty() && all && types.empty() ? exact(*all, given) : nullptr;
  if (!found && !pattern.empty()) found = templated(pattern, types, given, e.line, all && types.empty());
  const Signature &f = found ? *found : chosen(name, *all, given, e.line, v.isConst);
  const bool there = v.where == Value::Where::Place || v.where == Value::Where::Stack;
  if (f.hasThis() && !there) pushAddress(v, e.line);
  if (!f.hasThis() && there) emit(Op::Drop, -1);
  return own(f, name, given, e.line, direct);
}

Value Compiler::method(const Expression &e, const Expression &what) {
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
      if (name == "write" && e.parts.size() == 3) return libraryCall(e, *findSerial("writeMany"), "Serial.write", 0);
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
  if (v.type->isRecord()) {
    // Which class it really has is known for a variable, and not behind a pointer or a reference.
    const Symbol *symbol = object.kind == EKind::Name ? find(object.text) : nullptr;
    const bool direct = !what.arrow && ((symbol && !symbol->isReference) || v.where == Value::Where::Local || v.where == Value::Where::Static || (object.kind == EKind::Member && v.where != Value::Where::Place));
    return ofClass(e, name, v, direct);
  }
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
    asText(plainValue(*e.parts[1]), e.line);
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

Value Compiler::print(const Expression &e, bool line) {
  checkCount(e, line ? "Serial.println" : "Serial.print", line ? 0 : 1, 2);
  const Type *given = e.parts.size() > 1 && !isSerial(*e.parts[1]) ? typeOnly([&] { return expression(*e.parts[1]).type; }) : nullptr;
  if (given && given->isRecord() && methods(given->record, "toString")) { // an IPAddress
    checkCount(e, line ? "Serial.println" : "Serial.print", 1, 1);
    Expression call{EKind::Call, e.line, {}};
    call.parts.push_back(std::make_unique<Expression>(Expression{EKind::Name, e.line, "toString"}));
    load(ofClass(call, "toString", expression(*e.parts[1]), false), e.line);
    library(Lib::PrintText, 1, false);
  } else if (const auto time = functions_.find("__timeText"); given && time != functions_.end() && given->kind == Type::Kind::Pointer && given->of->isRecord() && given->of->record->name == "tm") {
    Arguments values{e.parts[1].get()};
    if (e.parts.size() > 2) values.push_back(e.parts[2].get());
    load(own(chosen("__timeText", time->second, values, e.line, false), "__timeText", values, e.line, false), e.line);
    library(Lib::PrintText, 1, false);
  } else if (e.parts.size() > 1) {
    const Type *t = plainValue(*e.parts[1]);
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

} // namespace mcu::translation
