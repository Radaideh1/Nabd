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

Compiler::Arguments Compiler::argumentsOf(const Expression &e) {
  Arguments all;
  for (std::size_t i = 1; i < e.parts.size(); ++i) all.push_back(e.parts[i].get());
  return all;
}

std::optional<int> Compiler::misfit(const Type *from, const Type *to, const Variable &parameter) const {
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

const Signature &Compiler::chosen(const std::string &name, const std::vector<Signature> &all, const Arguments &given, int line) {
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

Value Compiler::own(const Signature &f, const std::string &fullName, const Arguments &arguments, int line) {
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

Value Compiler::serialObject() const {
  const Symbol &s = *find("__serial0");
  return {s.type, Value::Where::Static, s.address};
}

void Compiler::argument(const Signature &f, std::size_t i, const Expression &given, const std::string &name) {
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

std::optional<Value> Compiler::inlined(const Expression &e, const std::string &name) {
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

Value Compiler::ofClass(const Expression &e, const std::string &name, const Value &v) {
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

Value Compiler::print(const Expression &e, bool line) {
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

} // namespace mcu::translation
