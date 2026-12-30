// SPDX-License-Identifier: GPL-3.0-or-later
#include "library.h"

#include <algorithm>
#include <map>

namespace mcu {
namespace {

constexpr LibraryFunction kFunctions[] = {
    {"pinMode", Lib::PinMode, 'v', "ii", 1000},
    {"__servo", Lib::Servo, 'b', "iii", 1000},
    {"__wireBegin", Lib::WireBegin, 'b', "iii", 50'000},
    {"__wireExchange", Lib::WireExchange, 'i', "iiipipii"},
    {"__spiBegin", Lib::SpiBegin, 'b', "iiii", 10'000},
    {"__spiEnd", Lib::SpiEnd, 'v', "i", 1000},
    {"__spiExchange", Lib::SpiExchange, 'v', "iiiippi"},
    {"__spiRepeat", Lib::SpiRepeat, 'v', "iiiipiu"},
    {"__flashOpen", Lib::FlashOpen, 'b', "sb", 100'000},
    {"__flashPut", Lib::FlashPut, 'b', "ssipu", 300'000},
    {"__flashGet", Lib::FlashGet, 'i', "ssipu", 20'000},
    {"__flashType", Lib::FlashType, 'i', "ss", 20'000},
    {"__flashRemove", Lib::FlashRemove, 'b', "ss", 300'000},
    {"__flashFree", Lib::FlashFree, 'u', "", 20'000},
    {"__lights", Lib::Lights, 'v', "ipu", 2000},
    {"__remark", Lib::Remark, 'v', "S"},
    {"__net", Lib::Net, 'l', "i|ll", 1500},
    {"__sleepTimer", Lib::SleepTimer, 'v', "l", 1000},
    {"__sleepPin", Lib::SleepPin, 'v', "ii", 1000},
    {"__sleepStart", Lib::SleepStart, 'v', "i", 1000},
    {"__sleepDone", Lib::SleepDone, 'v', "i", 1000},
    {"__sleepCause", Lib::SleepCause, 'i', "", 1000},
    {"__netText", Lib::NetText, 'l', "iSS", 3000},
    {"__netString", Lib::NetString, 'S', "il", 3000},
    {"__netSend", Lib::NetSend, 'i', "ipu", 20'000},
    {"__netRead", Lib::NetRead, 'i', "ipub", 2000},
    {"__netFrame", Lib::NetFrame, 'b', "ppu", 20'000},
    {"__netTake", Lib::NetTake, 'i', "ppp", 2000},
    {"__uartBegin", Lib::UartBegin, 'b', "iuuii", 50'000},
    {"__uartEnd", Lib::UartEnd, 'v', "i", 1000},
    {"__uartWrite", Lib::UartWrite, 'v', "ii"},
    {"__uartCount", Lib::UartCount, 'i', "i"},
    {"__uartRead", Lib::UartRead, 'i', "ib"},
    {"__uartWait", Lib::UartWait, 'b', "iu"},
    {"__uartFlush", Lib::UartFlush, 'v', "i"},
    {"__uartSize", Lib::UartSize, 'v', "iu"},
    {"__taskCreate", Lib::TaskCreate, 'b', "Fsupupi", 20'000},
    {"__taskChange", Lib::TaskChange, 'v', "pii", 1000},
    {"__taskInfo", Lib::TaskInfo, 'u', "pi"},
    {"__taskName", Lib::TaskName, 's', "p"},
    {"__taskDelay", Lib::TaskDelay, 'v', "u"},
    {"__critical", Lib::Critical, 'v', "b", 100},
    {"__notify", Lib::Notify, 'b', "pui", 1000},
    {"__notifyTake", Lib::NotifyTake, 'u', "bu"},
    {"__notifyWait", Lib::NotifyWait, 'b', "uupu"},
    {"__queueCreate", Lib::QueueCreate, 'P', "uuiu", 5000},
    {"__queueDelete", Lib::QueueDelete, 'v', "p", 1000},
    {"__queuePut", Lib::QueuePut, 'b', "ppiu", 900},
    {"__queueTake", Lib::QueueTake, 'b', "ppiu", 900},
    {"__queueInfo", Lib::QueueInfo, 'u', "pi"},
    {"__alarm", Lib::Alarm, 'i', "iFplb|l", 1000},
    {"__alarmStop", Lib::AlarmStop, 'v', "i", 1000},
    {"__alarmDelete", Lib::AlarmDelete, 'v', "i", 1000},
    {"__nanoseconds", Lib::Nanoseconds, 'l', ""},
    {"attachInterruptArg", Lib::AttachInterruptArg, 'v', "iFpi", 1000},
    {"touchRead", Lib::TouchRead, 'u', "i", 100'000},
    {"digitalWrite", Lib::DigitalWrite, 'v', "ii"},
    {"digitalRead", Lib::DigitalRead, 'i', "i"},
    {"analogRead", Lib::AnalogRead, 'i', "i", 60'000},
    {"analogReadMilliVolts", Lib::AnalogReadMilliVolts, 'u', "i", 60'000},
    {"analogWrite", Lib::AnalogWrite, 'v', "ii", 1000},
    {"analogWriteResolution", Lib::AnalogWriteResolution, 'v', "i|i"},
    {"analogWriteFrequency", Lib::AnalogWriteFrequency, 'v', "u|u"},
    {"analogReadResolution", Lib::AnalogReadResolution, 'v', "i"},
    {"analogSetAttenuation", Lib::Yield, 'v', "i"},
    {"dacWrite", Lib::DacWrite, 'v', "ii", 1000},
    {"rgbLedWrite", Lib::ColorWrite, 'v', "iiii", 60'000},
    {"neopixelWrite", Lib::ColorWrite, 'v', "iiii", 60'000},
    {"ledcSetup", Lib::LedcSetup, 'd', "iui", 1000},
    {"ledcAttachPin", Lib::LedcAttachPin, 'v', "ii", 1000},
    {"ledcAttach", Lib::LedcAttach, 'b', "iui", 1000},
    {"ledcWrite", Lib::LedcWrite, 'v', "iu", 500},
    {"ledcDetachPin", Lib::LedcDetach, 'v', "i"},
    {"ledcDetach", Lib::LedcDetach, 'v', "i"},
    {"ledcWriteTone", Lib::LedcWriteTone, 'd', "iu", 1000},
    {"tone", Lib::Tone, 'v', "iu|u", 1000},
    {"noTone", Lib::NoTone, 'v', "i", 1000},
    {"delay", Lib::Delay, 'v', "u"},
    {"delayMicroseconds", Lib::DelayMicroseconds, 'v', "u"},
    {"yield", Lib::Yield, 'v', "", 1000},
    {"millis", Lib::Millis, 'u', ""},
    {"micros", Lib::Micros, 'u', ""},
    {"pulseIn", Lib::PulseIn, 'u', "ii|u"},
    {"pulseInLong", Lib::PulseIn, 'u', "ii|u"},
    {"attachInterrupt", Lib::AttachInterrupt, 'v', "ifi", 1000},
    {"detachInterrupt", Lib::DetachInterrupt, 'v', "i", 1000},
    {"noInterrupts", Lib::NoInterrupts, 'v', ""},
    {"interrupts", Lib::Interrupts, 'v', ""},
    {"randomSeed", Lib::RandomSeed, 'v', "u"},
    {"map", Lib::Map, 'i', "iiiii"},
    {"bit", Lib::Bit, 'u', "i", 20},
    {"bitRead", Lib::BitRead, 'i', "ui", 20},
    {"lowByte", Lib::LowByte, 'i', "u", 20},
    {"highByte", Lib::HighByte, 'i', "u", 20},
    {"pow", Lib::Power, 'd', "dd", 1000},
    {"sqrt", Lib::Root, 'd', "d"},
    {"sin", Lib::Sine, 'd', "d", 500},
    {"cos", Lib::Cosine, 'd', "d", 500},
    {"tan", Lib::Tangent, 'd', "d", 500},
    {"asin", Lib::ArcSine, 'd', "d", 500},
    {"acos", Lib::ArcCosine, 'd', "d", 500},
    {"atan", Lib::ArcTangent, 'd', "d", 500},
    {"atan2", Lib::ArcTangent2, 'd', "dd", 500},
    {"exp", Lib::Exponential, 'd', "d", 500},
    {"log", Lib::Logarithm, 'd', "d", 500},
    {"log10", Lib::Logarithm10, 'd', "d", 500},
    {"floor", Lib::Floor, 'd', "d", 50},
    {"ceil", Lib::Ceiling, 'd', "d", 50},
    {"trunc", Lib::Truncate, 'd', "d", 50},
    {"fmod", Lib::Remainder, 'd', "dd"},
    {"hypot", Lib::Hypotenuse, 'd', "dd"},
    {"fabs", Lib::AbsReal, 'd', "d", 20},
    {"fmin", Lib::MinReal, 'd', "dd", 20},
    {"fmax", Lib::MaxReal, 'd', "dd", 20},
    {"isnan", Lib::IsNan, 'b', "d", 20},
    {"isinf", Lib::IsInfinite, 'b', "d", 20},
    {"isDigit", Lib::IsDigit, 'b', "i", 20},
    {"isdigit", Lib::IsDigit, 'b', "i", 20},
    {"isAlpha", Lib::IsLetter, 'b', "i", 20},
    {"isalpha", Lib::IsLetter, 'b', "i", 20},
    {"isAlphaNumeric", Lib::IsLetterOrDigit, 'b', "i", 20},
    {"isalnum", Lib::IsLetterOrDigit, 'b', "i", 20},
    {"isSpace", Lib::IsSpace, 'b', "i", 20},
    {"isspace", Lib::IsSpace, 'b', "i", 20},
    {"isWhitespace", Lib::IsSpace, 'b', "i", 20},
    {"isUpperCase", Lib::IsUpper, 'b', "i", 20},
    {"isupper", Lib::IsUpper, 'b', "i", 20},
    {"isLowerCase", Lib::IsLower, 'b', "i", 20},
    {"islower", Lib::IsLower, 'b', "i", 20},
    {"isPunct", Lib::IsPunctuation, 'b', "i", 20},
    {"isHexadecimalDigit", Lib::IsHexDigit, 'b', "i", 20},
    {"toupper", Lib::ToUpper, 'i', "i", 20},
    {"toUpperCase", Lib::ToUpper, 'i', "i", 20},
    {"tolower", Lib::ToLower, 'i', "i", 20},
    {"toLowerCase", Lib::ToLower, 'i', "i", 20},
    {"strlen", Lib::TextLength, 'u', "s"},
    {"strcmp", Lib::TextCompare, 'i', "ss"},
    {"strncmp", Lib::TextCompareN, 'i', "ssu"},
    {"strcpy", Lib::TextCopy, 'p', "ps"},
    {"strncpy", Lib::TextCopyN, 'p', "psu"},
    {"strcat", Lib::TextAppend, 'p', "ps"},
    {"atoi", Lib::TextToInt, 'i', "s"},
    {"atol", Lib::TextToInt, 'i', "s"},
    {"atof", Lib::TextToFloat, 'd', "s"},
    {"memset", Lib::MemorySet, 'p', "piu"},
    {"memcpy", Lib::MemoryCopy, 'p', "ppu"},
    {"memmove", Lib::MemoryCopy, 'p', "ppu"},
    {"printf", Lib::PrintFormat, 'i', "s*", 2000},
    {"sprintf", Lib::FormatTo, 'i', "ps*", 2000},
    {"snprintf", Lib::FormatToN, 'i', "pus*", 2000},
    {"malloc", Lib::Allocate, 'P', "u", 1000},
    {"calloc", Lib::AllocateClear, 'P', "uu", 1000},
    {"realloc", Lib::Reallocate, 'P', "pu", 1000},
    {"free", Lib::Delete, 'v', "p", 1000},
    {"__storage", Lib::Storage, 'P', "uu", 1000}, // for std::vector, which nobody has to give back
    {"__checkIndex", Lib::CheckIndex, 'v', "iis", 40},
    {"__fail", Lib::Fail, 'v', "S"},
    {"__format", Lib::FormatText, 'S', "s*", 2000},
};

constexpr LibraryFunction kSerial[] = {
    {"begin", Lib::SerialBegin, 'v', "u|ii", 1000},
    {"end", Lib::SerialEnd, 'v', ""},
    {"available", Lib::SerialAvailable, 'i', ""},
    {"read", Lib::SerialRead, 'i', ""},
    {"peek", Lib::SerialPeek, 'i', ""},
    {"write", Lib::SerialWrite, 'u', "i"},
    {"writeMany", Lib::SerialWriteMany, 'u', "pu"}, // write() with two values
    {"flush", Lib::SerialFlush, 'v', ""},
    {"readString", Lib::SerialReadString, 'S', ""},
    {"readStringUntil", Lib::SerialReadUntil, 'S', "c"},
    {"parseInt", Lib::SerialParseInt, 'i', ""},
    {"parseFloat", Lib::SerialParseFloat, 'd', ""},
    {"setTimeout", Lib::SerialTimeout, 'v', "u"},
    {"printf", Lib::PrintFormat, 'i', "s*", 2000},
};

constexpr LibraryFunction kMethods[] = {
    {"length", Lib::Length, 'u', "S", 50},
    {"charAt", Lib::CharacterAt, 'c', "Su", 50},
    {"substring", Lib::Part, 'S', "Su|u"},
    {"toInt", Lib::ToInt, 'i', "S"},
    {"toFloat", Lib::ToFloat, 'd', "S"},
    {"toDouble", Lib::ToFloat, 'd', "S"},
    {"equals", Lib::Equals, 'b', "SS"},
    {"equalsIgnoreCase", Lib::EqualsIgnoreCase, 'b', "SS"},
    {"compareTo", Lib::OrderText, 'i', "SS"},
    {"startsWith", Lib::StartsWith, 'b', "SS|u"},
    {"endsWith", Lib::EndsWith, 'b', "SS"},
    {"toCharArray", Lib::ToCharArray, 'v', "Spu"},
    {"setCharAt", Lib::SetCharacter, 'v', "Ruc"},
    {"toUpperCase", Lib::MakeUpper, 'v', "R"},
    {"toLowerCase", Lib::MakeLower, 'v', "R"},
    {"trim", Lib::Trim, 'v', "R"},
    {"replace", Lib::Replace, 'v', "RSS"},
    {"remove", Lib::Remove, 'v', "Ru|u"},
    {"reserve", Lib::Reserve, 'b', "Ru"},
};

constexpr LibraryFunction kEsp[] = {
    {"restart", Lib::Restart, 'v', ""},
    {"getFreeHeap", Lib::FreeHeap, 'u', ""},
};

constexpr Constant kConstants[] = {
    {"HIGH", 1}, {"LOW", 0}, {"true", 1}, {"false", 0}, {"INPUT", 1}, {"OUTPUT", 3}, {"INPUT_PULLUP", 5}, {"INPUT_PULLDOWN", 9},
    {"RISING", 1}, {"FALLING", 2}, {"CHANGE", 3}, {"ONLOW", 4}, {"ONHIGH", 5}, {"DEC", 10}, {"HEX", 16}, {"OCT", 8}, {"BIN", 2},
    {"LSBFIRST", 0}, {"MSBFIRST", 1},
    {"SERIAL_5N1", 0x8000010}, {"SERIAL_6N1", 0x8000014}, {"SERIAL_7N1", 0x8000018}, {"SERIAL_8N1", 0x800001c}, {"SERIAL_5N2", 0x8000030}, {"SERIAL_6N2", 0x8000034}, {"SERIAL_7N2", 0x8000038}, {"SERIAL_8N2", 0x800003c},
    {"SERIAL_5E1", 0x8000012}, {"SERIAL_6E1", 0x8000016}, {"SERIAL_7E1", 0x800001a}, {"SERIAL_8E1", 0x800001e}, {"SERIAL_5E2", 0x8000032}, {"SERIAL_6E2", 0x8000036}, {"SERIAL_7E2", 0x800003a}, {"SERIAL_8E2", 0x800003e},
    {"SERIAL_5O1", 0x8000013}, {"SERIAL_6O1", 0x8000017}, {"SERIAL_7O1", 0x800001b}, {"SERIAL_8O1", 0x800001f}, {"SERIAL_5O2", 0x8000033}, {"SERIAL_6O2", 0x8000037}, {"SERIAL_7O2", 0x800003b}, {"SERIAL_8O2", 0x800003f},
    {"ADC_0db", 0}, {"ADC_2_5db", 1}, {"ADC_6db", 2}, {"ADC_11db", 3},
    {"INT8_MIN", -128}, {"INT8_MAX", 127}, {"UINT8_MAX", 255}, {"INT16_MIN", -32768}, {"INT16_MAX", 32767}, {"UINT16_MAX", 65535},
    {"INT32_MIN", INT32_MIN}, {"INT32_MAX", INT32_MAX}, {"INT_MIN", INT32_MIN}, {"INT_MAX", INT32_MAX}, {"LONG_MIN", INT32_MIN}, {"LONG_MAX", INT32_MAX},
    {"UINT32_MAX", UINT32_MAX}, {"UINT_MAX", UINT32_MAX}, {"ULONG_MAX", UINT32_MAX}, {"RAND_MAX", INT32_MAX},
};

template <typename List> auto find(const List &list, std::string_view name) -> decltype(std::begin(list)) {
  const auto it = std::find_if(std::begin(list), std::end(list), [name](const auto &entry) { return entry.name == name; });
  return it == std::end(list) ? nullptr : it;
}

} // namespace

const LibraryFunction *findFunction(std::string_view name) { return find(kFunctions, name); }
const LibraryFunction *findSerial(std::string_view name) { return find(kSerial, name); }
const LibraryFunction *findMethod(std::string_view name) { return find(kMethods, name); }
const LibraryFunction *findEsp(std::string_view name) { return find(kEsp, name); }
const Constant *findConstant(std::string_view name) { return find(kConstants, name); }

std::int32_t timeOf(Lib id) {
  static const std::vector<std::int32_t> all = [] {
    std::vector<std::int32_t> times(static_cast<std::size_t>(Lib::FreeHeap) + 1, 200);
    const auto take = [&times](const auto &list) {
      for (const LibraryFunction &f : list) times[static_cast<std::size_t>(f.id)] = f.nanoseconds;
    };
    take(kFunctions), take(kSerial), take(kMethods), take(kEsp);
    for (const Lib id2 : {Lib::AbsWhole, Lib::MinWhole, Lib::MaxWhole, Lib::Round, Lib::BitSet, Lib::Random}) times[static_cast<std::size_t>(id2)] = 40;
    return times;
  }();
  return all[static_cast<std::size_t>(id)];
}

} // namespace mcu
