// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "code.h"

#include <string_view>

namespace mcu {

// What a program can call. The compiler knows only this table, the machine does the work.
enum class Lib : std::uint16_t {
  PinMode, DigitalWrite, DigitalRead, AnalogRead, AnalogReadMilliVolts, AnalogWrite, AnalogWriteResolution, AnalogWriteFrequency, AnalogReadResolution,
  DacWrite, ColorWrite, LedcSetup, LedcAttachPin, LedcAttach, LedcWrite, LedcDetach, LedcWriteTone, Tone, NoTone, Servo, // what ESP32Servo.h is made of
  Delay, DelayMicroseconds, Yield, Millis, Micros, PulseIn, AttachInterrupt, DetachInterrupt, NoInterrupts, Interrupts,
  Random, RandomSeed, Map, Bit, BitRead, BitSet, LowByte, HighByte,
  Power, Root, Sine, Cosine, Tangent, ArcSine, ArcCosine, ArcTangent, ArcTangent2, Exponential, Logarithm, Logarithm10, Floor, Ceiling, Round, Truncate, Remainder, Hypotenuse, IsNan, IsInfinite,
  AbsWhole, AbsReal, MinWhole, MaxWhole, MinReal, MaxReal,
  IsDigit, IsLetter, IsLetterOrDigit, IsSpace, IsUpper, IsLower, IsPunctuation, IsHexDigit, ToUpper, ToLower,
  TextLength, TextCompare, TextCompareN, TextCopy, TextCopyN, TextAppend, TextToInt, TextToFloat, MemorySet, MemoryCopy,
  TaskCreate, TaskChange, TaskInfo, TaskName, TaskDelay, Critical, Notify, NotifyTake, NotifyWait, QueueCreate, QueueDelete, QueuePut, QueueTake, QueueInfo, // __tasks.h
  Alarm, AlarmStop, AlarmDelete, Nanoseconds, AttachInterruptArg, TouchRead,
  SerialBegin, SerialEnd, SerialAvailable, SerialRead, SerialPeek, SerialWrite, SerialWriteMany, SerialFlush, SerialReady, SerialReadString, SerialReadUntil, SerialParseInt, SerialParseFloat, SerialTimeout,
  PrintWhole, PrintReal, PrintText, PrintCharacter, PrintLine, PrintFormat, FormatTo, FormatToN, FormatText,
  // Of String. They start with the String, or with its address if they change it.
  Join, SameText, OrderText, FromWhole, FromReal, FromCharacter, FromText,
  Length, CharacterAt, Part, IndexOf, IndexOfCharacter, LastIndexOf, LastIndexOfCharacter, ToInt, ToFloat, Equals, EqualsIgnoreCase, StartsWith, EndsWith, ToCharArray,
  SetCharacter, MakeUpper, MakeLower, Trim, Replace, Remove, Reserve,
  WireBegin, WireExchange, // what Wire.h is made of
  SpiBegin, SpiEnd, SpiExchange, SpiRepeat, // SPI.h
  Lights, // colours for WS2812B
  UartBegin, UartEnd, UartWrite, UartCount, UartRead, UartWait, UartFlush, UartSize, // HardwareSerial.h
  FlashOpen, FlashPut, FlashGet, FlashType, FlashRemove, FlashFree, // Preferences.h and EEPROM.h
  Remark,
  Net, NetText, NetString, NetSend, NetRead, NetFrame, NetTake, // __net.h
  New, Delete, Allocate, AllocateClear, Reallocate, Storage, Closure, CheckIndex, Fail, // memory while the program runs
  SleepTimer, SleepPin, SleepStart, SleepDone, SleepCause, // esp_sleep.h
  Restart, FreeHeap, // the last one
};

// Kinds in `parameters`: i int, u unsigned, l long long, d double, b bool, c character, s const char*,
// S String, p pointer to something, f function without values, F one with a void *, R address of a String that is changed.
// Those after a | can be left out: 0 is given then. A * at the end: any more values.
struct LibraryFunction {
  std::string_view name = {};
  Lib id;
  char result; // the same letters, v for nothing, P for void *
  std::string_view parameters = {};
  std::int32_t nanoseconds = 200; // that it takes
};

const LibraryFunction *findFunction(std::string_view name);
const LibraryFunction *findSerial(std::string_view name); // Serial.name()
const LibraryFunction *findMethod(std::string_view name); // of a String
const LibraryFunction *findEsp(std::string_view name);    // ESP.name()
std::int32_t timeOf(Lib id);
const Constant *findConstant(std::string_view name);

} // namespace mcu
