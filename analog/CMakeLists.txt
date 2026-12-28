# Analog engine. Standard library only: no Qt, and it does not know core.
add_library(analog STATIC src/channel_curve.cpp src/diode_curve.cpp src/linear.cpp src/part_types.cpp src/solver.cpp src/value_text.cpp)
target_include_directories(analog PUBLIC include)
target_compile_features(analog PUBLIC cxx_std_20)
enable_warnings(analog)
