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
inline constexpr int kFormatVersion = 3;

// Longest component name that is accepted, in bytes of UTF-8.
inline constexpr std::size_t kMaxLabelBytes = 400;
// Longest program of a board and longest path of its file, in bytes.
inline constexpr std::size_t kMaxCodeBytes = 512 * 1024, kMaxCodeFileBytes = 4096;
inline constexpr std::size_t kMaxMoreCode = 64; // other files of one program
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
