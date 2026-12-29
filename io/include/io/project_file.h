// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "io/document.h"

#include <stdexcept>
#include <string>
#include <string_view>

namespace io {

// Value of the "formatVersion" field. Raise it when older programs could no
// longer read a new file correctly, and keep reading the older versions.
// Version 2 added analog parts with "values".
// Version 3 added programs with several files; a project without one is still
// written as version 2, which older programs can read.
// Version 4 added parts that keep something, with "memory" in Base64. In the same
// way a project without them stays version 2 or 3.
// Version 5 added parts of the network, with "texts", in the same way.
inline constexpr int kFormatVersion = 5;

// Longest component name that is accepted, in bytes of UTF-8.
inline constexpr std::size_t kMaxLabelBytes = 400;
// Longest program of a board and longest path of its file, in bytes.
inline constexpr std::size_t kMaxCodeBytes = 512 * 1024, kMaxCodeFileBytes = 4096;
inline constexpr std::size_t kMaxMoreCode = 64; // other files of one program
// What one part can keep.
inline constexpr std::size_t kMaxMemoryBytes = 1024 * 1024;
// Whether a part keeps something in a project: a board, an EEPROM, an SD card ...
bool keepsMemory(std::string_view type);
// A name like "motor.h" or "src/motor.cpp" that stays in the folder of the program.
bool isCodeName(std::string_view name);

// The text is not a usable project. what() can be shown to the user.
class LoadError : public std::runtime_error {
  using std::runtime_error::runtime_error;
};

std::string toJson(const Document &doc);

// Gives back exactly the document that was saved. Throws LoadError for
// anything else than a complete project whose circuit can be simulated.
// Whether wires still fit the symbols is for the caller to check, because
// their shapes are not known here.
Document fromJson(std::string_view text, const core::Registry &registry);

} // namespace io
