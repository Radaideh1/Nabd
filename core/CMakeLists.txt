# Simulation engine. Standard library only: never link Qt here.
add_library(core STATIC
  src/basic_components.cpp
  src/block_components.cpp
  src/chips.cpp
  src/event_queue.cpp
  src/netlist.cpp
  src/registry.cpp
  src/sequential_components.cpp
  src/simulator.cpp
  src/version.cpp)
target_include_directories(core PUBLIC include)
target_compile_features(core PUBLIC cxx_std_20)
target_compile_definitions(core PRIVATE CORE_VERSION="${PROJECT_VERSION}")
enable_warnings(core)
