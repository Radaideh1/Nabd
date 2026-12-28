# Runs Arduino programs. Standard library only: no Qt, and it knows neither
# core nor analog. io brings it together with them.
add_library(mcu STATIC src/board.cpp src/compiler.cpp src/format.cpp src/lexer.cpp src/library.cpp src/machine.cpp src/parser.cpp)
target_include_directories(mcu PUBLIC include)
target_compile_features(mcu PUBLIC cxx_std_20)
enable_warnings(mcu)
