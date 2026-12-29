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

Value Compiler::expression(const Expression &e, bool wanted) {
  const int before = std::exchange(line_, e.line);
  const Value v = compile(e, wanted);
  line_ = before;
  return v;
}

Value Compiler::compile(const Expression &e, bool wanted) {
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

Value Compiler::name(const Expression &e) {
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

void Compiler::checkPrivate(const Symbol &s, const Expression &e) const {
  if (s.isPrivate && s.owner != owner_) fail(e.line, e.text.substr(e.text.rfind(':') + 1) + " is private: only the functions of " + s.owner->name + " can use it.");
}

Value Compiler::unary(const Expression &e) {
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

void Compiler::checkChange(const Value &v, const Expression &e) {
  const Symbol *symbol = e.kind == EKind::Name ? find(e.text) : nullptr;
  if (symbol && symbol->constant) fail(e.line, e.text + " is const and cannot be changed.");
  if (v.where == Value::Where::Stack) fail(e.line, e.kind == EKind::Name ? e.text + " is a fixed number and cannot be changed." : "Only a variable can be changed. This is a value.");
  if (v.isConst) fail(e.line, (e.kind == EKind::Name ? e.text : std::string("This")) + " is const and cannot be changed.");
}

Value Compiler::step(const Expression &e, bool wanted) {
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

Value Compiler::assign(const Expression &e, bool wanted) {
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

const Type *Compiler::choice(const Expression &e) {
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

Value Compiler::object(const Expression &e) {
  Value v = expression(*e.parts[0]);
  if (e.arrow || (v.type->kind == Type::Kind::Pointer && v.type->of->isRecord())) {
    if (!e.arrow) fail(e.line, "This is a pointer: write -> and not a point.");
    const Type *t = load(v, e.line);
    if (t->kind != Type::Kind::Pointer || !t->of->isRecord()) fail(e.line, "-> needs a pointer to a struct.");
    v = {t->of, Value::Where::Place};
  }
  return v;
}

Value Compiler::member(const Expression &e) {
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

Value Compiler::index(const Expression &e) {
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

Value Compiler::cast(const Expression &e) {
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

} // namespace mcu::translation
