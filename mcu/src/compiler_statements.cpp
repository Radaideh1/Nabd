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
  const Value v = expression(e, false);
  if (v.where == Value::Where::Letter) emit(Op::Drop, -1);
  if (v.where == Value::Where::Place || v.where == Value::Where::Letter || (v.where == Value::Where::Stack && v.type->kind != Type::Kind::Void)) emit(Op::Drop, -1);
}

bool Compiler::mustStart(const Type *t) {
  while (t->kind == Type::Kind::Array) t = t->of;
  return t->isRecord() && t->record->mustStart;
}

void Compiler::init(const Value &v, int line) {
  if (!mustStart(v.type)) return;
  if (v.type->kind == Type::Kind::Array) {
    for (std::uint32_t i = 0; i < v.type->count; ++i) init({v.type->of, v.where, v.address + i * v.type->of->size()}, line);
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
  if (!anyFits && given.empty()) fail(line, "A " + name + " needs values: write them in ( ) after the name of the variable.");
  const Signature &f = chosen(name, all, given, line);
  pushAddress(v, line);
  own(f, name, given, line);
}

void Compiler::fill(const Value &to, const Expression &from) {
  line_ = from.line;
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
    if (from.parts.size() > to.type->count) fail(from.line, "These are " + std::to_string(from.parts.size()) + " values, but the array has only " + std::to_string(to.type->count) + " places.");
    const auto element = [&](std::size_t i) { return Value{of, to.where, to.address + static_cast<std::uint32_t>(i) * of->size()}; };
    for (std::size_t i = 0; i < from.parts.size(); ++i) fill(element(i), *from.parts[i]);
    if (mustStart(of))
      for (std::size_t i = from.parts.size(); i < to.type->count; ++i) init(element(i), from.line);
    return;
  }
  if (to.type->isRecord() && from.kind == EKind::Cast && resolve(from.type, from.line) == to.type) { // X x = X(1, 2) or X x(1, 2)
    if (from.parts.size() == 1 && from.parts[0]->kind == EKind::List) return fill(to, *from.parts[0]);
    Arguments given;
    for (const ExpressionPtr &part : from.parts) given.push_back(part.get());
    const bool copy = given.size() == 1 && typeOnly([&] { return value(*given[0]); }) == to.type;
    if (copy) return fill(to, *given[0]);
    if (to.type->record->hasConstructor) return construct(to, given, from.line);
    if (!given.empty()) fail(from.line, "The struct " + to.type->record->name + " has no constructor. Write its values in { }.");
    return init(to, from.line);
  }
  if (from.kind == EKind::List) {
    if (to.type->isRecord()) {
      if (to.type->record->hasConstructor) {
        Arguments given;
        for (const ExpressionPtr &part : from.parts) given.push_back(part.get());
        return construct(to, given, from.line);
      }
      init(to, from.line);
      const auto &fields = to.type->record->fields;
      if (from.parts.size() > fields.size()) fail(from.line, "These are more values than the struct " + to.type->record->name + " has fields.");
      for (std::size_t i = 0; i < from.parts.size(); ++i) fill({fields[i].type, to.where, to.address + fields[i].offset}, *from.parts[i]);
      return;
    }
    if (from.parts.size() > 1) fail(from.line, "One variable cannot have several values. An array needs [ ] after its name.");
    if (from.parts.size() == 1) fill(to, *from.parts[0]);
    return;
  }
  if (to.type->isRecord()) {
    if (to.type->record->hasConstructor && typeOnly([&] { return value(from); }) != to.type) return construct(to, {&from}, from.line); // X x = 5
    pushAddress(to, from.line);
    if (const Type *t = value(from); t != to.type) fail(from.line, "This place needs " + shown(to.type) + ", but this is " + shown(t) + ".");
    emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(to.type->size()));
    return;
  }
  valueAs(from, to.type, "The variable");
  store(to, false);
}

void Compiler::clear(const Value &v) {
  if (v.type->memoryForm() != Form::None && !isReal(v.type->memoryForm())) {
    pushWhole(0);
    store(v, false);
    return;
  }
  pushAddress(v, line_);
  emit(Op::Clear, -1, Form::None, static_cast<std::int32_t>(v.type->size()));
}

const Type *Compiler::typeOf(const Variable &v) {
  if (v.type.name != "auto") return sized(v, resolve(v.type, v.line));
  if (!v.start || !v.sizes.empty()) fail(v.line, "auto needs a value, from which it takes the type.");
  return typeOnly([&] { return value(*v.start); });
}

void Compiler::checkVariable(const Variable &v, const Type *type) {
  if (type->kind == Type::Kind::Void) fail(v.line, "The variable " + v.name + " cannot be void.");
  if (v.type.isConst && !v.start && v.type.pointers == 0) fail(v.line, v.name + " is const and needs a value.");
}

void Compiler::findConstantOf(const Variable &v, Symbol &s) {
  if (!v.type.isConst || !v.start || !s.type->isWhole() || v.type.isReference) return;
  if (const auto number = constant(*v.start)) s.constant = fit(*number, s.type->form);
}

void Compiler::global(const Variable &v) {
  line_ = v.line;
  if (v.type.isReference) fail(v.line, "A reference outside of the functions is not supported in the simulator yet.");
  Symbol s;
  s.type = typeOf(v);
  checkVariable(v, s.type);
  s.isStatic = true;
  s.isConst = v.type.isConst && v.type.pointers == 0;
  if (const std::size_t colon = v.name.find("::"); colon != std::string::npos) return staticField(v, v.name.substr(0, colon));
  findConstantOf(v, s);
  s.address = reserveStatic(s.type);
  add(v.name, s, v.line);
  if (v.start) fill({s.type, Value::Where::Static, s.address}, *v.start);
  else init({s.type, Value::Where::Static, s.address}, v.line);
}

void Compiler::staticField(const Variable &v, const std::string &owner) {
  const auto it = scopes_[0].find(v.name);
  if (it == scopes_[0].end()) fail(v.line, "The class " + owner + " has no static field " + v.name.substr(owner.size() + 2) + ".");
  const Symbol s = it->second;
  if (s.type != typeOf(v)) fail(v.line, v.name + " has another type inside of the class.");
  if (s.constant || !v.start) return;
  owner_ = &records_.at(owner);
  fill({s.type, Value::Where::Static, s.address}, *v.start);
  owner_ = nullptr;
}

void Compiler::local(const Variable &v) {
  line_ = v.line;
  Symbol s;
  s.type = typeOf(v);
  checkVariable(v, s.type);
  s.isConst = v.type.isConst && v.type.pointers == 0;
  if (v.type.isReference) {
    if (!v.start || !v.sizes.empty()) fail(v.line, "A reference needs a variable to which it belongs.");
    const Value of = expression(*v.start);
    if (of.type != s.type || of.where == Value::Where::Stack || of.where == Value::Where::Letter) fail(v.line, "A reference needs a variable of the same type.");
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
    s.address = reserveStatic(s.type);
    add(v.name, s, v.line);
    if (!v.start && !mustStart(s.type)) return;
    const std::uint32_t done = reserveStatic(simple(Form::Bool));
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
  // Its own name is not known in its first value.
  if (v.start) fill(place, *v.start);
  else init(place, v.line);
  add(v.name, s, v.line);
}

void Compiler::statement(const Statement &s) {
  line_ = s.line;
  const std::uint32_t frame = frame_;
  perform(s);
  if (s.kind != SKind::Declaration) frame_ = frame; // values without a name end here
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
    line_ = s.line;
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
      line_ = s.line;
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
    if (loops_.empty()) fail(s.line, "break is only possible inside of a loop or a switch.");
    return loops_.back().breaks.push_back(emit(Op::Jump, 0));
  case SKind::Continue:
    for (auto loop = loops_.rbegin(); loop != loops_.rend(); ++loop)
      if (!loop->isSwitch) return loop->continues.push_back(emit(Op::Jump, 0));
    fail(s.line, "continue is only possible inside of a loop.");
  case SKind::Return: {
    const bool none = result_->kind == Type::Kind::Void;
    if (none && s.value) fail(s.line, "This function is void, so return cannot have a value.");
    if (!none && !s.value) fail(s.line, "return needs a value here.");
    if (s.value && result_->isRecord()) {
      if (s.value->kind == EKind::List) {
        const std::uint32_t at = reserve(result_);
        clear({result_, Value::Where::Local, at});
        fill({result_, Value::Where::Local, at}, *s.value);
        emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(at));
      } else if (const Type *t = value(*s.value); t != result_) {
        fail(s.line, "This function returns " + shown(result_) + ", but this is " + shown(t) + ".");
      }
    } else if (s.value) {
      valueAs(*s.value, result_, "return");
    }
    emit(Op::Return, none ? 0 : -1, none ? Form::None : Form::I64);
    return;
  }
  }
}

Compiler::Loop Compiler::body(const Statement &s) {
  loops_.emplace_back();
  scoped([&] { statement(s); });
  Loop loop = std::move(loops_.back());
  loops_.pop_back();
  return loop;
}

void Compiler::leave(const Loop &loop) {
  for (const std::size_t jump : loop.breaks) jumpHere(jump);
}

void Compiler::forEach(const Statement &s) {
  scoped([&] {
    const Variable &v = s.variables[0];
    if (s.variables.size() != 1 || v.start) fail(s.line, "This for needs one variable without a value.");
    const Value all = expression(*s.value);
    if (all.type->kind != Type::Kind::Array) fail(s.line, "This for needs an array after the colon.");
    pushAddress(all, s.line);
    const Type *of = all.type->of;
    const std::uint32_t at = reserve(simple(Form::Address)), end = reserve(simple(Form::Address));
    emit(Op::Duplicate, 1);
    emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(at));
    emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(all.type->size()));
    emit(Op::StoreLocal, -1, Form::Address, static_cast<std::int32_t>(end));
    const std::size_t start = here();
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(end));
    emit(Op::Less, -1);
    const std::size_t out = emit(Op::JumpIfZero, -1);
    Symbol symbol;
    symbol.type = v.type.name == "auto" ? of : resolve(v.type, v.line);
    symbol.isConst = v.type.isConst || all.isConst;
    if (v.type.isReference) {
      if (symbol.type != of) fail(v.line, "The reference needs the type of the elements.");
      symbol.isReference = true;
      symbol.address = at;
    } else {
      symbol.address = reserve(symbol.type);
      if (symbol.type->isRecord()) {
        if (symbol.type != of) fail(v.line, "The variable needs the type of the elements.");
        emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(symbol.address));
        emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(at));
        emit(Op::Copy, -2, Form::None, static_cast<std::int32_t>(of->size()));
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
    const Type *type = value(*s.value);
    if (!type->isWhole()) fail(s.line, "A switch needs a whole number, but this is " + shown(type) + ".");
    convertNumber(type->form, common(type->form, Form::I32));
    const std::uint32_t at = reserve(simple(Form::I64));
    emit(Op::StoreLocal, -1, Form::I64, static_cast<std::int32_t>(at));
    const std::vector<StatementPtr> &inner = s.inner[0]->inner;
    std::map<const Statement *, std::size_t> jumps;
    std::set<std::int64_t> seen;
    const Statement *other = nullptr;
    for (const StatementPtr &c : inner) {
      line_ = c->line;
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
    loops_.emplace_back().isSwitch = true;
    scoped([&] {
      for (const StatementPtr &c : inner)
        if (const auto jump = jumps.find(c.get()); jump != jumps.end()) jumpHere(jump->second);
        else statement(*c);
    });
    if (!other) jumpHere(none);
    const Loop loop = std::move(loops_.back());
    loops_.pop_back();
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
