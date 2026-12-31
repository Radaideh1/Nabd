# Analog engine. Standard library only: no Qt, and it does not know core.
add_library(analog STATIC src/blocks.cpp src/board_types.cpp src/channel_curve.cpp src/chip_types.cpp src/device_types.cpp src/diode_curve.cpp src/linear.cpp src/motor_types.cpp src/network_types.cpp src/output_types.cpp src/part_types.cpp src/power_types.cpp src/sensor_types.cpp src/solver.cpp src/thyristor_types.cpp src/value_text.cpp)
target_include_directories(analog PUBLIC include)
target_compile_features(analog PUBLIC cxx_std_20)
enable_warnings(analog)
