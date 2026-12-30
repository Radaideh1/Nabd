# Runs Arduino programs. Standard library only: no Qt, and it knows neither
# core nor analog. io brings it together with them.

# The libraries that programs can include are files of their own in arduino/.
# They become texts of the program here, so that it needs no files at run time.
file(GLOB_RECURSE arduino_files CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/arduino" "${CMAKE_CURRENT_SOURCE_DIR}/arduino/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/arduino/*.hpp")
set(entries "")
foreach(name IN LISTS arduino_files)
  set(file "${CMAKE_CURRENT_SOURCE_DIR}/arduino/${name}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
  file(READ "${file}" text)
  string(REPLACE "\r\n" "\n" text "${text}")
  # A compiler can limit the length of one text, so it is written in parts.
  string(LENGTH "${text}" length)
  string(APPEND entries "    {\"${name}\",\n")
  set(at 0)
  while(at LESS length)
    string(SUBSTRING "${text}" ${at} 8000 part)
    string(APPEND entries "R\"_____(${part})_____\"\n")
    math(EXPR at "${at} + 8000")
  endwhile()
  string(APPEND entries "},\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/arduino_sources.h" CONTENT "#pragma once
#include <string_view>
namespace mcu {
struct ArduinoSource {
  std::string_view name, text;
};
inline constexpr ArduinoSource kArduinoSources[] = {
@entries@};
}
" @ONLY)

add_library(mcu STATIC src/arduino.cpp src/board.cpp src/compiler.cpp src/compiler_calls.cpp src/compiler_expressions.cpp src/compiler_names.cpp src/compiler_statements.cpp src/compiler_values.cpp src/flash.cpp src/format.cpp src/lexer.cpp src/library.cpp src/machine.cpp src/parser.cpp src/talk.cpp src/tree.cpp src/uart.cpp)
target_include_directories(mcu PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(mcu PUBLIC cxx_std_20)
enable_warnings(mcu)
