// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "mcu/program.h"

#include <cstdint>
#include <string>
#include <vector>

namespace mcu {

// How a value lies in the memory. On the stack every whole number has 64 bits
// and the value that its type gives it, and every other one is a double.
enum class Form : std::uint8_t { Bool, Char, I8, U8, I16, U16, I32, U32, I64, U64, F32, F64, Address, Text, None };

inline std::uint32_t sizeOf(Form f) {
  switch (f) {
  case Form::Bool:
  case Form::Char:
  case Form::I8:
  case Form::U8: return 1;
  case Form::I16:
  case Form::U16: return 2;
  case Form::I64:
  case Form::U64:
  case Form::F64: return 8;
  case Form::None: return 0;
  default: return 4;
  }
}
inline bool isReal(Form f) { return f == Form::F32 || f == Form::F64; }

// Addresses below kFirstAddress are never valid, so that a forgotten pointer is
// noticed. Texts made while the program runs are not in the memory: their address
// has the highest bit, then the number of the text and the place in it. So a
// String is the same as the address of its first character.
inline constexpr std::uint32_t kFirstAddress = 0x1000, kStackBytes = 8192, kMaxStatic = 256 * 1024;
// A value for a function is its number, which is below kFirstAddress. That of one with
// variables in its [ ] is the address of a closure: the number, then the variables.
inline constexpr std::uint32_t kClosureHead = 8;
inline constexpr std::uint32_t kTextBit = 0x80000000u, kTextShift = 12, kMaxText = (1u << kTextShift) - 1;

enum class Op : std::uint8_t {
  Whole,      // push `value`
  Constant,   // push constants[value]
  Local,      // push the address `value` in the frame of the function
  Load,       // address -> value, with `form`
  LoadLocal, LoadStatic, // the same for the address `value`
  Store,      // address, value ->
  StoreKeep,  // address, value -> value
  StoreLocal, StoreStatic, // value ->
  Copy,       // to, from ->      `value` bytes
  Clear,      // address ->       `value` bytes
  Duplicate, Drop,
  Swap,
  Offset,     // address -> address + value
  Element,    // address, index -> address + index * value
  Bound,      // index -> index; must be below `value`
  Add, Subtract, Multiply, Divide, Modulo, And, Or, Xor, Left, Right, Negate, Invert,
  DivideU, ModuloU, RightU, // of 64 bits without a sign
  Fit,        // to the range of `form`
  Equal, NotEqual, Less, LessEqual, LessU, LessEqualU,
  Not,
  AddD, SubtractD, MultiplyD, DivideD, NegateD,
  EqualD, NotEqualD, LessD, LessEqualD,
  Single,     // rounds to a float
  ToReal, ToRealU, ToWhole, // the last one with `form`
  IsTrueD,
  Jump, JumpIfZero, JumpIfNot, // the last: not zero
  Call,       // function `value`
  CallValue,  // function, `count` values -> result; the function is a number or the address of a closure
  CallVirtual, // object, values -> result; `value`: how many values, and 256 times where the class is in the object; `count`: which function
  Return,     // with a value on the stack or without
  Library,    // function `value` of the library
  Woke,       // after a deep sleep: gives the variables of RTC_DATA_ATTR back
  Repeat,     // after each loop()
};

struct Instruction {
  Op op;
  Form form = Form::None;
  std::uint16_t count = 0; // of the values that a library function gets
  std::int32_t value = 0;
};

struct Procedure {
  std::string name = {};
  std::uint32_t start = 0; // instruction
  struct Parameter {
    std::uint32_t offset; // in the frame
    Form form;            // None: a structure of `bytes`
    std::uint32_t bytes;
  };
  std::vector<Parameter> parameters = {};
  std::uint32_t frame = 0; // bytes
  std::uint32_t depth = 0; // of the stack of values
};

union Cell {
  std::int64_t whole;
  double real;
};

// The number of a line also says in which file it is: 0 is the main one.
constexpr int kFileStep = 1 << 20;

struct Program {
  std::vector<Instruction> code = {};
  std::vector<int> lines = {}; // for each instruction, see kFileStep
  std::vector<std::string> files = {}; // names of the files after the main one
  std::vector<Cell> constants = {};
  std::vector<Procedure> procedures = {}; // number 0 is where it begins
  std::vector<std::pair<std::uint32_t, std::uint32_t>> kept = {}; // address and bytes of the variables of RTC_DATA_ATTR
  std::vector<std::uint8_t> memory = {};  // from kFirstAddress on, at the start
  std::uint32_t firstText = 0;       // addresses from here on cannot be changed
  std::vector<std::string> kinds = {};    // of the values for printf()
  std::vector<std::vector<std::uint32_t>> classes = {}; // the virtual functions of each class with some; number 0 is none
};

} // namespace mcu
