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

void Compiler::ignore(const Expression &e) {
  if (isFunctionName(e) && e.kind == EKind::Name) fail(e.line, "The function " + e.text + " needs brackets: " + e.text + "()");
  const Value v = expression(e, false);
  if (v.where == Value::Where::Letter) emit(Op::Drop, -1);
  if (v.where == Value::Where::Place || v.where == Value::Where::Letter || (v.where == Value::Where::Stack && v.type->kind != Type::Kind::Void)) emit(Op::Drop, -1);
}

void Compiler::checkMade(const Type *type, int line, bool isNow) const {
  while (type->kind == Type::Kind::Array) type = type->of;
  if (!type->isRecord()) return;
  if (isNow && !type->record->isComplete && !type->record->source && tree_.announced.contains(type->record->name)) fail(line, "The class " + type->record->name + " is only announced here. It must be written before one can be made.");
  type->record->isMade = true;
  for (const Record::Virtual &v : type->record->virtuals)
    if (v.isAbstract) fail(line, "A " + type->record->name + " cannot be made: its function " + v.name + " is = 0. Make a class from it that has this function.");
}

const Signature *Compiler::copierOf(const Record &r, bool intoOld) const {
  const auto it = functions_.find(r.name + "::" + (intoOld ? "operator=" : r.name));
  if (it == functions_.end()) return nullptr;
  for (const Signature &f : it->second)
    if (!f.types.empty() && least(f) <= 1 && f.types[0]->isRecord() && f.types[0]->record == &r) return &f;
  return nullptr;
}

bool Compiler::isCopied(const Type *type, bool intoOld) const {
  while (type->kind == Type::Kind::Array) type = type->of;
  if (!type->isRecord()) return false;
  const Record &r = *type->record;
  return r.id != 0 || copierOf(r, intoOld) || (r.base && isCopied(r.base, intoOld)) || std::any_of(r.fields.begin(), r.fields.end(), [&](const Record::Field &f) { return f.type->isRecord() || f.type->kind == Type::Kind::Array ? isCopied(f.type, intoOld) : false; });
}

void Compiler::copy(const Type *type, bool intoOld) {
  if (!isCopied(type, intoOld)) return void(emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(type->size())));
  if (type->kind == Type::Kind::Array) {
    const std::uint32_t from = reserve(simple(Form::Address)), at = reserve(simple(Form::Address)), end = reserve(simple(Form::Address)), size = type->of->size();
    storeSlot(from);
    emit(Op::Duplicate, 1);
    storeSlot(at);
    emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(type->size()));
    storeSlot(end);
    return each(at, end, size, [&] {
      loadSlot(at), loadSlot(from);
      copy(type->of, intoOld);
      loadSlot(from);
      emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(size));
      storeSlot(from);
    });
  }
  const Record &r = *type->record;
  if (const Signature *f = copierOf(r, intoOld)) {
    used_.insert(f->number);
    for (std::size_t i = 1; i < f->types.size(); ++i) argument({f->types[i], f->head->parameters[i].type.isReference, f->head->parameters[i].type.isConst}, *f->head->parameters[i].start, r.name);
    const bool result = f->result->kind != Type::Kind::Void;
    emit(Op::Call, (result ? 0 : -1) - static_cast<int>(f->types.size()), Form::None, static_cast<std::int32_t>(f->number));
    if (result) emit(Op::Drop, -1);
    return;
  }
  std::uint32_t &number = r.copiers[intoOld ? 1 : 0];
  if (number == 0) {
    number = ++numbers_;
    copiersToMake_.emplace_back(&r, intoOld);
  }
  emit(Op::Call, -2, Form::None, static_cast<std::int32_t>(number));
}

void Compiler::copier(const Record &r, bool intoOld) {
  const std::uint32_t number = r.copiers[intoOld ? 1 : 0];
  begin(number);
  c_.result = nothing();
  c_.owner = &r;
  const std::uint32_t to = reserve(simple(Form::Address)), from = reserve(simple(Form::Address));
  const auto field = [&](const Type *type, std::uint32_t offset) {
    for (const std::uint32_t slot : {to, from}) {
      loadSlot(slot);
      if (offset > 0) emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(offset));
    }
    copy(type, intoOld);
  };
  if (r.base) field(r.base, 0);
  if (r.id != 0 && !intoOld) {
    pushWhole(r.id);
    store({simple(Form::U32), Value::Where::Member, r.idAt, false, to}, false);
  }
  for (const Record::Field &f : r.fields) {
    const std::uint32_t frame = c_.frame;
    field(f.type->memoryForm() == Form::None ? f.type : make({Type::Kind::Array, Form::None, simple(Form::U8), f.type->size()}), f.offset);
    c_.frame = frame;
  }
  emit(Op::Return, 0);
  finish();
  program_->procedures[number].parameters = {{to, Form::Address, 4}, {from, Form::Address, 4}};
  program_->procedures[number].name = r.name;
}

void Compiler::copyOfStack(const Type *type) {
  const std::uint32_t at = reserve(type);
  emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
  emit(Op::Swap, 0);
  copy(type, false);
  emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
}

bool Compiler::mustStart(const Type *t) {
  while (t->kind == Type::Kind::Array) t = t->of;
  return t->isRecord() && t->record->mustStart;
}

void Compiler::init(const Value &v, int line) {
  if (!mustStart(v.type)) return;
  if (v.type->kind == Type::Kind::Array) {
    for (std::uint32_t i = 0; i < v.type->count; ++i) init(part(v, v.type->of, i * v.type->of->size()), line);
    return;
  }
  if (v.type->record->hasConstructor) return construct(v, {}, line);
  pushAddress(v, line);
  emit(Op::Call, -1, Form::None, static_cast<std::int32_t>(v.type->record->starter));
}

void Compiler::construct(const Value &v, const Arguments &given, int line) {
  const std::string &name = v.type->record->name;
  const std::vector<Signature> &all = functions_.at(name + "::" + name);
  const bool anyFits = std::any_of(all.begin(), all.end(), [&](const Signature &f) { return given.size() >= least(f) && given.size() <= f.types.size(); });
  if (!anyFits && given.empty()) fail(line, "A " + shortName(name) + " needs values: write them in ( ) after the name of the variable.");
  const Signature &f = chosen(name, all, given, line);
  pushAddress(v, line);
  own(f, name, given, line);
}

void Compiler::fill(const Value &to, const Expression &from) {
  if (from.line > 0 || c_.line == 0) c_.line = from.line;
  if (to.type->kind == Type::Kind::Array) {
    const Type *of = to.type->of;
    if (from.kind == EKind::Text && isLetters(pointerTo(of))) {
      if (from.text.size() + 1 > to.type->count) fail(from.line, "The text needs " + std::to_string(from.text.size() + 1) + " places with the 0 at its end, but the array has " + std::to_string(to.type->count) + ".");
      pushAddress(to, from.line);
      pushText(from.text);
      library(Lib::TextCopy, 2, true);
      emit(Op::Drop, -1);
      return;
    }
    if (from.kind != EKind::List) fail(from.line, "An array needs its first values in { }.");
    if (!from.text.empty()) fail(from.line, "Names inside of a list are only for a struct without a constructor.");
    if (from.parts.size() > to.type->count) fail(from.line, "These are " + std::to_string(from.parts.size()) + " values, but the array has only " + std::to_string(to.type->count) + " places.");
    const auto element = [&](std::size_t i) { return part(to, of, static_cast<std::uint32_t>(i) * of->size()); };
    for (std::size_t i = 0; i < from.parts.size(); ++i) fill(element(i), *from.parts[i]);
    if (mustStart(of))
      for (std::size_t i = from.parts.size(); i < to.type->count; ++i) init(element(i), from.line);
    return;
  }
  if (to.type->isRecord() && from.kind == EKind::Cast && resolve(from.type, from.line) == to.type) { // X x = X(1, 2) or X x(1, 2)
    if (from.parts.size() == 1 && from.parts[0]->kind == EKind::List) return fill(to, *from.parts[0]);
    Arguments given;
    for (const ExpressionPtr &part : from.parts) given.push_back(part.get());
    if (given.size() == 1) return fill(to, *given[0]);
    if (to.type->record->hasConstructor) return construct(to, given, from.line);
    if (!given.empty()) fail(from.line, "The struct " + to.type->record->name + " has no constructor. Write its values in { }.");
    return init(to, from.line);
  }
  if (from.kind == EKind::List) return fillList(to, from);
  if (to.type->isRecord()) {
    const Value v = to.type->record->hasConstructor || !isSerial(from) ? expression(from) : serialObject();
    const bool isBelow = v.type->isRecord() && v.type->record->stepsTo(to.type->record) >= 0;
    if (!isBelow) return fillFrom(to, hold(v, from.line), from.line);
    if (v.where == Value::Where::Place || v.where == Value::Where::Stack) {
      pushAddress(to, from.line);
      emit(Op::Swap, 0);
    } else {
      pushAddress(to, from.line);
      pushAddress(v, from.line);
    }
    if (v.isNew && v.type == to.type) emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(to.type->size()));
    else copy(to.type, false);
    return;
  }
  valueAs(from, to.type, "The variable");
  store(to, false);
}

void Compiler::fillFrom(const Value &to, const Value &from, int line) {
  const Record &r = *to.type->record;
  if (from.type->isRecord())
    if (const Signature *f = conversion(from.type->record, to.type)) {
      pushAddress(from, line);
      const Value made = own(*f, f->head->name, {}, line);
      pushAddress(to, line);
      if (made.where == Value::Where::Place) emit(Op::Swap, 0);
      else pushAddress(made, line);
      return copy(to.type, false);
    }
  const Expression e = heldAs(from, line);
  if (r.hasConstructor) return construct(to, {&e}, line);
  fail(line, "This place needs " + shown(to.type) + ", but this is " + shown(from.type) + ".");
}

// Any number of values of one type, which lie in the frame.
void Compiler::fillValues(const Value &to, const Arguments &given, int line) {
  const Record &list = *to.type->record;
  if (given.empty()) return clear(to);
  const Type *of = list.fields.at(0).type->of, *type = make({Type::Kind::Array, Form::None, of, static_cast<std::uint32_t>(given.size())});
  const Value all{type, Value::Where::Local, reserve(type)};
  clear(all);
  for (std::size_t i = 0; i < given.size(); ++i) fill(part(all, of, static_cast<std::uint32_t>(i) * of->size()), *given[i]);
  pushAddress(all, line);
  store(part(to, list.fields[0].type, list.fields[0].offset), false);
  pushWhole(static_cast<std::int64_t>(given.size()));
  store(part(to, list.fields[1].type, list.fields[1].offset), false);
}

void Compiler::fillList(const Value &to, const Expression &from) {
  if (!from.text.empty() && (!to.type->isRecord() || to.type->record->hasConstructor || isList(*to.type->record))) fail(from.line, "Names inside of a list are only for a struct without a constructor.");
  if (!to.type->isRecord()) {
    if (from.parts.size() > 1) fail(from.line, "One variable cannot have several values. An array needs [ ] after its name.");
    if (from.parts.size() == 1) fill(to, *from.parts[0]);
    else clear(to);
    return;
  }
  const Record &r = *to.type->record;
  Arguments given;
  for (const ExpressionPtr &value : from.parts) given.push_back(value.get());
  if (isList(r)) return fillValues(to, given, from.line);
  if (r.hasConstructor) {
    // One that takes any number of values, as std::vector has it.
    for (const Signature &f : functions_.at(r.name + "::" + r.name)) {
      if (f.types.size() != 1 || !f.types[0]->isRecord() || given.empty()) continue;
      if (!isList(*f.types[0]->record)) continue;
      if (given.size() == 1 && typesOf(given)[0] == to.type) break; // a copy
      const Value made{f.types[0], Value::Where::Local, reserve(f.types[0])};
      fillValues(made, given, from.line);
      const Expression e = heldAs(made, from.line);
      pushAddress(to, from.line);
      own(f, r.name, {&e}, from.line);
      return;
    }
    return construct(to, given, from.line);
  }
  const auto &fields = r.fields;
  if (from.parts.size() == 1 && from.parts[0]->kind != EKind::List)
    if (const Type *t = typesOf(given)[0]; t && t->isRecord() && t->record->stepsTo(&r) >= 0) return fill(to, *from.parts[0]);
  init(to, from.line);
  if (r.base && !r.base->record->fields.empty() && !from.parts.empty()) fail(from.line, "The class " + r.name + " is made from " + r.base->record->name + ", so it needs a constructor for its values.");
  if (!from.text.empty()) { // {.first = 1, .third = 3}: in the order of the struct, as C++ wants it
    std::size_t next = 0, start = 0;
    for (const ExpressionPtr &value : from.parts) {
      const std::size_t end = from.text.find(' ', start);
      const std::string name = from.text.substr(start, end - start);
      start = end + 1;
      const auto field = std::find_if(fields.begin(), fields.end(), [&](const auto &f) { return f.name == name; });
      if (field == fields.end()) fail(value->line, "The struct " + r.name + " has no " + name + ".");
      const auto place = static_cast<std::size_t>(field - fields.begin());
      if (place < next) fail(value->line, name + " must come earlier: the names have to be in the order of the struct " + r.name + ".");
      next = place + 1;
      fill(part(to, field->type, field->offset), *value);
    }
    return;
  }
  // std::array<int, 3> a = {1, 2, 3}: the values of the array that is its only field
  if (fields.size() == 1 && fields[0].type->kind == Type::Kind::Array && !from.parts.empty() && from.parts[0]->kind != EKind::List && from.parts[0]->kind != EKind::Text) return fill(part(to, fields[0].type, fields[0].offset), from);
  if (from.parts.size() > fields.size()) fail(from.line, "These are more values than the struct " + r.name + " has fields.");
  for (std::size_t i = 0; i < from.parts.size(); ++i) fill(part(to, fields[i].type, fields[i].offset), *from.parts[i]);
}

void Compiler::clear(const Value &v) {
  if (v.type->memoryForm() != Form::None && !isReal(v.type->memoryForm())) {
    pushWhole(0);
    store(v, false);
    return;
  }
  pushAddress(v, c_.line);
  emit(Op::Clear, -1, Form::None, static_cast<std::int32_t>(v.type->size()));
}

const Type *Compiler::typeOf(const Variable &v) {
  if (v.type.name != "auto") return sized(v, resolve(v.type, v.line));
  if (!v.start || !v.sizes.empty()) fail(v.line, "auto needs a value, from which it takes the type.");
  if (isNull(*v.start) && v.start->kind == EKind::Name) fail(v.line, "auto cannot take its type from " + v.start->text + ".");
  if (v.type.isReference) return typeOnly([&] { return expression(*v.start).type; });
  return typeOnly([&] { return value(*v.start); });
}

void Compiler::checkVariable(const Variable &v, const Type *type) {
  if (type->kind == Type::Kind::Void) fail(v.line, "The variable " + v.name + " cannot be void.");
  if (!v.type.isReference) checkMade(type, v.line);
  if (v.type.isConst && !v.start && !mustStart(type) && v.type.pointers == 0) fail(v.line, v.name + " is const and needs a value.");
}

void Compiler::findConstantOf(const Variable &v, Symbol &s) {
  if (!v.type.isConst || !v.start || !s.type->isWhole() || v.type.isReference) return;
  if (const auto number = constant(*v.start)) s.constant = fit(*number, s.type->form);
}

void Compiler::global(const Variable &v) {
  c_.line = v.line;
  if (v.isExtern) { // the one that is meant can stand after this line
    if (std::none_of(tree_.variables.begin(), tree_.variables.end(), [&](const Variable &o) { return !o.isExtern && o.name == v.name; })) fail(v.line, "The variable " + v.name + " is announced with extern, but it is made nowhere.");
    return;
  }
  if (v.type.isReference) fail(v.line, "A reference outside of the functions is not supported in the simulator yet.");
  Symbol s;
  s.type = typeOf(v);
  checkVariable(v, s.type);
  s.isStatic = true;
  s.isConst = v.type.isConst && v.type.pointers == 0;
  if (const std::string owner = ownerOf(v.name); !owner.empty()) return staticField(v, owner);
  findConstantOf(v, s);
  s.address = reserveStatic(s.type);
  if (v.isKept) program_->kept.emplace_back(s.address, s.type->size());
  add(v.name, s, v.line);
  if (v.start) fill({s.type, Value::Where::Static, s.address}, *v.start);
  else init({s.type, Value::Where::Static, s.address}, v.line);
}

void Compiler::staticField(const Variable &v, const std::string &owner) {
  const auto it = globals_.find(v.name);
  if (it == globals_.end()) fail(v.line, "The class " + owner + " has no static field " + v.name.substr(owner.size() + 2) + ".");
  const Symbol s = it->second;
  if (s.type != typeOf(v)) fail(v.line, v.name + " has another type inside of the class.");
  if (s.constant || !v.start) return;
  c_.owner = &records_.at(owner);
  fill({s.type, Value::Where::Static, s.address}, *v.start);
  c_.owner = nullptr;
}

void Compiler::local(const Variable &v) {
  c_.line = v.line;
  Symbol s;
  s.type = typeOf(v);
  checkVariable(v, s.type);
  s.isConst = v.type.isConst && v.type.pointers == 0;
  if (v.type.isReference) {
    if (!v.start || !v.sizes.empty()) fail(v.line, "A reference needs a variable to which it belongs.");
    const Value of = place(*v.start);
    if (s.isConst && !s.type->isRecord() && s.type->kind != Type::Kind::Array && (of.type != s.type || of.where == Value::Where::Stack || of.where == Value::Where::Letter)) { // const float &x = 5; lives as long as x
      convert(load(of, v.line), s.type, v.line, "The variable");
      s.address = reserve(s.type);
      store({s.type, Value::Where::Local, s.address}, false);
      return add(v.name, s, v.line);
    }
    if ((of.type != s.type && !(of.type->isRecord() && s.type->isRecord() && of.type->record->stepsTo(s.type->record) >= 0)) || of.where == Value::Where::Stack || of.where == Value::Where::Letter) fail(v.line, "A reference needs a variable of the same type.");
    if (of.isConst && !s.isConst) fail(v.line, "This is const, so the reference must be const, too.");
    pushAddress(of, v.line);
    s.isReference = true;
    s.address = reserve(simple(Form::Address));
    emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(s.address));
    return add(v.name, s, v.line);
  }
  findConstantOf(v, s);
  if (v.isStatic) {
    s.isStatic = true;
    // A function without a name is translated twice.
    const auto [kept, isNew] = statics_.try_emplace(&v);
    if (isNew) kept->second = {reserveStatic(s.type), reserveStatic(simple(Form::Bool))};
    s.address = kept->second.first;
    add(v.name, s, v.line);
    if (!v.start && !mustStart(s.type)) return;
    const std::uint32_t done = kept->second.second;
    emit(Op::LoadStatic, 1, Form::Bool, static_cast<std::int32_t>(done));
    const std::size_t skip = emit(Op::JumpIfNot, -1);
    const Value place{s.type, Value::Where::Static, s.address};
    if (v.start) fill(place, *v.start);
    else init(place, v.line);
    pushWhole(1);
    emit(Op::StoreStatic, -1, Form::Bool, static_cast<std::int32_t>(done));
    return jumpHere(skip);
  }
  s.address = reserve(s.type);
  const Value place{s.type, Value::Where::Local, s.address};
  // A real variable without a value holds anything; here it is always 0.
  if (!v.start || s.type->memoryForm() == Form::None) clear(place);
  // Its own name is not known in its first value, except for a function that calls itself.
  const bool isEarly = s.type->isFunction();
  if (isEarly) add(v.name, s, v.line);
  if (v.start) fill(place, *v.start);
  else init(place, v.line);
  if (!isEarly) add(v.name, s, v.line);
}

void Compiler::statement(const Statement &s) {
  c_.line = s.line;
  const std::uint32_t frame = c_.frame;
  perform(s);
  if (s.kind != SKind::Declaration) c_.frame = frame; // values without a name end here
}

void Compiler::perform(const Statement &s) {
  switch (s.kind) {
  case SKind::Empty: return;
  case SKind::Block:
    return scoped([&] {
      for (const StatementPtr &inner : s.inner) statement(*inner);
    });
  case SKind::Declaration:
    for (const Variable &v : s.variables) local(v);
    return;
  case SKind::Value: return ignore(*s.value);
  case SKind::If: {
    test(*s.value);
    const std::size_t no = emit(Op::JumpIfZero, -1);
    scoped([&] { statement(*s.inner[0]); });
    if (s.inner.size() < 2) return jumpHere(no);
    const std::size_t end = emit(Op::Jump, 0);
    jumpHere(no);
    scoped([&] { statement(*s.inner[1]); });
    return jumpHere(end);
  }
  case SKind::While: {
    const std::size_t start = here();
    test(*s.value);
    const std::size_t out = emit(Op::JumpIfZero, -1);
    const Loop loop = body(*s.inner[0]);
    for (const std::size_t jump : loop.continues) jumpTo(jump, start);
    c_.line = s.line;
    jumpTo(emit(Op::Jump, 0), start);
    jumpHere(out);
    return leave(loop);
  }
  case SKind::DoWhile: {
    const std::size_t start = here();
    const Loop loop = body(*s.inner[0]);
    for (const std::size_t jump : loop.continues) jumpHere(jump);
    test(*s.value);
    jumpTo(emit(Op::JumpIfNot, -1), start);
    return leave(loop);
  }
  case SKind::For:
    return scoped([&] {
      statement(*s.inner[0]);
      const std::size_t start = here();
      std::optional<std::size_t> out;
      if (s.value) {
        test(*s.value);
        out = emit(Op::JumpIfZero, -1);
      }
      const Loop loop = body(*s.inner[1]);
      for (const std::size_t jump : loop.continues) jumpHere(jump);
      c_.line = s.line;
      if (s.after) ignore(*s.after);
      jumpTo(emit(Op::Jump, 0), start);
      if (out) jumpHere(*out);
      leave(loop);
    });
  case SKind::ForEach: return forEach(s);
  case SKind::Switch: return choose(s);
  case SKind::Case:
  case SKind::Default: fail(s.line, "A case belongs directly inside of the { } of a switch.");
  case SKind::Break:
    if (c_.loops.empty()) fail(s.line, "break is only possible inside of a loop or a switch.");
    return c_.loops.back().breaks.push_back(emit(Op::Jump, 0));
  case SKind::Continue:
    for (auto loop = c_.loops.rbegin(); loop != c_.loops.rend(); ++loop)
      if (!loop->isSwitch) return loop->continues.push_back(emit(Op::Jump, 0));
    fail(s.line, "continue is only possible inside of a loop.");
  case SKind::Return: return giveBack(s);
  }
}

void Compiler::giveBack(const Statement &s) {
  if (!c_.result) { // of a function without a name: the first return decides
    if (s.value && s.value->kind == EKind::List) fail(s.line, "Write the type that this function gives before the { : [](...) -> type { ... }");
    c_.result = s.value ? typeOnly([&] { return value(*s.value); }) : nothing();
  }
  const bool none = c_.result->kind == Type::Kind::Void;
  if (none) {
    if (s.value && typeOnly([&] { return value(*s.value); })->kind == Type::Kind::Void) ignore(*s.value); // return other();
    else if (s.value && c_.closure && c_.closure->dropsResult) ignore(*s.value);
    else if (s.value) fail(s.line, "This function is void, so return cannot have a value.");
    return void(emit(Op::Return, 0));
  }
  if (!s.value) fail(s.line, "return needs a value here.");
  if (c_.isReference) {
    const Value v = place(*s.value);
    const bool fitsIt = v.type == c_.result || (v.type->isRecord() && c_.result->isRecord() && v.type->record->stepsTo(c_.result->record) >= 0);
    if (!fitsIt || v.where == Value::Where::Stack || v.where == Value::Where::Letter) fail(s.line, "This function gives a reference, so return needs a variable of the type " + spelled(nameOf(c_.result, s.line)) + ".");
    if (v.where == Value::Where::Local) fail(s.line, "This variable ends together with the function, so return cannot give a reference to it. Leave out the & of the result.");
    if (v.isConst && !c_.isConstResult) fail(s.line, "This is const, so the result of the function must be const, too.");
    pushAddress(v, s.line);
  } else if (c_.result->isRecord()) {
    if (s.value->kind == EKind::List) {
      const Value made{c_.result, Value::Where::Local, reserve(c_.result)};
      clear(made);
      fill(made, *s.value);
      pushAddress(made, s.line);
    } else {
      const Value v = expression(*s.value);
      const bool isBelow = v.type->isRecord() && v.type->record->stepsTo(c_.result->record) >= 0;
      if (!isBelow) {
        const Value from = hold(v, s.line), made{c_.result, Value::Where::Local, reserve(c_.result)};
        if (!c_.result->record->hasConstructor && !(from.type->isRecord() && conversion(from.type->record, c_.result))) fail(s.line, "This function returns " + shown(c_.result) + ", but this is " + shown(from.type) + ".");
        clear(made);
        fillFrom(made, from, s.line);
        pushAddress(made, s.line);
      } else {
        // Its own variables end here, so they can move.
        const bool moves = v.type == c_.result && (v.isNew || v.where == Value::Where::Local);
        if (v.where != Value::Where::Stack) pushAddress(v, s.line);
        if (!moves && (v.type != c_.result || isCopied(c_.result, false))) copyOfStack(c_.result);
      }
    }
  } else {
    valueAs(*s.value, c_.result, "return");
  }
  emit(Op::Return, -1, Form::I64);
}

Loop Compiler::body(const Statement &s) {
  c_.loops.emplace_back();
  scoped([&] { statement(s); });
  Loop loop = std::move(c_.loops.back());
  c_.loops.pop_back();
  return loop;
}

void Compiler::leave(const Loop &loop) {
  for (const std::size_t jump : loop.breaks) jumpHere(jump);
}

Value Compiler::listAsArray(const Expression &e) {
  if (e.parts.empty()) fail(e.line, "This list is empty.");
  const Type *of = typeOnly([&] { return value(*e.parts[0]); });
  const Type *type = make({Type::Kind::Array, Form::None, of, static_cast<std::uint32_t>(e.parts.size())});
  const Value all{type, Value::Where::Local, reserve(type)};
  clear(all);
  fill(all, e);
  return all;
}

void Compiler::forEach(const Statement &s) {
  scoped([&] {
    const Variable &v = s.variables[0];
    if (s.variables.size() != 1 || v.start) fail(s.line, "This for needs one variable without a value.");
    const Value all = s.value->kind == EKind::List ? listAsArray(*s.value) : expression(*s.value);
    const std::uint32_t at = reserve(simple(Form::Address)), end = reserve(simple(Form::Address));
    const Type *of = nullptr;
    if (all.type->isRecord()) { // begin() and end()
      const Value object = hold(all, s.line);
      const auto bound = [&](const char *name, std::uint32_t to) {
        const auto *functions = methods(object.type->record, name);
        if (!functions) fail(s.line, "This for needs an array or something with begin() and end() after the colon.");
        pushAddress(object, s.line);
        const Type *t = load(own(chosen(name, *functions, {}, s.line, object.isConst), name, {}, s.line), s.line);
        if (t->kind != Type::Kind::Pointer) fail(s.line, "begin() and end() must give pointers in the simulator.");
        storeSlot(to);
        return t->of;
      };
      of = bound("begin", at);
      bound("end", end);
    } else {
      if (all.type->kind != Type::Kind::Array) fail(s.line, "This for needs an array after the colon.");
      pushAddress(all, s.line);
      of = all.type->of;
      emit(Op::Duplicate, 1);
      storeSlot(at);
      emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(all.type->size()));
      storeSlot(end);
    }
    const std::size_t start = here();
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(end));
    emit(Op::Less, -1);
    const std::size_t out = emit(Op::JumpIfZero, -1);
    Symbol symbol;
    symbol.type = v.type.name == "auto" ? of->kind == Type::Kind::Array && !v.type.isReference ? pointerTo(of->of) : of : resolve(v.type, v.line);
    symbol.isConst = v.type.isConst || all.isConst;
    if (v.type.isReference) {
      if (symbol.type != of) fail(v.line, "The reference needs the type of the elements.");
      symbol.isReference = true;
      symbol.address = at;
    } else {
      symbol.address = reserve(symbol.type);
      if (symbol.type->isRecord()) {
        if (symbol.type == of) {
          emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(symbol.address));
          emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
          copy(of, false);
        } else { // made from the element
          const Value to{symbol.type, Value::Where::Local, symbol.address};
          clear(to);
          emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
          fillFrom(to, hold({of, Value::Where::Place}, v.line), v.line);
        }
      } else {
        emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
        convert(load({of, Value::Where::Place}, v.line), symbol.type, v.line, "The variable");
        store({symbol.type, Value::Where::Local, symbol.address}, false);
      }
    }
    add(v.name, symbol, v.line);
    const Loop loop = body(*s.inner[0]);
    for (const std::size_t jump : loop.continues) jumpHere(jump);
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
    emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(of->size()));
    emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(at));
    jumpTo(emit(Op::Jump, 0), start);
    jumpHere(out);
    leave(loop);
  });
}

void Compiler::choose(const Statement &s) {
  scoped([&] {
    const Type *type = plainValue(*s.value);
    if (!type->isWhole()) fail(s.line, "A switch needs a whole number, but this is " + shown(type) + ".");
    convertNumber(type->form, common(type->form, Form::I32));
    const std::uint32_t at = reserve(simple(Form::I64));
    emit(Op::StoreLocal, -1, Form::I64, static_cast<std::int32_t>(at));
    const std::vector<StatementPtr> &inner = s.inner[0]->inner;
    std::map<const Statement *, std::size_t> jumps;
    std::set<std::int64_t> seen;
    const Statement *other = nullptr;
    for (const StatementPtr &c : inner) {
      c_.line = c->line;
      if (c->kind == SKind::Default && std::exchange(other, c.get())) fail(c->line, "This switch has two default.");
      if (c->kind != SKind::Case) continue;
      const std::int64_t v = fit(wholeConstant(*c->value, "The value of a case"), common(type->form, Form::I32));
      if (!seen.insert(v).second) fail(c->line, "This case exists twice.");
      emit(Op::LoadLocal, 1, Form::I64, static_cast<std::int32_t>(at));
      pushWhole(v);
      emit(Op::Equal, -1);
      jumps[c.get()] = emit(Op::JumpIfNot, -1);
    }
    const std::size_t none = emit(Op::Jump, 0);
    if (other) jumps[other] = none;
    c_.loops.emplace_back().isSwitch = true;
    scoped([&] {
      for (const StatementPtr &c : inner)
        if (const auto jump = jumps.find(c.get()); jump != jumps.end()) jumpHere(jump->second);
        else statement(*c);
    });
    if (!other) jumpHere(none);
    const Loop loop = std::move(c_.loops.back());
    c_.loops.pop_back();
    leave(loop);
  });
}

bool Compiler::returns(const Statement &s) {
  if (s.kind == SKind::Return) return true;
  if (s.kind == SKind::Block) return std::any_of(s.inner.begin(), s.inner.end(), [](const StatementPtr &i) { return returns(*i); });
  if (s.kind == SKind::If) return s.inner.size() == 2 && returns(*s.inner[0]) && returns(*s.inner[1]);
  const bool endless = (s.kind == SKind::While && s.value->kind == EKind::Name && s.value->text == "true") || (s.kind == SKind::While && s.value->kind == EKind::Whole && s.value->whole != 0) || (s.kind == SKind::For && !s.value);
  if (s.kind == SKind::Switch) {
    const auto &inner = s.inner[0]->inner;
    return !inner.empty() && std::any_of(inner.begin(), inner.end(), [](const StatementPtr &i) { return i->kind == SKind::Default; }) && returns(*inner.back());
  }
  return endless;
}

} // namespace mcu::translation
