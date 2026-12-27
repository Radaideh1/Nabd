# Project files. Depends on core only: never link Qt here.
# Header-only until save and load arrive in M4.
add_library(io INTERFACE)
target_include_directories(io INTERFACE include)
target_link_libraries(io INTERFACE core)
