# Simulation engine. Standard library only: never link Qt here.
add_library(core STATIC src/version.cpp)
target_include_directories(core PUBLIC include)
target_compile_features(core PUBLIC cxx_std_20)
target_compile_definitions(core PRIVATE CORE_VERSION="${PROJECT_VERSION}")
enable_warnings(core)
