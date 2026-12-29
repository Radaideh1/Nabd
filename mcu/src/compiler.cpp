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

std::shared_ptr<const Program> Compiler::run() {
  program_->memory.assign(8, 0); // the empty text, which nobody can change
  scopes_.emplace_back();
  collect();
  const Signature *setup = plain("setup"), *loop = plain("loop");
  if (!setup || !setup->function) fail(0, "The program has no function setup(). It needs: void setup() { }");
  if (!loop || !loop->function) fail(0, "The program has no function loop(). It needs: void loop() { }");

  begin(0);
  for (const auto &[owner, v] : staticFields_) {
    owner_ = owner;
    const Symbol s = scopes_[0].at(owner->name + "::" + v->name);
    line_ = v->line;
    if (v->start) fill({s.type, Value::Where::Static, s.address}, *v->start);
    else init({s.type, Value::Where::Static, s.address}, v->line);
  }
  owner_ = nullptr;
  for (const Tree::Item &item : tree_.items)
    if (item.kind == Tree::Item::Kind::Variable) global(tree_.variables[item.index]);
  emit(Op::Call, 0, Form::None, static_cast<std::int32_t>(setup->number));
  const std::size_t again = here();
  emit(Op::Call, 0, Form::None, static_cast<std::int32_t>(loop->number));
  emit(Op::Repeat, 0);
  jumpTo(emit(Op::Jump, 0), again);
  finish();
  for (const auto &[name, all] : functions_)
    for (const Signature &f : all)
      if (f.function) function(f);
  for (const auto &[name, r] : records_)
    if (r.starter != 0) starter(r);
  for (const auto &[name, all] : functions_)
    for (const Signature &f : all)
      if (!f.function && used_.contains(f.number)) fail(f.line, "The function " + name + " is announced, but it is written nowhere.");
  // Texts come last, in a part that cannot be changed.
  align(program_->memory, 4);
  program_->firstText = kFirstAddress + static_cast<std::uint32_t>(program_->memory.size());
  for (const auto &[text, uses] : texts_) {
    const std::uint32_t address = kFirstAddress + static_cast<std::uint32_t>(program_->memory.size());
    program_->memory.insert(program_->memory.end(), text.begin(), text.end());
    program_->memory.push_back(0);
    for (const std::size_t use : uses) program_->code[use].value = static_cast<std::int32_t>(address);
  }
  align(program_->memory, 8);
  compact();
  if (program_->memory.size() > kMaxStatic) fail(0, "The variables and texts of this program need more memory than the board has.");
  return program_;
}

void Compiler::compact() {
  std::vector<std::uint32_t> moved(program_->code.size() + 1);
  std::uint32_t next = 0;
  for (std::size_t i = 0; i < program_->code.size(); ++i) {
    moved[i] = next;
    if (program_->code[i].op == Op::Fit && program_->code[i].form == Form::I64) continue;
    program_->code[next] = program_->code[i];
    program_->lines[next++] = program_->lines[i];
  }
  moved.back() = next;
  program_->code.resize(next), program_->lines.resize(next);
  for (Instruction &i : program_->code)
    if (i.op == Op::Jump || i.op == Op::JumpIfZero || i.op == Op::JumpIfNot) i.value = static_cast<std::int32_t>(moved[static_cast<std::size_t>(i.value)]);
  for (Procedure &p : program_->procedures) p.start = moved[p.start];
}

void Compiler::collect() {
  for (const Tree::Item &item : tree_.items) {
    switch (item.kind) {
    case Tree::Item::Kind::Structure: structure(tree_.structures[item.index]); break;
    case Tree::Item::Kind::Enumeration: enumeration(tree_.enumerations[item.index]); break;
    case Tree::Item::Kind::Function: announce(tree_.functions[item.index]); break;
    case Tree::Item::Kind::Variable: { // so that #define-like numbers can be sizes in a struct
      const Variable &v = tree_.variables[item.index];
      if (v.type.isConst && v.sizes.empty() && v.start && v.type.pointers == 0 && !v.type.isReference)
        if (const auto it = scopes_[0].find(v.name); it == scopes_[0].end())
          if (const auto number = constant(*v.start)) early_[v.name] = *number;
      break;
    }
    }
  }
  early_.clear();
}

void Compiler::structure(const Structure &s) {
  Record &r = records_[s.name]; // a pointer to it can be one of its fields
  r.name = s.name;
  r.hasConstructor = r.mustStart = s.hasConstructor;
  owner_ = &r;
  for (const Variable &v : s.fields) {
    line_ = v.line;
    const Type *type = sized(v, resolve(v.type, v.line));
    if (type->kind == Type::Kind::Void || v.type.isReference) fail(v.line, "The field " + v.name + " cannot have this type.");
    const Type *inside = type;
    while (inside->kind == Type::Kind::Array) inside = inside->of;
    if (inside->isRecord() && !inside->record->isComplete) fail(v.line, "The field " + v.name + " cannot be of the type that it belongs to. A pointer to it can.");
    if (r.members.contains(v.name) || scopes_[0].contains(s.name + "::" + v.name)) fail(v.line, "The field " + v.name + " exists twice.");
    Symbol symbol;
    symbol.type = type;
    symbol.isConst = v.type.isConst && v.type.pointers == 0;
    symbol.isPrivate = v.isPrivate;
    symbol.owner = &r;
    if (v.isStatic) {
      symbol.isStatic = true;
      findConstantOf(v, symbol);
      if (!symbol.constant) {
        symbol.address = reserveStatic(type);
        staticFields_.emplace_back(&r, &v);
      }
      scopes_[0].emplace(s.name + "::" + v.name, symbol);
      continue;
    }
    const std::uint32_t a = type->alignment();
    const std::uint32_t offset = (r.size + a - 1) / a * a;
    symbol.isField = true;
    symbol.address = offset;
    r.members.emplace(v.name, symbol);
    r.fields.push_back({v.name, type, offset, &v});
    r.size = checkedSize(std::uint64_t{offset} + type->size(), v.line);
    r.alignment = std::max(r.alignment, a);
    if (v.start || (inside->isRecord() && inside->record->mustStart)) r.mustStart = true;
  }
  owner_ = nullptr;
  r.size = std::max(1U, (r.size + r.alignment - 1) / r.alignment * r.alignment);
  r.isComplete = true;
  if (r.mustStart && !r.hasConstructor) r.starter = ++numbers_;
}

void Compiler::enumeration(const Enumeration &e) {
  const std::string owner = e.owner.empty() ? "" : e.owner + "::";
  if (!e.name.empty()) enums_.insert(e.name), enums_.insert(owner + e.name);
  std::int64_t next = 0;
  std::map<std::string, std::int64_t> own; // B = A + 1
  for (const auto &[name, value] : e.values) {
    if (value) {
      std::swap(own, early_);
      for (const auto &entry : own) early_.insert(entry);
      next = wholeConstant(*value, "The value of " + name);
      std::swap(own, early_);
    }
    Symbol s;
    s.type = whole();
    s.isConst = true;
    s.constant = fit(next, Form::I32);
    own[name] = *s.constant;
    if (!e.isClass) add(owner + name, s, e.line);
    if (!e.name.empty()) scopes_[0][owner + e.name + "::" + name] = s;
    if (next < INT64_MAX) ++next;
  }
}

void Compiler::announce(const Function &f) {
  const std::string name = f.owner.empty() ? f.name : f.owner + "::" + f.name;
  const auto r = records_.find(f.owner);
  Signature s{f.line, f.isConstructor() ? nothing() : resolve(f.result, f.line), {}, f.body ? &f : nullptr, 0, &f, r == records_.end() ? nullptr : &r->second, f.isStatic, f.isPrivate};
  if (f.result.isReference) fail(f.line, "A function that returns a reference is not supported in the simulator yet.");
  if (s.result->kind == Type::Kind::Array) fail(f.line, "A function cannot return an array.");
  for (const Variable &p : f.parameters) {
    const Type *type = resolve(p.type, p.line);
    s.types.push_back(type->kind == Type::Kind::Array ? pointerTo(type->of) : type);
    if (type->kind == Type::Kind::Void) fail(p.line, "A parameter cannot be void.");
  }
  if (f.owner.empty() && findFunction(f.name)) fail(f.line, "The name " + f.name + " belongs to a function of Arduino. Choose another one.");
  if (s.owner && (s.owner->members.contains(f.name) || scopes_[0].contains(name))) fail(f.line, "The class " + f.owner + " has a field and a function with the name " + f.name + ".");
  std::vector<Signature> &all = functions_[name];
  const auto old = std::find_if(all.begin(), all.end(), [&](const Signature &o) { return o.types == s.types; });
  if (old == all.end()) {
    if (!f.owner.empty() && !f.isInside) fail(f.line, (f.isConstructor() ? "The class " + f.owner + " has no constructor with these parameters." : "The class " + f.owner + " has no function " + f.name + " with these parameters.") + " It must be announced inside of the class.");
    s.number = ++numbers_;
    return all.push_back(std::move(s));
  }
  if (old->result != s.result) fail(f.line, "Two functions have the name " + f.name + " and the same parameters, but another result.");
  if (old->function && s.function) fail(f.line, "The function " + f.name + " is written twice" + (old->line > 0 ? ", first on line " + std::to_string(old->line) : "") + ".");
  if (s.function) old->function = s.function, old->line = f.line;
  if (std::any_of(f.parameters.begin(), f.parameters.end(), [](const Variable &p) { return p.start != nullptr; })) old->head = &f;
}

void Compiler::function(const Signature &f) {
  const Function &source = *f.function;
  line_ = source.line;
  begin(f.number);
  result_ = f.result;
  scopes_.emplace_back();
  std::vector<Procedure::Parameter> parameters;
  owner_ = f.owner;
  if (f.hasThis()) parameters.push_back(startThis());
  for (std::size_t i = 0; i < source.parameters.size(); ++i) {
    const Variable &p = source.parameters[i];
    Symbol s;
    s.type = f.types[i];
    s.isReference = p.type.isReference;
    s.isConst = p.type.isConst && p.type.pointers == 0;
    s.address = reserve(s.isReference ? simple(Form::Address) : s.type);
    parameters.push_back({s.address, s.isReference ? Form::Address : s.type->memoryForm(), s.isReference ? 4 : s.type->size()});
    if (!p.name.empty()) add(p.name, s, p.line);
  }
  if (source.isConstructor()) startFields(*f.owner, source.starts);
  for (const StatementPtr &inner : source.body->inner) statement(*inner);
  if (f.result->kind != Type::Kind::Void && !returns(*source.body)) fail(source.line, "The function " + source.name + " can end without return, but it has to give a value.");
  if (f.result->kind == Type::Kind::Void) emit(Op::Return, 0);
  scopes_.pop_back();
  finish();
  owner_ = nullptr;
  hasThis_ = false;
  program_->procedures[f.number].parameters = std::move(parameters);
  program_->procedures[f.number].name = source.name;
}

Procedure::Parameter Compiler::startThis() {
  this_ = reserve(simple(Form::Address));
  hasThis_ = true;
  return {this_, Form::Address, 4};
}

void Compiler::startFields(const Record &r, const std::vector<Function::Start> &starts) {
  for (const Function::Start &s : starts) {
    if (!r.members.contains(s.field)) fail(s.line, s.field == r.name ? "A constructor that calls another one is not supported in the simulator yet." : "The class " + r.name + " has no field " + s.field + ".");
    if (std::count_if(starts.begin(), starts.end(), [&](const Function::Start &o) { return o.field == s.field; }) > 1) fail(s.line, "The field " + s.field + " gets its value twice.");
  }
  for (const Record::Field &f : r.fields) {
    const Value place{f.type, Value::Where::Member, f.offset};
    const std::uint32_t frame = frame_;
    const auto start = std::find_if(starts.begin(), starts.end(), [&](const Function::Start &s) { return s.field == f.name; });
    if (start == starts.end()) {
      line_ = f.source->line;
      if (f.source->start) fill(place, *f.source->start);
      else init(place, f.source->line);
    } else {
      line_ = start->line;
      Arguments given;
      for (const ExpressionPtr &value : start->values) given.push_back(value.get());
      if (f.type->isRecord() && f.type->record->hasConstructor && !(given.size() == 1 && typeOnly([&] { return value(*given[0]); }) == f.type)) construct(place, given, start->line);
      else if (given.size() == 1) fill(place, *given[0]);
      else if (!given.empty()) fail(start->line, "The field " + f.name + " needs one value.");
    }
    frame_ = frame;
  }
}

void Compiler::starter(const Record &r) {
  begin(r.starter);
  result_ = nothing();
  scopes_.emplace_back();
  owner_ = &r;
  const Procedure::Parameter object = startThis();
  startFields(r, {});
  emit(Op::Return, 0);
  scopes_.pop_back();
  finish();
  owner_ = nullptr;
  hasThis_ = false;
  program_->procedures[r.starter].parameters = {object};
  program_->procedures[r.starter].name = r.name;
}

} // namespace mcu::translation

namespace mcu {

Compiled compile(std::string_view source, const Board &board) {
  constexpr std::size_t kMaxSource = 1024 * 1024;
  try {
    if (source.size() > kMaxSource) fail(0, "The program is too long.");
    const Tree tree = parse(tokenize(source, board));
    return {translation::Compiler(tree, board).run(), {}};
  } catch (const Mistake &mistake) {
    return {nullptr, {mistake.message}};
  }
}

} // namespace mcu
