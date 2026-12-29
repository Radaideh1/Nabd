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

std::size_t Compiler::emit(Op op, int effect, Form form, std::int32_t value, std::uint16_t count) {
  if (program_->code.size() >= kMaxCode) fail(c_.line, "The program is too long.");
  program_->code.push_back({op, form, count, value});
  program_->lines.push_back(c_.line);
  c_.depth += effect;
  c_.deepest = std::max(c_.deepest, c_.depth);
  return program_->code.size() - 1;
}

void Compiler::pushWhole(std::int64_t v) {
  if (v >= INT32_MIN && v <= INT32_MAX) return void(emit(Op::Whole, 1, Form::None, static_cast<std::int32_t>(v)));
  Cell c;
  c.whole = v;
  pushCell(c);
}

void Compiler::pushReal(double v) {
  Cell c;
  c.real = v;
  pushCell(c);
}

void Compiler::pushCell(Cell c) {
  program_->constants.push_back(c);
  emit(Op::Constant, 1, Form::None, static_cast<std::int32_t>(program_->constants.size() - 1));
}

void Compiler::begin(std::uint32_t number) {
  if (program_->procedures.size() <= number) program_->procedures.resize(number + 1);
  c_ = {};
  c_.number = number;
  program_->procedures[number].start = static_cast<std::uint32_t>(here());
}

void Compiler::finish() {
  program_->procedures[c_.number].frame = (c_.largest + 7) / 8 * 8;
  program_->procedures[c_.number].depth = static_cast<std::uint32_t>(c_.deepest) + 1;
  c_ = {};
}

std::uint32_t Compiler::reserveStatic(const Type *type) {
  align(program_->memory, 8);
  const std::uint32_t at = kFirstAddress + static_cast<std::uint32_t>(program_->memory.size());
  program_->memory.resize(program_->memory.size() + type->size());
  if (program_->memory.size() > kMaxStatic) fail(c_.line, "The variables of this program need more memory than the board has.");
  return at;
}

void Compiler::pushAddress(const Value &v, int line) {
  switch (v.where) {
  case Value::Where::Local: emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(v.address)); break;
  case Value::Where::Static: emit(Op::Whole, 1, Form::None, static_cast<std::int32_t>(v.address)); break;
  case Value::Where::Member:
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(v.slot));
    if (v.address) emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(v.address));
    break;
  case Value::Where::Place: break;
  default: fail(line, "This has no place in the memory. Only a variable has one.");
  }
}

Value Compiler::hold(const Value &v, int line) {
  if (v.where == Value::Where::Local || v.where == Value::Where::Static || v.where == Value::Where::Member) return v;
  if (v.where == Value::Where::Place || (v.where == Value::Where::Stack && v.type->isRecord())) {
    const std::uint32_t slot = reserve(simple(Form::Address));
    storeSlot(slot);
    return {v.type, Value::Where::Member, 0, v.isConst, slot, v.isNew};
  }
  if (v.type->kind == Type::Kind::Void) fail(line, "A value is needed here, but this function gives none.");
  const Type *type = load(v, line);
  const Value kept{type, Value::Where::Local, reserve(type), true};
  store(kept, false);
  return kept;
}

Expression Compiler::heldAs(const Value &v, int line) {
  held_.push_back(hold(v, line));
  Expression e{EKind::Held, line};
  e.whole = held_.size() - 1;
  return e;
}

const Type *Compiler::load(const Value &v, int line) {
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

void Compiler::store(const Value &to, bool keep) {
  const Form form = to.type->memoryForm();
  if (to.where == Value::Where::Letter) {
    if (keep) fail(c_.line, "Store a character of a String in a line of its own.");
    return library(Lib::SetCharacter, 3, false);
  }
  if (to.where == Value::Where::Place) return void(emit(keep ? Op::StoreKeep : Op::Store, keep ? -1 : -2, form));
  if (keep) emit(Op::Duplicate, 1);
  if (to.where == Value::Where::Member) {
    pushAddress(to, c_.line);
    emit(Op::Swap, 0);
    return void(emit(Op::Store, -2, form));
  }
  emit(to.where == Value::Where::Local ? Op::StoreLocal : Op::StoreStatic, -1, form, static_cast<std::int32_t>(to.address));
}

void Compiler::convertNumber(Form from, Form to) {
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

void Compiler::convert(const Type *from, const Type *to, int line, const char *what) {
  if (from == to) return;
  if (from->kind == Type::Kind::Void) fail(line, std::string(what) + " needs a value, but this function gives none.");
  if (from->isNumber() && to->isNumber()) return convertNumber(from->form, to->form);
  if (from->isRecord() && !to->isRecord()) {
    if (const Signature *f = conversion(from->record, to)) return convert(load(own(*f, f->head->name, {}, line), line), to, line, what);
    if (const auto *call = to->isFunction() ? methods(from->record, "operator()") : nullptr) { // a closure
      const Signature *fitting = nullptr;
      for (const Signature &f : *call)
        if (f.owner == from->record && fits(*functionType(f)->shape, *to->shape)) fitting = &f;
      if (fitting && !to->shape->holds) fail(line, std::string(what) + " needs a plain function, but this one keeps variables of its own. Use std::function, or leave its [ ] empty and make the variables global.");
      if (fitting) {
        used_.insert(fitting->number);
        pushWhole(fitting->number), pushWhole(from->size());
        return library(Lib::Closure, 3, true);
      }
    }
  }
  if (to->isFunction()) {
    if (from->isFunction() && fits(*from->shape, *to->shape)) {
      if (from->shape->holds && !to->shape->holds) fail(line, std::string(what) + " needs a plain function, but a std::function can keep variables of its own.");
      return;
    }
    fail(line, std::string(what) + " needs a function with " + spelled(nameOf(to, line)) + (from->isFunction() ? ", but this one is " + spelled(nameOf(from, line)) : ", but this is " + shown(from)) + ".");
  }
  if (to->kind == Type::Kind::Text && isLetters(from)) return library(Lib::FromText, 1, true);
  if (to->kind == Type::Kind::Text && from->isNumber()) {
    if (from->form == Form::Char) return library(Lib::FromCharacter, 1, true);
    fail(line, std::string(what) + " needs a String. Write String(...) around the number.");
  }
  if (to->kind == Type::Kind::Pointer && from->kind == Type::Kind::Pointer) {
    const auto bytes = [](const Type *t) { return t->of->kind == Type::Kind::Void || (t->of->kind == Type::Kind::Simple && sizeOf(t->of->form) == 1); };
    if (from->of == to->of || bytes(to) || from->of->kind == Type::Kind::Void) return;
    if (from->of->isRecord() && to->of->isRecord() && from->of->record->stepsTo(to->of->record) >= 0) return; // it lies at its start
    fail(line, std::string(what) + " needs a pointer to another type.");
  }
  if (to->kind == Type::Kind::Simple && to->form == Form::Bool && (from->kind == Type::Kind::Pointer || from->isFunction())) return pushWhole(0), void(emit(Op::NotEqual, -1));
  if (isLetters(to) && from->kind == Type::Kind::Text) fail(line, std::string(what) + " needs a text of characters. Write .c_str() after the String.");
  if (to->kind == Type::Kind::Pointer && from->isWhole()) fail(line, std::string(what) + " needs " + shown(to) + ", but this is a number.");
  fail(line, std::string(what) + " needs " + shown(to) + ", but this is " + shown(from) + ".");
}

void Compiler::valueAs(const Expression &e, const Type *to, const char *what) {
  if ((to->kind == Type::Kind::Pointer || to->isFunction()) && isNull(e)) return pushWhole(0);
  if (to->isFunction() && e.kind == EKind::Lambda && !e.lambda->hasResult) {
    // Where it is stored says which number it gives, or that nobody wants one.
    Closure &c = closureOf(e);
    Signature &f = functions_.at(c.name)[0];
    const Type *result = to->shape->result.type;
    const bool isNothing = result->kind == Type::Kind::Void;
    if (f.result != result && (isNothing || (f.result->isNumber() && result->isNumber()))) {
      f.result = result;
      c.dropsResult = isNothing;
      if (!c.record) c.type = functionType(f);
    }
  }
  if (to->isFunction() && isFunctionName(e)) { // of several with this name the one that fits
    const Expression &name = e.kind == EKind::Unary ? *e.parts[0] : e;
    if (const auto it = functions_.find(name.text); it != functions_.end() && it->second.size() > 1)
      for (const Signature &f : it->second)
        if (!f.hasThis() && fits(*functionType(f)->shape, *to->shape)) return used_.insert(f.number), pushWhole(f.number);
  }
  if (e.kind == EKind::List && !to->isRecord()) {
    if (!e.text.empty()) fail(e.line, "Names inside of a list are only for a struct without a constructor.");
    if (e.parts.size() > 1) fail(e.line, std::string(what) + " needs one value and not a list.");
    return e.parts.empty() ? to->isNumber() && isReal(to->form) ? pushReal(0) : pushWhole(0) : valueAs(*e.parts[0], to, what);
  }
  convert(value(e), to, e.line, what);
}

void Compiler::test(const Expression &e) {
  testOf(value(e), e.line);
}

void Compiler::testOf(const Type *t, int line) {
  if (t->isRecord())
    if (const Signature *f = conversion(t->record, simple(Form::Bool), true)) t = load(own(*f, f->head->name, {}, line), line);
  if (t->isNumber() && isReal(t->form)) emit(Op::IsTrueD, 0);
  else if (!t->isNumber() && t->kind != Type::Kind::Pointer && !t->isFunction()) fail(line, "A condition is needed here, but this is " + shown(t) + ".");
}

Value Compiler::clearedValue(const Type *t) {
  t->isNumber() && isReal(t->form) ? pushReal(0) : pushWhole(0);
  return stacked(t);
}

Form Compiler::common(Form a, Form b) {
  if (a == Form::F64 || b == Form::F64) return Form::F64;
  if (a == Form::F32 || b == Form::F32) return Form::F32;
  const auto rank = [](Form f) { return f == Form::U64 ? 3 : f == Form::I64 ? 2 : f == Form::U32 ? 1 : 0; };
  const int most = std::max(rank(a), rank(b));
  return most == 3 ? Form::U64 : most == 2 ? Form::I64 : most == 1 ? Form::U32 : Form::I32;
}

const Type *Compiler::calculate(const std::string &s, Form f, int line) {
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

Value Compiler::binary(const Expression &e) {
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
    --c_.depth;
    pushWhole(both ? 0 : 1);
    jumpHere(end);
    return stacked(simple(Form::Bool));
  }
  const bool nullA = isNull(a) && a.kind == EKind::Name, nullB = isNull(b);
  if (e.text == "+" && a.kind == EKind::Text && b.kind != EKind::Whole && typeOnly([&] { return plainValue(b); })->isNumber()) fail(e.line, "A text and a number cannot be added. Write String(\"...\") + number");
  if (e.text == "==" || e.text == "!=") {
    const auto isArray = [&](const Expression &x) {
      const Symbol *s = x.kind == EKind::Name ? find(x.text) : nullptr;
      return s && s->type->kind == Type::Kind::Array && isLetters(pointerTo(s->type->of));
    };
    const auto isPointer = [&](const Expression &x) { return isLetters(typeOnly([&] { return value(x); })); };
    if ((a.kind == EKind::Text && !nullB && isPointer(b)) || (b.kind == EKind::Text && !nullA && isPointer(a)) || (isArray(a) && isArray(b)))
      fail(e.line, "This compares two addresses and not the texts. Use strcmp(a, b) == 0, or a String.");
  }
  if (nullA && (e.text == "==" || e.text == "!=")) return operate(e.text, value(b), a, true, e.line);
  const Value v = nullA ? (pushWhole(0), stacked(letters())) : expression(a);
  if (v.type->isRecord()) return overloaded(e.text, v, b, e.line);
  const Type *left = load(v, a.line);
  return operate(e.text, left, b, nullB, e.line);
}

Value Compiler::operate(const std::string &s, const Type *left, const Expression &b, bool nullB, int line) {
  if (left->kind == Type::Kind::Void) fail(line, "The left side of " + s + " gives no value.");
  if (left->kind == Type::Kind::Text) {
    asText(plainValue(b), b.line);
    return stacked(texts(s, line));
  }
  if (left->isRecord()) return overloaded(s, stacked(left), b, line);
  if (left->isFunction()) {
    if (s != "==" && s != "!=") fail(line, s + " is not possible with a function.");
    if (nullB) pushWhole(0);
    else valueAs(b, left, "The other side");
    return stacked(calculate(s, Form::I64, line));
  }
  if (left->kind == Type::Kind::Pointer) {
    const Type *right = nullB && (s == "==" || s == "!=") ? (pushWhole(0), left) : plainValue(b);
    if (right->kind == Type::Kind::Text) { // "abc" + text: the left one is below
      emit(Op::Swap, 0);
      asText(left, line);
      emit(Op::Swap, 0);
      return stacked(texts(s, line));
    }
    if (right->isWhole() && (s == "+" || s == "-")) {
      if (s == "-") emit(Op::Negate, 0);
      emit(Op::Element, -1, Form::None, static_cast<std::int32_t>(std::max(1U, left->of->size())));
      return stacked(left);
    }
    if (right->kind == Type::Kind::Pointer) {
      if (isLetters(left) && isLetters(right) && s == "+") fail(line, "Two texts in quotes cannot be added. Write String(\"...\") + \"...\"");
      if (s == "-") {
        emit(Op::Subtract, -1);
        pushWhole(std::max(1U, left->of->size()));
        emit(Op::Divide, -1);
        return stacked(whole());
      }
      if (s == "==" || s == "!=" || s == "<" || s == ">" || s == "<=" || s == ">=") return stacked(calculate(s, Form::I64, line));
    }
    fail(line, s + " is not possible with " + shown(left) + " and " + shown(right) + ".");
  }
  if (!left->isNumber()) fail(line, s + " is not possible with " + shown(left) + ".");
  // The form of the right side decides what the left one becomes, but it comes later.
  const std::size_t place = emit(Op::Fit, 0, Form::I64); // does nothing until it is known
  const std::size_t second = emit(Op::Fit, 0, Form::I64);
  const Type *right = value(b);
  if (right->isRecord()) { // number * object
    const Expression object = heldAs({right, Value::Where::Place}, line), number = heldAs(stacked(left), line);
    if (const auto v = freeOperator(s, {&number, &object}, line)) return *v;
    value(number);
    const Type *simpler = simplified(value(object));
    if (simpler->isRecord()) fail(line, right->record->name + " has no operator " + s + " for this.");
    const Expression other = heldAs(stacked(simpler), line);
    return operate(s, left, other, false, line);
  }
  if (right->kind == Type::Kind::Text) {
    if (left->form != Form::Char) fail(line, "A number and a String cannot be added like this. Write String(number) + ...");
    emit(Op::Swap, 0);
    asText(left, line);
    emit(Op::Swap, 0);
    return stacked(texts(s, line));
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
  return stacked(calculate(s, f, line));
}

std::optional<Value> Compiler::freeOperator(const std::string &s, const Arguments &given, int line) {
  const std::string name = "operator" + s;
  if (const auto it = functions_.find(name); it != functions_.end()) {
    std::vector<const Signature *> possible;
    const std::vector<const Type *> types = typesOf(given);
    for (const Signature &f : it->second) {
      if (f.types.size() != given.size()) continue;
      bool fitsAll = true;
      for (std::size_t i = 0; i < given.size() && fitsAll; ++i) fitsAll = !types[i] || misfit(types[i], f.types[i], f.head->parameters[i]).has_value();
      if (fitsAll) possible.push_back(&f);
    }
    if (const Signature *f = best(possible, given, line, false)) return own(*f, name, given, line);
  }
  if (const auto *patterns = source_.patterns(name); patterns && std::any_of(patterns->begin(), patterns->end(), [&](const Source::Pattern &p) { return p.parameters.size() == given.size(); }))
    if (const Signature *f = templated(name, {}, given, line)) return own(*f, name, given, line);
  return std::nullopt;
}

std::optional<Value> Compiler::unaryOperator(const std::string &s, const Value &v, const Expression *second, int line) {
  const std::string name = "operator" + s;
  Arguments given;
  if (second) given.push_back(second);
  if (const auto *all = methods(v.type->record, name)) {
    std::vector<const Signature *> possible;
    for (const Signature &f : *all)
      if (f.types.size() == given.size()) possible.push_back(&f);
    if (const Signature *f = best(possible, given, line, v.isConst)) {
      if (v.where != Value::Where::Place && v.where != Value::Where::Stack) pushAddress(v, line);
      return own(*f, name, given, line, v.where == Value::Where::Local || v.where == Value::Where::Static);
    }
  }
  if (!functions_.contains(name) && !source_.patterns(name)) return std::nullopt;
  const Expression object = heldAs(v, line);
  given.insert(given.begin(), &object);
  auto result = freeOperator(s, given, line);
  if (!result && (v.where == Value::Where::Place || v.where == Value::Where::Stack)) value(object); // as it was
  return result;
}

Value Compiler::overloaded(const std::string &s, const Value &left, const Expression &b, int line) {
  const Record &r = *left.type->record;
  const std::string name = "operator" + s;
  const Value held = hold(left, line);
  const Expression object = heldAs(held, line);
  std::vector<const Signature *> possible;
  if (const auto *all = methods(&r, name)) {
    for (const Signature &f : *all)
      if (f.types.size() == 1) possible.push_back(&f);
    if (functions_.contains(name) && !possible.empty()) { // is one of those outside better?
      const auto type = typesOf({&b})[0];
      std::erase_if(possible, [&](const Signature *f) { return type && !misfit(type, f->types[0], f->head->parameters[0]); });
    }
  }
  if (const Signature *f = best(possible, {&b}, line, held.isConst)) {
    pushAddress(held, line);
    return own(*f, name, {&b}, line, held.where != Value::Where::Member);
  }
  if (const auto v = freeOperator(s, {&object, &b}, line)) return *v;
  if (s == "!=" && (methods(&r, "operator==") || functions_.contains("operator=="))) {
    const Value same = overloaded("==", held, b, line);
    convert(load(same, line), simple(Form::Bool), line);
    emit(Op::Not, 0);
    return stacked(simple(Form::Bool));
  }
  pushAddress(held, line);
  if (const Type *t = simplified(left.type); !t->isRecord()) return operate(s, t, b, isNull(b), line);
  fail(line, r.name + " has no operator " + s + ".");
}

const Signature *Compiler::conversion(const Record *r, const Type *to, bool isWritten) const {
  const Signature *closest = nullptr;
  int count = 0;
  for (; r; r = r->parent()) {
    const std::string start = r->name + "::operator ";
    for (auto it = functions_.lower_bound(start); it != functions_.end() && it->first.starts_with(start); ++it)
      for (const Signature &f : it->second) {
        if (!f.types.empty() || (f.head->isExplicit && !isWritten)) continue;
        if (f.result == to) return &f;
        const bool possible = (to->isNumber() && f.result->isNumber()) || (to->kind == Type::Kind::Text && isLetters(f.result)) || (to->isNumber() && to->form == Form::Bool && f.result->kind == Type::Kind::Pointer);
        if (possible) closest = &f, ++count;
      }
  }
  return count == 1 ? closest : nullptr;
}

const Type *Compiler::simplified(const Type *t) {
  if (!t->isRecord()) return t;
  // The only one that it has, or the only one that gives a number.
  const Signature *any = nullptr, *number = nullptr;
  int all = 0, numbers = 0;
  for (const Record *r = t->record; r; r = r->parent()) {
    const std::string start = r->name + "::operator ";
    for (auto it = functions_.lower_bound(start); it != functions_.end() && it->first.starts_with(start); ++it)
      for (const Signature &f : it->second) {
        if (!f.types.empty() || f.head->isExplicit) continue;
        any = &f, ++all;
        if (f.result->isNumber()) number = &f, ++numbers;
      }
  }
  const Signature *only = all == 1 ? any : numbers == 1 ? number : nullptr;
  return only ? load(own(*only, only->head->name, {}, c_.line), c_.line) : t;
}

const Type *Compiler::texts(const std::string &s, int line) {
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

void Compiler::asText(const Type *from, int line, const Expression *second) {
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

} // namespace mcu::translation
