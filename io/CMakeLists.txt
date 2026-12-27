# Document model and project files. Depends on core only: never link Qt here.
add_library(io STATIC src/circuit.cpp)
target_include_directories(io PUBLIC include)
target_link_libraries(io PUBLIC core)
enable_warnings(io)
