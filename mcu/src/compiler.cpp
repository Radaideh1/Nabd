// SPDX-License-Identifier: GPL-3.0-or-later
#include "compiler.h"
#include "arduino.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <iterator>
#include <map>
#include <numbers>
#include <memory>
#include <optional>
#include <set>
#include <utility>

namespace mcu::translation {

std::shared_ptr<Program> Compiler::run() {
  constexpr std::uint32_t kMostFunctions = kFirstAddress; // their numbers must not look like addresses
  program_->memory.assign(8, 0); // the empty text, which nobody can change
  program_->classes.emplace_back();
  collect();
  const Signature *setup = plain("setup"), *loop = plain("loop");
  if (!setup || !setup->function) fail(0, "The program has no function setup(). It needs: void setup() { }");
  if (!loop || !loop->function) fail(0, "The program has no function loop(). It needs: void loop() { }");

  begin(0);
  c_.result = nothing();
  const auto startStatic = [this](const Record *owner, const Variable *v) {
    c_.owner = owner;
    const Symbol s = globals_.at(owner->name + "::" + v->name);
    c_.line = v->line;
    if (v->start) fill({s.type, Value::Where::Static, s.address}, *v->start);
    else init({s.type, Value::Where::Static, s.address}, v->line);
    c_.owner = nullptr;
  };
  for (std::size_t i = 0; i < staticFields_.size(); ++i) startStatic(staticFields_[i].first, staticFields_[i].second);
  std::size_t doneFields = staticFields_.size();
  const std::size_t first = collected_;
  for (std::size_t i = 0; i < first; ++i) {
    const Tree::Item item = tree_.items[i];
    if (item.kind == Tree::Item::Kind::Variable) global(tree_.variables[item.index]);
  }
  started_ = true;
  const std::size_t more = emit(Op::Fit, 0, Form::I64); // or a call, see below
  if (!program_->kept.empty()) emit(Op::Woke, 0);
  emit(Op::Call, 0, Form::None, static_cast<std::int32_t>(setup->number));
  const std::size_t again = here();
  emit(Op::Call, 0, Form::None, static_cast<std::int32_t>(loop->number));
  emit(Op::Repeat, 0);
  jumpTo(emit(Op::Jump, 0), again);
  finish();
  // Those of templates and those without a name come up while the others are translated.
  std::set<std::uint32_t> done;
  for (bool any = true; std::exchange(any, false);) {
    for (const auto &[name, all] : functions_)
      for (std::size_t i = 0; i < all.size(); ++i) {
        const Signature f = all[i];
        if (!f.function || f.isInherited || (f.function->isLazy && !used_.contains(f.number)) || !done.insert(f.number).second) continue;
        function(f);
        any = true;
      }
    for (const auto &[name, r] : records_)
      if (r.starter != 0 && done.insert(r.starter).second) starter(r), any = true;
    while (!copiersToMake_.empty()) {
      const auto [r, intoOld] = copiersToMake_.back();
      copiersToMake_.pop_back();
      copier(*r, intoOld);
      any = true;
    }
    if (doneFields < staticFields_.size() || !late_.empty()) { // of templates that came late
      const std::uint32_t number = ++numbers_;
      begin(number);
      c_.result = nothing();
      if (program_->code[more].op == Op::Call) emit(Op::Call, 0, Form::None, program_->code[more].value);
      program_->code[more] = {Op::Call, Form::None, 0, static_cast<std::int32_t>(number)};
      for (; doneFields < staticFields_.size(); ++doneFields) startStatic(staticFields_[doneFields].first, staticFields_[doneFields].second);
      for (const Variable *v : std::exchange(late_, {})) global(*v);
      emit(Op::Return, 0);
      finish();
      program_->procedures[number].name = "start";
      any = true;
    }
    if (numbers_ >= kMostFunctions) fail(0, "The program has too many functions.");
  }
  for (const auto &[name, r] : records_)
    if (r.id != 0) {
      std::vector<std::uint32_t> &table = program_->classes[r.id];
      for (const Record::Virtual &v : r.virtuals) {
        table.push_back(v.isAbstract ? 0 : v.number);
        if (r.isMade) used_.insert(v.number);
      }
    }
  for (const auto &[name, all] : functions_)
    for (const Signature &f : all)
      if (!f.function && !f.isInherited && used_.contains(f.number)) {
        const bool isAbstract = f.slot >= 0 && f.head->isAbstract;
        if (!isAbstract) fail(f.line, "The function " + name + " is announced, but it is written nowhere.");
      }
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
  for (; collected_ < tree_.items.size(); ++collected_) {
    const Tree::Item item = tree_.items[collected_];
    switch (item.kind) {
    case Tree::Item::Kind::Structure: structure(tree_.structures[item.index]); break;
    case Tree::Item::Kind::Enumeration: enumeration(tree_.enumerations[item.index]); break;
    case Tree::Item::Kind::Function: announce(tree_.functions[item.index]); break;
    case Tree::Item::Kind::Variable: { // so that #define-like numbers can be sizes in a struct
      const Variable &v = tree_.variables[item.index];
      if (started_) late_.push_back(&v);
      if (v.type.isConst && v.sizes.empty() && v.start && v.type.pointers == 0 && !v.type.isReference)
        if (const auto it = globals_.find(v.name); it == globals_.end())
          if (const auto number = constant(*v.start)) early_[v.name] = *number;
      break;
    }
    }
  }
  early_.clear();
}

void Compiler::collectNew() {
  Context kept = std::exchange(c_, {});
  collect();
  c_ = std::move(kept);
}

void Compiler::structure(const Structure &s) {
  Record &r = records_[s.name]; // a pointer to it can be one of its fields
  r.name = s.name;
  r.hasConstructor = r.mustStart = s.hasConstructor;
  r.source = &s;
  c_.owner = &r;
  if (!s.base.empty()) {
    r.base = resolve(TypeName{s.base}, s.line);
    const Record &base = *r.base->record;
    if (!base.isComplete) fail(s.line, "The class " + s.base + " is unknown. It must be written before " + s.name + ".");
    r.size = base.size, r.alignment = base.alignment;
    r.mustStart = r.mustStart || base.mustStart;
    r.idAt = base.idAt, r.id = base.id, r.virtuals = base.virtuals;
  }
  if (r.id == 0 && s.hasVirtual) {
    r.idAt = (r.size + 3) / 4 * 4;
    r.size = r.idAt + 4, r.alignment = std::max(r.alignment, 4U);
    r.id = 1;
  }
  if (r.id != 0) {
    r.id = static_cast<std::uint32_t>(program_->classes.size());
    program_->classes.emplace_back();
    r.mustStart = true;
  }
  for (const std::string &name : s.uses) {
    if (!r.base) fail(s.line, "using needs a class that " + s.name + " is made from.");
    if (name == shortName(r.base->record->name)) fail(s.line, "The constructors of another class cannot be used like this in the simulator. Write one that calls it: " + shortName(s.name) + "(...) : " + name + "(...) { }");
    if (const std::vector<Signature> *all = methods(r.base->record, name))
      for (Signature f : std::vector<Signature>(*all)) {
        f.isInherited = true;
        f.isPrivate = f.isProtected = false;
        functions_[s.name + "::" + name].push_back(std::move(f));
      }
    else if (!findStatic(r.base->record->name + "::" + name)) {
      const Record *holder = r.base->record;
      while (holder && !holder->members.contains(name)) holder = holder->parent();
      if (!holder) fail(s.line, "The class " + r.base->record->name + " has nothing with the name " + name + ".");
      Symbol field = holder->members.find(name)->second;
      field.isPrivate = field.isProtected = false;
      r.members.emplace(name, field);
    }
  }
  for (const Variable &v : s.fields) {
    c_.line = v.line;
    const Type *type = sized(v, resolve(v.type, v.line));
    if (type->kind == Type::Kind::Void || v.type.isReference) fail(v.line, "The field " + v.name + " cannot have this type." + std::string(v.type.isReference ? " Use a pointer: with * and not with &." : ""));
    checkMade(type, v.line);
    const Type *inside = type;
    while (inside->kind == Type::Kind::Array) inside = inside->of;
    if (inside->isRecord() && !inside->record->isComplete) fail(v.line, "The field " + v.name + " cannot be of the type that it belongs to. A pointer to it can.");
    if (r.members.contains(v.name) || globals_.contains(s.name + "::" + v.name)) fail(v.line, "The field " + v.name + " exists twice.");
    Symbol symbol;
    symbol.type = type;
    symbol.isConst = v.type.isConst && v.type.pointers == 0;
    symbol.isPrivate = v.isPrivate, symbol.isProtected = v.isProtected;
    symbol.owner = &r;
    if (v.isStatic) {
      symbol.isStatic = true;
      findConstantOf(v, symbol);
      if (!symbol.constant) {
        symbol.address = reserveStatic(type);
        staticFields_.emplace_back(&r, &v);
      }
      globals_.emplace(s.name + "::" + v.name, symbol);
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
  c_.owner = nullptr;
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
    if (!e.name.empty()) globals_[owner + e.name + "::" + name] = s;
    if (next < INT64_MAX) ++next;
  }
}

void Compiler::announce(const Function &f) {
  const std::string name = f.owner.empty() ? f.name : f.owner + "::" + f.name;
  const auto r = records_.find(f.owner);
  Record *const owner = r == records_.end() ? nullptr : &r->second;
  Signature s{f.line, f.isConstructor() ? nothing() : resolve(f.result, f.line), {}, f.body ? &f : nullptr, 0, &f, owner, f.isStatic, f.isPrivate, f.isProtected};
  s.isReference = f.result.isReference, s.isConstResult = f.result.isConst && f.result.pointers == 0;
  s.isConst = f.isConst;
  if (s.result->kind == Type::Kind::Array) fail(f.line, "A function cannot return an array.");
  if (!s.isReference) checkMade(s.result, f.line, false);
  for (const Variable &p : f.parameters) {
    const Type *type = resolve(p.type, p.line);
    s.types.push_back(type->kind == Type::Kind::Array && !p.type.isReference ? pointerTo(type->of) : type);
    if (type->kind == Type::Kind::Void) fail(p.line, "A parameter cannot be void.");
    if (!p.type.isReference && f.line > 0) checkMade(type, p.line, false);
  }
  if (f.owner.empty() && findFunction(f.name)) fail(f.line, "The name " + f.name + " belongs to a function of Arduino. Choose another one.");
  if (owner && (owner->members.contains(f.name) || globals_.contains(name))) fail(f.line, "The class " + f.owner + " has a field and a function with the name " + f.name + ".");
  std::vector<Signature> &all = functions_[name];
  auto old = std::find_if(all.begin(), all.end(), [&](const Signature &o) { return o.types == s.types && o.isConst == s.isConst; });
  const bool replaces = old != all.end() && old->isInherited && f.isInside;
  if (old == all.end() || replaces) {
    if (!f.owner.empty() && !f.isInside) fail(f.line, (f.isConstructor() ? "The class " + shortName(f.owner) + " has no constructor with these parameters." : "The class " + f.owner + " has no function " + f.name + " with these parameters.") + " It must be announced inside of the class.");
    s.number = ++numbers_;
    if (owner && !f.isStatic && !f.isConstructor()) {
      const auto slot = std::find_if(owner->virtuals.begin(), owner->virtuals.end(), [&](const Record::Virtual &v) { return v.name == f.name && v.types == s.types && v.isConst == s.isConst; });
      if (slot != owner->virtuals.end()) {
        s.slot = static_cast<int>(slot - owner->virtuals.begin());
        const std::vector<Signature> *before = methods(owner->parent(), f.name);
        if (before)
          for (const Signature &o : *before)
            if (o.slot == s.slot && (o.result != s.result || o.isReference != s.isReference) && !(o.result->kind == Type::Kind::Pointer && s.result->kind == Type::Kind::Pointer))
              fail(f.line, "The function " + f.name + " gives something else than the virtual one of " + o.owner->name + ".");
        slot->number = s.number, slot->isAbstract = f.isAbstract;
      } else if (f.isOverride) {
        fail(f.line, "The function " + f.name + " says override, but the class that " + f.owner + " is made from has no virtual function " + f.name + " with the same parameters" + (s.isConst ? " and const." : "."));
      } else if (f.isVirtual) {
        s.slot = static_cast<int>(owner->virtuals.size());
        owner->virtuals.push_back({f.name, s.types, s.isConst, f.isAbstract, s.number});
      }
    }
    if (replaces) *old = std::move(s);
    else all.push_back(std::move(s));
    return;
  }
  if (old->result != s.result || old->isReference != s.isReference) fail(f.line, "Two functions have the name " + f.name + " and the same parameters, but another result.");
  if (old->function && s.function) fail(f.line, "The function " + f.name + " is written twice" + (old->line > 0 ? ", first on line " + std::to_string(old->line % kFileStep) + (old->line / kFileStep != f.line / kFileStep ? " of another file" : "") : "") + ".");
  if (s.function) old->function = s.function, old->line = f.line;
  if (std::any_of(f.parameters.begin(), f.parameters.end(), [](const Variable &p) { return p.start != nullptr; })) old->head = &f;
}

void Compiler::function(const Signature &f) {
  const Function &source = *f.function;
  begin(f.number);
  c_.line = source.line;
  c_.name = source.name;
  c_.result = f.closure && !f.closure->source->hasResult && f.closure->around ? nullptr : f.result;
  c_.isReference = f.isReference, c_.isConstResult = f.isConstResult;
  c_.scopes.emplace_back();
  std::vector<Procedure::Parameter> parameters;
  c_.owner = f.owner;
  if (f.closure) {
    c_.closure = f.closure;
    c_.owner = f.closure->owner;
    if (f.closure->record) {
      c_.closureAt = reserve(simple(Form::Address));
      parameters.push_back({c_.closureAt, Form::Address, 4});
    }
    if (f.closure->thisAt) {
      loadSlot(c_.closureAt);
      emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(*f.closure->thisAt));
      emit(Op::Load, 0, Form::Address);
    }
  } else if (f.hasThis()) {
    parameters.push_back(startThis());
  }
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
  if (f.closure && f.closure->thisAt) {
    c_.thisAt = reserve(simple(Form::Address));
    c_.hasThis = true;
    storeSlot(c_.thisAt);
  }
  if (source.isConstructor()) startFields(*f.owner, source.starts);
  for (const StatementPtr &inner : source.body->inner) statement(*inner);
  if (!c_.result) c_.result = nothing(); // of a function without a name that gives nothing
  if (c_.result->kind != Type::Kind::Void && !returns(*source.body)) fail(source.line, (source.name.empty() ? std::string("This function") : "The function " + source.name) + " can end without return, but it has to give a value.");
  if (c_.result->kind == Type::Kind::Void) emit(Op::Return, 0);
  resultOfLambda_ = c_.result;
  finish();
  program_->procedures[f.number].parameters = std::move(parameters);
  program_->procedures[f.number].name = source.name.empty() ? "function without a name" : source.name;
}

Procedure::Parameter Compiler::startThis() {
  c_.thisAt = reserve(simple(Form::Address));
  c_.hasThis = true;
  return {c_.thisAt, Form::Address, 4};
}

void Compiler::startFields(const Record &r, const std::vector<Function::Start> &starts) {
  const auto valuesOf = [](const Function::Start &s) {
    Arguments given;
    for (const ExpressionPtr &value : s.values) given.push_back(value.get());
    return given;
  };
  const Function::Start *base = nullptr;
  for (const Function::Start &s : starts) {
    if (s.field == r.name) { // another constructor does it all
      if (starts.size() > 1) fail(s.line, "A constructor that calls another one cannot give values to fields, too.");
      return construct(inObject(recordType(&r), 0), valuesOf(s), s.line);
    }
    if (r.base && s.field == r.base->record->name) base = &s;
    else if (std::none_of(r.fields.begin(), r.fields.end(), [&](const Record::Field &f) { return f.name == s.field; })) fail(s.line, "The class " + r.name + " has no field " + s.field + ".");
    if (std::count_if(starts.begin(), starts.end(), [&](const Function::Start &o) { return o.field == s.field; }) > 1) fail(s.line, "The field " + s.field + " gets its value twice.");
  }
  if (r.base) {
    const std::uint32_t frame = c_.frame;
    const Value place = inObject(r.base, 0);
    if (!base) init(place, c_.line);
    else if (c_.line = base->line; r.base->record->hasConstructor) construct(place, valuesOf(*base), base->line);
    else if (base->values.empty()) init(place, base->line);
    else if (base->values.size() == 1) fill(place, *base->values[0]);
    else fail(base->line, "The class " + r.base->record->name + " has no constructor.");
    c_.frame = frame;
  }
  if (r.id != 0) {
    pushWhole(r.id);
    store(inObject(simple(Form::U32), r.idAt), false);
  }
  for (const Record::Field &f : r.fields) {
    const Value place = inObject(f.type, f.offset);
    const std::uint32_t frame = c_.frame;
    const auto start = std::find_if(starts.begin(), starts.end(), [&](const Function::Start &s) { return s.field == f.name; });
    if (start == starts.end()) {
      c_.line = f.source->line;
      if (f.source->start) fill(place, *f.source->start);
      else init(place, f.source->line);
    } else {
      c_.line = start->line;
      const Arguments given = valuesOf(*start);
      if (given.size() == 1) fill(place, *given[0]);
      else if (f.type->isRecord() && f.type->record->hasConstructor) construct(place, given, start->line);
      else if (given.empty()) init(place, start->line);
      else fail(start->line, "The field " + f.name + " needs one value.");
    }
    c_.frame = frame;
  }
}

void Compiler::starter(const Record &r) {
  begin(r.starter);
  c_.result = nothing();
  c_.scopes.emplace_back();
  c_.owner = &r;
  c_.line = r.source->line;
  const Procedure::Parameter object = startThis();
  startFields(r, {});
  emit(Op::Return, 0);
  finish();
  program_->procedures[r.starter].parameters = {object};
  program_->procedures[r.starter].name = r.name;
}

} // namespace mcu::translation

namespace mcu {

Compiled compile(std::string_view source, const Board &board, const Files &files) {
  constexpr std::size_t kMaxSource = 1024 * 1024, kMaxFiles = 100;
  try {
    std::size_t size = source.size();
    for (const auto &[name, text] : files) size += text.size();
    if (size >= kMaxSource || files.size() > kMaxFiles) fail(0, "The program is too long.");
    const std::unique_ptr<Source> parsed = parse(tokenize(source, board, files), board);
    const std::shared_ptr<Program> program = translation::Compiler(*parsed, board).run();
    for (const auto &[name, text] : files) program->files.push_back(name);
    return {program, {}};
  } catch (const Mistake &mistake) {
    Message message = mistake.message;
    if (const int file = message.line / kFileStep; file > 0) message.file = std::next(files.begin(), file - 1)->first;
    message.line %= kFileStep;
    return {nullptr, {message}};
  }
}

} // namespace mcu
