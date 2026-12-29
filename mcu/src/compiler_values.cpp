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
  if (program_->code.size() >= kMaxCode) fail(line_, "The program is too long.");
  program_->code.push_back({op, form, count, value});
  program_->lines.push_back(line_);
  depth_ += effect;
  deepest_ = std::max(deepest_, depth_);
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
  number_ = number;
  program_->procedures[number].start = static_cast<std::uint32_t>(here());
  frame_ = largest_ = 0;
  depth_ = deepest_ = 0;
}

void Compiler::finish() {
  program_->procedures[number_].frame = (largest_ + 7) / 8 * 8;
  program_->procedures[number_].depth = static_cast<std::uint32_t>(deepest_) + 1;
}

std::uint32_t Compiler::reserveStatic(const Type *type) {
  align(program_->memory, 8);
  const std::uint32_t at = kFirstAddress + static_cast<std::uint32_t>(program_->memory.size());
  program_->memory.resize(program_->memory.size() + type->size());
  if (program_->memory.size() > kMaxStatic) fail(line_, "The variables of this program need more memory than the board has.");
  return at;
}

void Compiler::pushAddress(const Value &v, int line) {
  switch (v.where) {
  case Value::Where::Local: emit(Op::Local, 1, Form::None, static_cast<std::int32_t>(v.address)); break;
  case Value::Where::Static: emit(Op::Whole, 1, Form::None, static_cast<std::int32_t>(v.address)); break;
  case Value::Where::Member:
    emit(Op::LoadLocal, 1, Form::Address, static_cast<std::int32_t>(this_));
    if (v.address) emit(Op::Offset, 0, Form::None, static_cast<std::int32_t>(v.address));
    break;
  case Value::Where::Place: break;
  default: fail(line, "This has no place in the memory. Only a variable has one.");
  }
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
    if (keep) fail(line_, "Store a character of a String in a line of its own.");
    return library(Lib::SetCharacter, 3, false);
  }
  if (to.where == Value::Where::Place) return void(emit(keep ? Op::StoreKeep : Op::Store, keep ? -1 : -2, form));
  if (keep) emit(Op::Duplicate, 1);
  if (to.where == Value::Where::Member) {
    pushAddress(to, line_);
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
  if (to->kind == Type::Kind::Text && isLetters(from)) return library(Lib::FromText, 1, true);
  if (to->kind == Type::Kind::Text && from->isNumber()) {
    if (from->form == Form::Char) return library(Lib::FromCharacter, 1, true);
    fail(line, std::string(what) + " needs a String. Write String(...) around the number.");
  }
  if (to->kind == Type::Kind::Pointer && from->kind == Type::Kind::Pointer) {
    const auto bytes = [](const Type *t) { return t->of->kind == Type::Kind::Void || (t->of->kind == Type::Kind::Simple && sizeOf(t->of->form) == 1); };
    if (from->of == to->of || bytes(to) || from->of->kind == Type::Kind::Void) return;
    fail(line, std::string(what) + " needs a pointer to another type.");
  }
  if (to->kind == Type::Kind::Simple && to->form == Form::Bool && from->kind == Type::Kind::Pointer) return pushWhole(0), void(emit(Op::NotEqual, -1));
  if (isLetters(to) && from->kind == Type::Kind::Text) fail(line, std::string(what) + " needs a text of characters. Write .c_str() after the String.");
  if (to->kind == Type::Kind::Pointer && from->isWhole()) fail(line, std::string(what) + " needs " + shown(to) + ", but this is a number.");
  fail(line, std::string(what) + " needs " + shown(to) + ", but this is " + shown(from) + ".");
}

void Compiler::valueAs(const Expression &e, const Type *to, const char *what) {
  if (to->kind == Type::Kind::Pointer && isNull(e)) return pushWhole(0);
  convert(value(e), to, e.line, what);
}

void Compiler::test(const Expression &e) {
  const Type *t = value(e);
  if (t->isNumber() && isReal(t->form)) emit(Op::IsTrueD, 0);
  else if (!t->isNumber() && t->kind != Type::Kind::Pointer) fail(e.line, "A condition is needed here, but this is " + shown(t) + ".");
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

const Type *Compiler::binary(const Expression &e) {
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
    --depth_;
    pushWhole(both ? 0 : 1);
    jumpHere(end);
    return simple(Form::Bool);
  }
  const bool nullA = isNull(a) && a.kind == EKind::Name, nullB = isNull(b);
  const Type *left = nullA ? (pushWhole(0), letters()) : value(a);
  return operate(e.text, left, b, nullB, e.line);
}

const Type *Compiler::operate(const std::string &s, const Type *left, const Expression &b, bool nullB, int line) {
  if (left->kind == Type::Kind::Void) fail(line, "The left side of " + s + " gives no value.");
  if (left->kind == Type::Kind::Text) {
    asText(value(b), b.line);
    return texts(s, line);
  }
  if (left->kind == Type::Kind::Pointer) {
    const Type *right = nullB && (s == "==" || s == "!=") ? (pushWhole(0), left) : value(b);
    if (right->kind == Type::Kind::Text) { // "abc" + text: the left one is below
      emit(Op::Swap, 0);
      asText(left, line);
      emit(Op::Swap, 0);
      return texts(s, line);
    }
    if (right->isWhole() && (s == "+" || s == "-")) {
      if (isLetters(left)) {
        if (s == "+" && b.kind != EKind::Whole) fail(line, "A text and a number cannot be added. Write String(\"...\") + number");
      }
      if (s == "-") emit(Op::Negate, 0);
      emit(Op::Element, -1, Form::None, static_cast<std::int32_t>(std::max(1U, left->of->size())));
      return left;
    }
    if (right->kind == Type::Kind::Pointer) {
      if (isLetters(left) && isLetters(right) && s == "+") fail(line, "Two texts in quotes cannot be added. Write String(\"...\") + \"...\"");
      if (isLetters(left) && isLetters(right) && !nullB && (s == "==" || s == "!=")) fail(line, "This compares two addresses and not the texts. Use strcmp(a, b) == 0, or a String.");
      if (s == "-") {
        emit(Op::Subtract, -1);
        pushWhole(std::max(1U, left->of->size()));
        emit(Op::Divide, -1);
        return whole();
      }
      if (s == "==" || s == "!=" || s == "<" || s == ">" || s == "<=" || s == ">=") return calculate(s, Form::I64, line);
    }
    fail(line, s + " is not possible with " + shown(left) + " and " + shown(right) + ".");
  }
  if (!left->isNumber()) fail(line, s + " is not possible with " + shown(left) + ".");
  // The form of the right side decides what the left one becomes, but it comes later.
  const std::size_t place = emit(Op::Fit, 0, Form::I64); // does nothing until it is known
  const std::size_t second = emit(Op::Fit, 0, Form::I64);
  const Type *right = value(b);
  if (right->kind == Type::Kind::Text) {
    if (left->form != Form::Char) fail(line, "A number and a String cannot be added like this. Write String(number) + ...");
    emit(Op::Swap, 0);
    asText(left, line);
    emit(Op::Swap, 0);
    return texts(s, line);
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
  return calculate(s, f, line);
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
