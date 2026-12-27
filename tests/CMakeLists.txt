include(FetchContent)
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG 08092139210881f01a34e60c5f2fd6afa0ea4024 # v3.16.1
  SYSTEM)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")
include(Catch)

add_executable(unit_tests
  api_test.cpp
  circuits_test.cpp
  gates_test.cpp
  logic_test.cpp
  random_test.cpp
  timing_test.cpp
  version_test.cpp)
target_link_libraries(unit_tests PRIVATE core io Catch2::Catch2WithMain)
target_compile_definitions(unit_tests PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
enable_warnings(unit_tests)
catch_discover_tests(unit_tests)

# Opens the main window without a screen, to catch a broken Qt setup.
if(BUILD_APP)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
  add_executable(app_smoke_test app_smoke_test.cpp)
  target_link_libraries(app_smoke_test PRIVATE app_ui)
  enable_warnings(app_smoke_test)
  add_test(NAME app_smoke_test COMMAND app_smoke_test)
  set_tests_properties(app_smoke_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  if(WIN32)
    set_tests_properties(app_smoke_test PROPERTIES ENVIRONMENT_MODIFICATION
      "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
  endif()
endif()
