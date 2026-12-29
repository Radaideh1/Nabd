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
  const int before = std::exchange(c_.line, e.line);
  const Value v = compile(e, wanted);
  c_.line = before;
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
  case EKind::Binary: return binary(e);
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
  case EKind::Lambda: return lambda(e);
  case EKind::New:
  case EKind::NewAt: return creation(e);
  case EKind::Delete:
    if (const Type *t = value(*e.parts[0]); t->kind != Type::Kind::Pointer) fail(e.line, "delete needs a pointer that came from new.");
    library(Lib::Delete, 1, false);
    return stacked(nothing());
  case EKind::Held: return held_[static_cast<std::size_t>(e.whole)];
  case EKind::Comma: ignore(*e.parts[0]); return expression(*e.parts[1], wanted);
  }
  fail(e.line, "This cannot be understood.");
}

Value Compiler::name(const Expression &e) {
  if (const Symbol *s = find(e.text)) {
    checkPrivate(*s, e);
    return variable(*s, e.text, e.line);
  }
  if (e.text == "this") {
    if (!c_.hasThis) fail(e.line, "this is only possible in a function of a class.");
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(c_.thisAt));
    return stacked(pointerTo(recordType(c_.owner)));
  }
  if (c_.owner)
    if (const auto *all = methods(c_.owner, e.text)) {
      if (all->size() > 1 || (*all)[0].hasThis()) fail(e.line, "The function " + e.text + " needs brackets: " + e.text + "()");
      used_.insert((*all)[0].number);
      return pushWhole((*all)[0].number), stacked(functionType((*all)[0]));
    }
  if (const auto it = functions_.find(e.text); it != functions_.end()) {
    if (it->second.size() > 1) fail(e.line, "There are several functions " + e.text + "(). Give the variable the type of the one that you mean.");
    const Signature &f = it->second[0];
    if (f.hasThis()) fail(e.line, "A pointer to a function of an object is not possible in the simulator. Use a function without a name: [&]() { object." + shortName(e.text) + "(); }");
    used_.insert(f.number);
    return pushWhole(f.number), stacked(functionType(f));
  }
  if (source_.patterns(e.text)) {
    if (e.arguments.empty()) fail(e.line, "The template " + e.text + " needs its types: " + e.text + "<...>");
    const Signature &f = *templated(e.text, e.arguments, {}, e.line);
    used_.insert(f.number);
    return pushWhole(f.number), stacked(functionType(f));
  }
  if (findFunction(e.text)) fail(e.line, "The function " + e.text + " needs brackets: " + e.text + "()");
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

Value Compiler::variable(const Symbol &s, const std::string &name, int line) {
  if (s.constant) return pushWhole(*s.constant), stacked(s.type);
  if (s.isField) {
    if (!c_.hasThis) fail(line, name + " belongs to an object, which a static function does not have.");
    Value v = inObject(s.type, s.address);
    v.isConst = s.isConst;
    return v;
  }
  if (s.isCaptured) {
    Value v{s.type, Value::Where::Member, s.address, s.isConst, c_.closureAt};
    if (!s.isReference) return v;
    v.type = simple(Form::Address);
    load(v, line);
    return {s.type, Value::Where::Place, 0, s.isConst};
  }
  Value v{s.type, s.isStatic ? Value::Where::Static : Value::Where::Local, s.address, s.isConst};
  if (s.isReference) {
    emit(s.isStatic ? Op::LoadStatic : Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(s.address));
    v.where = Value::Where::Place;
  }
  return v;
}

Closure &Compiler::closureOf(const Expression &e) {
  const Lambda &source = *e.lambda;
  const auto [it, isNew] = closures_.try_emplace(&source);
  Closure &c = it->second;
  if (!isNew) return c;
  c.source = &source;
  c.owner = c_.owner;
  c.name = "function without a name " + std::to_string(closures_.size());
  if (!source.captures.empty() || source.hasThis || ((source.all || source.allByReference) && !c_.scopes.empty())) {
    Record &r = records_[c.name];
    r.name = c.name;
    c.record = &r;
    c.type = recordType(&r);
    c.name += "::operator()";
    const auto field = [&](const std::string &name, const Type *type, const Type *inside) {
      const std::uint32_t a = inside->alignment(), at = (r.size + a - 1) / a * a;
      r.size = checkedSize(std::uint64_t{at} + inside->size(), e.line);
      r.alignment = std::max(r.alignment, a);
      r.fields.push_back({name, type, at, nullptr});
      return at;
    };
    if (source.hasThis && !c_.hasThis) fail(e.line, "this is only possible in a function of a class.");
    if (c_.hasThis && (source.hasThis || source.all || source.allByReference)) c.thisAt = field("this", pointerTo(recordType(c_.owner)), simple(Form::Address));
    for (const Lambda::Capture &capture : source.captures) {
      const Symbol *s = findLocal(c_, capture.name);
      if (!s && find(capture.name)) fail(capture.line, capture.name + " is not a variable of this function, so it can be used without writing it between the [ ].");
      if (!s) unknown(capture.name, capture.line);
      Symbol own = *s;
      if (!s->constant && !(s->isStatic && !s->isReference)) {
        own.isCaptured = true, own.isStatic = false;
        own.isReference = capture.isReference;
        if (!own.isReference && !source.isMutable) own.isConst = true;
        own.address = field(capture.name, s->type, own.isReference ? simple(Form::Address) : s->type);
      }
      if (!c.names.emplace(capture.name, own).second) fail(capture.line, "The name " + capture.name + " is used twice here.");
    }
  }
  Signature f{e.line, source.hasResult ? resolve(source.function.result, e.line) : nothing(), {}, &source.function, ++numbers_, &source.function, c.record};
  f.isReference = source.function.result.isReference, f.isConstResult = source.function.result.isConst;
  f.closure = &c;
  for (const Variable &p : source.function.parameters) {
    if (p.type.name == "auto") fail(p.line, "auto is not supported here in the simulator yet. Write the type of " + p.name + ".");
    const Type *type = resolve(p.type, p.line);
    f.types.push_back(type->kind == Type::Kind::Array && !p.type.isReference ? pointerTo(type->of) : type);
    if (type->kind == Type::Kind::Void) fail(p.line, "A parameter cannot be void.");
  }
  // Once only to see what it uses and what it gives. It is translated for real later.
  Context outside = std::move(c_);
  const std::size_t code = here(), constants = program_->constants.size(), kinds = program_->kinds.size();
  c.around = &outside;
  begin(f.number);
  const auto restore = [&] {
    for (auto &[content, uses] : texts_)
      while (!uses.empty() && uses.back() >= code) uses.pop_back();
    program_->code.resize(code), program_->lines.resize(code), program_->constants.resize(constants), program_->kinds.resize(kinds);
  };
  resultOfLambda_ = f.result;
  function(f);
  f.result = resultOfLambda_;
  restore();
  c_ = std::move(outside);
  c.around = nullptr;
  used_.insert(f.number);
  if (c.record) {
    c.record->size = std::max(1U, (c.record->size + c.record->alignment - 1) / c.record->alignment * c.record->alignment);
    c.record->isComplete = true;
  } else {
    c.type = functionType(f);
  }
  functions_[c.name].push_back(std::move(f));
  return c;
}

Value Compiler::lambda(const Expression &e) {
  const Closure &c = closureOf(e);
  if (!c.record) return pushWhole(functions_.at(c.name)[0].number), stacked(c.type);
  const Value made{c.type, Value::Where::Local, reserve(c.type), false, 0, true};
  for (const Record::Field &f : c.record->fields) {
    const Value to = part(made, f.type, f.offset);
    if (f.name == "this") {
      loadSlot(c_.thisAt);
      store(to, false);
      continue;
    }
    const Value from = variable(*findLocal(c_, f.name), f.name, e.line);
    if (c.names.at(f.name).isReference) {
      pushAddress(from, e.line);
      store({simple(Form::Address), to.where, to.address}, false);
    } else if (f.type->memoryForm() != Form::None) {
      load(from, e.line);
      store(to, false);
    } else {
      pushAddress(from, e.line);
      pushAddress(to, e.line);
      emit(Op::Swap, 0);
      copy(f.type, false);
    }
  }
  return made;
}

Value Compiler::creation(const Expression &e) {
  const Type *type = resolve(e.type, e.line);
  const std::uint32_t slot = reserve(simple(Form::Address));
  const std::size_t first = e.kind == EKind::NewAt ? 1 : 0;
  if (type->kind == Type::Kind::Void) fail(e.line, "new cannot make something of the type void.");
  checkMade(type, e.line);
  if (first == 1) {
    if (const Type *t = value(*e.parts[0]); t->kind != Type::Kind::Pointer) fail(e.line, "new (place) needs a pointer.");
    storeSlot(slot);
    if (e.arrow) fail(e.line, "new (place) makes only one object in the simulator.");
    if (type->memoryForm() == Form::None) clear({type, Value::Where::Member, 0, false, slot});
  } else if (e.arrow) {
    valueAs(*e.parts[0], whole(), "The number of elements");
    const std::uint32_t count = reserve(whole());
    emit(Op::Duplicate, 1);
    emit(Op::StoreLocal, -1, Form::I32, static_cast<std::int32_t>(count));
    pushWhole(type->size());
    library(Lib::New, 2, true);
    storeSlot(slot);
    if (mustStart(type)) {
      const std::uint32_t at = reserve(simple(Form::Address)), end = reserve(simple(Form::Address));
      loadSlot(slot);
      storeSlot(at);
      loadSlot(slot);
      emit(Op::LoadLocal, 1, Form::I32, static_cast<std::int32_t>(count));
      emit(Op::Element, -1, Form::None, static_cast<std::int32_t>(type->size()));
      storeSlot(end);
      each(at, end, type->size(), [&] { init({type, Value::Where::Member, 0, false, at}, e.line); });
    }
    loadSlot(slot);
    return stacked(pointerTo(type));
  } else {
    pushWhole(1), pushWhole(type->size());
    library(Lib::New, 2, true);
    storeSlot(slot);
  }
  const Value place{type, Value::Where::Member, 0, false, slot};
  Arguments given;
  for (std::size_t i = first; i < e.parts.size(); ++i) given.push_back(e.parts[i].get());
  if (given.empty()) {
    if (first == 1 && type->memoryForm() != Form::None) clear(place);
    init(place, e.line);
  } else if (given.size() == 1) {
    fill(place, *given[0]);
  } else if (type->isRecord() && type->record->hasConstructor) {
    construct(place, given, e.line);
  } else {
    fail(e.line, "These are too many values for " + shown(type) + ".");
  }
  loadSlot(slot);
  return stacked(pointerTo(type));
}

void Compiler::checkPrivate(const Symbol &s, const Expression &e) const {
  if (s.owner && !s.isCaptured) checkAccess(s.isPrivate, s.isProtected, s.owner, shortName(e.text), e.line);
}

Value Compiler::unary(const Expression &e) {
  const Expression &part = *e.parts[0];
  if (e.text == "&") {
    if (isFunctionName(part)) return expression(part);
    const Value v = isSerial(part) ? serialObject() : place(part);
    if (v.type->kind == Type::Kind::Array) return pushAddress(v, e.line), stacked(pointerTo(v.type->of));
    pushAddress(v, e.line);
    return stacked(pointerTo(v.type));
  }
  if (e.text == "*") {
    const Value v = expression(part);
    if (v.type->isRecord())
      if (const auto result = unaryOperator("*", v, nullptr, e.line)) return *result;
    const Type *t = load(v, e.line);
    if (t->isFunction()) return stacked(t); // the same
    if (t->kind != Type::Kind::Pointer || t->of->kind == Type::Kind::Void) fail(e.line, "* needs a pointer, but this is " + shown(t) + ".");
    return {t->of, Value::Where::Place};
  }
  if (e.text == "!") {
    if (const Value v = expression(part); v.type->isRecord()) {
      if (const auto result = unaryOperator("!", v, nullptr, e.line)) return *result;
      testOf(load(v, e.line), e.line);
    } else {
      testOf(load(v, e.line), e.line);
    }
    emit(Op::Not, 0);
    return stacked(simple(Form::Bool));
  }
  const Value v = expression(part);
  if (v.type->isRecord())
    if (const auto result = unaryOperator(e.text, v, nullptr, e.line)) return *result;
  const Type *t = simplified(load(v, e.line));
  if (t->isRecord()) fail(e.line, t->record->name + " has no operator " + e.text + ".");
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
  if (symbol && symbol->isCaptured && !symbol->isReference && v.isConst) fail(e.line, e.text + " is a copy that belongs to this function, and it cannot be changed. Write [&" + e.text + "] to use the variable itself.");
  if (symbol && symbol->constant) fail(e.line, e.text + " is const and cannot be changed.");
  if (v.where == Value::Where::Stack) fail(e.line, e.kind == EKind::Name ? e.text + " is a fixed number and cannot be changed." : "Only a variable can be changed. This is a value.");
  if (v.isConst) fail(e.line, (e.kind == EKind::Name ? e.text : std::string("This")) + " is const and cannot be changed.");
}

Value Compiler::step(const Expression &e, bool wanted) {
  const Value v = expression(*e.parts[0]);
  if (v.type->isRecord()) {
    Expression zero{EKind::Whole, e.line}; // X operator++(int) is the one after it
    if (const auto result = unaryOperator(e.text, v, e.kind == EKind::After ? &zero : nullptr, e.line)) return *result;
    fail(e.line, v.type->record->name + " has no operator " + e.text + (e.kind == EKind::After ? " that can stand after it." : "."));
  }
  checkChange(v, *e.parts[0]);
  const bool pointer = v.type->kind == Type::Kind::Pointer;
  if ((!pointer && !v.type->isNumber()) || v.where == Value::Where::Letter) fail(e.line, e.text + " needs a variable with a number.");
  const bool isPlace = v.where == Value::Where::Place, old = e.kind == EKind::After && wanted;
  if (isPlace) emit(Op::Duplicate, 1);
  load(v, e.line);
  std::uint32_t kept = 0;
  const std::uint32_t frame = c_.frame;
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
  c_.frame = frame;
  return stacked(wanted ? v.type : nothing());
}

Value Compiler::assign(const Expression &e, bool wanted) {
  const Expression &target = *e.parts[0], &source = *e.parts[1];
  const Value to = place(target);
  checkChange(to, target);
  if (to.type->kind == Type::Kind::Array) fail(e.line, "A whole array cannot be stored at once. Store its elements one by one" + std::string(isLetters(pointerTo(to.type->of)) ? ", or use strcpy()." : "."));
  if (to.type->isRecord()) {
    if (!e.text.empty()) return overloaded(e.text + "=", to, source, e.line);
    const Value place = hold(to, e.line);
    const Record &r = *to.type->record;
    const auto itself = [&]() -> Value { return wanted ? place : stacked(nothing()); };
    // operator= for something else than one of the same class
    if (const auto it = functions_.find(r.name + "::operator="); it != functions_.end() && source.kind != EKind::List) {
      const Type *from = typesOf({&source})[0];
      std::vector<const Signature *> possible;
      for (const Signature &f : it->second)
        if (f.types.size() == 1 && f.types[0] != to.type && (!from || (from != to.type && misfit(from, f.types[0], f.head->parameters[0])))) possible.push_back(&f);
      if (const Signature *f = best(possible, {&source}, e.line, false)) {
        pushAddress(place, e.line);
        return own(*f, "operator=", {&source}, e.line);
      }
    }
    Value from;
    if (source.kind == EKind::List) {
      from = {to.type, Value::Where::Local, reserve(to.type), false, 0, true};
      clear(from);
      fill(from, source);
    } else {
      from = expression(source);
      if (!from.type->isRecord() || from.type->record->stepsTo(&r) < 0) {
        const Value other = hold(from, e.line);
        from = {to.type, Value::Where::Local, reserve(to.type), false, 0, true};
        clear(from);
        fillFrom(from, other, e.line);
      }
    }
    if (from.where == Value::Where::Place || from.where == Value::Where::Stack) {
      pushAddress(place, e.line);
      emit(Op::Swap, 0);
    } else {
      pushAddress(place, e.line);
      pushAddress(from, e.line);
    }
    copy(to.type, true);
    return itself();
  }
  if (e.text.empty()) {
    valueAs(source, to.type, "The variable");
  } else {
    if (to.where == Value::Where::Letter) fail(e.line, "Only a plain = is possible for a character of a String.");
    if (to.where == Value::Where::Place) emit(Op::Duplicate, 1);
    const Type *left = load(to, e.line);
    convert(load(operate(e.text, left, source, false, e.line), e.line), to.type, e.line, "The variable");
  }
  store(to, wanted);
  return stacked(wanted ? to.type : nothing());
}

Value Compiler::place(const Expression &e) {
  if (e.kind != EKind::Choice) return expression(e);
  const auto look = [&](const Expression &side) {
    Value v;
    const Guess guess(*this, side.line);
    typeOnly([&] { return (v = expression(side)).type; });
    return v;
  };
  const Value a = look(*e.parts[1]), b = look(*e.parts[2]);
  const auto isPlace = [](const Value &v) { return v.where != Value::Where::Stack && v.where != Value::Where::Letter; };
  if (a.type != b.type || !isPlace(a) || !isPlace(b)) return expression(e);
  test(*e.parts[0]);
  const std::size_t no = emit(Op::JumpIfZero, -1);
  pushAddress(expression(*e.parts[1]), e.line);
  const std::size_t end = emit(Op::Jump, -1);
  jumpHere(no);
  pushAddress(expression(*e.parts[2]), e.line);
  jumpHere(end);
  return {a.type, Value::Where::Place, 0, a.isConst || b.isConst};
}

const Type *Compiler::choice(const Expression &e) {
  test(*e.parts[0]);
  // Which type both sides become is known only after the second one.
  const Guess guess(*this, e.line);
  const Type *a = typeOnly([&] { return value(*e.parts[1]); }), *b = typeOnly([&] { return value(*e.parts[2]); });
  if (a != b && a->isRecord() != b->isRecord()) (a->isRecord() ? a : b) = typeOnly([&] { return plainValue(*e.parts[a->isRecord() ? 1 : 2]); });
  if (isNull(*e.parts[1]) && (b->kind == Type::Kind::Pointer || b->isFunction())) a = b;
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
    if (v.type->isRecord())
      if (const auto result = unaryOperator("->", v, nullptr, e.line)) v = *result;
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
  const Record *holder = &r;
  while (holder && !holder->members.contains(e.text)) holder = holder->parent();
  if (holder) {
    const auto f = holder->members.find(e.text);
    checkPrivate(f->second, e);
    if (v.where == Value::Where::Place || v.where == Value::Where::Stack) {
      v.where = Value::Where::Place;
      if (f->second.address) emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(f->second.address));
    } else {
      v.address += f->second.address;
    }
    v.isNew = false;
    v.type = f->second.type;
    v.isConst = v.isConst || f->second.isConst;
    return v;
  }
  if (const Symbol *s = findStatic(r.name + "::" + e.text)) {
    checkPrivate(*s, e);
    if (v.where == Value::Where::Place || v.where == Value::Where::Stack) emit(Op::Drop, -1);
    return variable(*s, e.text, e.line);
  }
  if (methods(&r, e.text)) fail(e.line, "The function " + e.text + " needs brackets: " + e.text + "()");
  std::string best;
  std::size_t least = 3;
  for (const Record *all = &r; all; all = all->parent())
    for (const auto &[name, field] : all->members)
      if (const std::size_t d = apart(e.text, name); d < least) least = d, best = name;
  fail(e.line, "The struct " + r.name + " has no field " + e.text + "." + (best.empty() ? "" : " Do you mean " + best + "?"));
}

Value Compiler::index(const Expression &e) {
  const Value v = expression(*e.parts[0]);
  if (v.type->isRecord()) {
    if (const auto result = unaryOperator("[]", v, e.parts[1].get(), e.line)) return *result;
    fail(e.line, v.type->record->name + " has no operator [].");
  }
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
  const Type *number = plainValue(*e.parts[1]);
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
    asText(plainValue(*e.parts[0]), e.line, e.parts.size() == 2 ? e.parts[1].get() : nullptr);
    return stacked(text());
  }
  if (to->isRecord()) {
    checkMade(to, e.line);
    const Value made{to, Value::Where::Local, reserve(to), false, 0, true};
    clear(made);
    fill(made, e);
    return made;
  }
  if (e.parts.empty()) return clearedValue(to);
  if (e.parts.size() != 1) fail(e.line, "This conversion needs one value.");
  if (e.type.isReference) { // static_cast<Box &>(shape)
    Value v = expression(*e.parts[0]);
    if (v.type != to && !(v.type->isRecord() && to->isRecord())) fail(e.line, "This conversion to a reference is not possible.");
    return v.type = to, v;
  }
  if (e.parts[0]->kind == EKind::List || isFunctionName(*e.parts[0])) return valueAs(*e.parts[0], to, "This conversion"), stacked(to);
  const Type *from = value(*e.parts[0]);
  if (from->isRecord())
    if (const Signature *f = conversion(from->record, to, true)) from = load(own(*f, f->head->name, {}, e.line), e.line);
  if (from->isRecord() && to->kind != Type::Kind::Void) return convert(from, to, e.line, "This conversion"), stacked(to);
  if (to->kind == Type::Kind::Void) {
    if (from->kind != Type::Kind::Void) emit(Op::Drop, -1);
    return stacked(to);
  }
  if (from->isNumber() && to->isNumber()) convertNumber(from->form, to->form);
  else if (!(from->kind == Type::Kind::Pointer && (to->kind == Type::Kind::Pointer || (to->isWhole() && sizeOf(to->form) >= 4))) && !(to->kind == Type::Kind::Pointer && from->isWhole())) convert(from, to, e.line, "This conversion");
  return stacked(to);
}

} // namespace mcu::translation
