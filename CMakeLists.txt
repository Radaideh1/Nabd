cmake_minimum_required(VERSION 3.25)

# The product name lives here and nowhere else in the code.
# It reaches C++ through the generated header app_info.h.
set(APP_DISPLAY_NAME "NabdCircuit")

project(${APP_DISPLAY_NAME} VERSION 0.1.0 LANGUAGES CXX)

option(BUILD_APP "Build the Qt user interface" ON)
option(WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/Warnings.cmake)
include(CTest)

add_subdirectory(core)
add_subdirectory(analog)
add_subdirectory(mcu)
add_subdirectory(devices)
add_subdirectory(net)
add_subdirectory(io)
if(BUILD_APP)
  add_subdirectory(app)
endif()
if(BUILD_TESTING)
  add_subdirectory(tests)
  add_subdirectory(bench)
endif()
