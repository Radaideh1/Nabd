include(FetchContent)
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG 08092139210881f01a34e60c5f2fd6afa0ea4024 # v3.16.1
  SYSTEM)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")
include(Catch)

add_executable(unit_tests
  analog_diode_test.cpp linear_test.cpp
  analog_test.cpp
  analog_time_test.cpp
  analog_transistor_test.cpp
  api_test.cpp
  analog_pulse_test.cpp
  blocks_test.cpp
  boards_test.cpp
  bench.h
  board.h
  chips_cmos_test.cpp
  chips_test.cpp
  chips_ttl_test.cpp
  chips_unknown_test.cpp
  analog_round2_test.cpp
  analog_parts_test.cpp
  analog_power_test.cpp
  bridge_test.cpp
  buses_test.cpp
  circuit_test.cpp
  circuits_test.cpp
  devices_test.cpp
  uart_test.cpp
  displays_test.cpp lamps_test.cpp colours_test.cpp strips_test.cpp
  gates_test.cpp gauge_test.cpp
  instruments_test.cpp
  logic_test.cpp
  mcu_board_test.cpp mcu_class_test.cpp
  mcu_errors_test.cpp mcu_files_test.cpp mcu_tasks_test.cpp
  mcu_language_test.cpp
  mcu_values_test.cpp memory_test.cpp clocks_test.cpp storage_test.cpp
  motors_test.cpp net_test.cpp net_servers_test.cpp wifi_test.cpp network_programs_test.cpp lab.h
  movement_test.cpp
  project_file_test.cpp
  random_test.cpp
  sequential_test.cpp
  timing_test.cpp
  version_test.cpp
  lora_test.cpp radio_inputs_test.cpp ble_test.cpp field_bus_test.cpp power_test.cpp)
target_include_directories(unit_tests PRIVATE "${PROJECT_SOURCE_DIR}/analog/src") # for linear.h
target_link_libraries(unit_tests PRIVATE analog core io mcu Catch2::Catch2WithMain)
target_compile_definitions(unit_tests PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}" SKETCHES="${CMAKE_CURRENT_SOURCE_DIR}/sketches" LANGUAGE="${CMAKE_CURRENT_SOURCE_DIR}/language")
enable_warnings(unit_tests)
catch_discover_tests(unit_tests)

# Opens the main window without a screen, to catch a broken Qt setup.
if(BUILD_APP)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
  add_executable(app_smoke_test app_smoke_test.cpp)
  target_link_libraries(app_smoke_test PRIVATE app_ui)
  enable_warnings(app_smoke_test)
  add_test(NAME app_smoke_test COMMAND app_smoke_test)

  # Edits, and the real window driven with mouse and keyboard events. ctest
  # runs each group as one test, because Catch2's own discovery would have to
  # start the program during the build, without the Qt DLLs in the path.
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
  add_executable(app_tests 
    app_tests_main.cpp any_circuit_test.cpp analog_round2_ui_test.cpp analog_ui_test.cpp boards_ui_test.cpp buses_ui_test.cpp curves_ui_test.cpp devices_ui_test.cpp diodes_ui_test.cpp edit_test.cpp editor_ui_test.cpp file_test.cpp instruments_ui_test.cpp mixed_ui_test.cpp modules_ui_test.cpp storage_ui_test.cpp motors_ui_test.cpp movement_ui_test.cpp network_ui_test.cpp polish_test.cpp power_ui_test.cpp simulation_test.cpp timing_diagram_test.cpp transistors_ui_test.cpp ui_window.h)
  target_link_libraries(app_tests PRIVATE app_ui Catch2::Catch2 Qt6::Test)
  enable_warnings(app_tests)
  add_test(NAME app_edit COMMAND app_tests "[edit]")
  add_test(NAME app_round2 COMMAND app_tests "[round2-ui]")
  add_test(NAME app_any_circuit COMMAND app_tests "[any]")
  add_test(NAME app_analog COMMAND app_tests "[analog-ui]")
  add_test(NAME app_curves COMMAND app_tests "[curves]")
  add_test(NAME app_diodes COMMAND app_tests "[diodes]")
  add_test(NAME app_transistors COMMAND app_tests "[transistors]")
  add_test(NAME app_mixed COMMAND app_tests "[mixed]")
  add_test(NAME app_devices COMMAND app_tests "[devices]")
  add_test(NAME app_boards COMMAND app_tests "[boards-ui]")
  add_test(NAME app_modules COMMAND app_tests "[modules]")
  add_test(NAME app_storage COMMAND app_tests "[storage-ui]")
  add_test(NAME app_network COMMAND app_tests "[network-ui]")
  add_test(NAME app_buses COMMAND app_tests "[buses-ui]")
  add_test(NAME app_motors COMMAND app_tests "[motors-ui]")
  add_test(NAME app_movement COMMAND app_tests "[movement-ui]")
  add_test(NAME app_ui COMMAND app_tests "[ui]")
  add_test(NAME app_paint_scaled COMMAND app_tests "[paint]") # a screen with a scale of 125 %
  add_test(NAME app_files COMMAND app_tests "[files]")
  add_test(NAME app_polish COMMAND app_tests "[polish]")
  add_test(NAME app_simulation COMMAND app_tests "[simulation]")
  add_test(NAME app_timing COMMAND app_tests "[timing]")
  add_test(NAME app_instruments COMMAND app_tests "[instruments-ui]")
  foreach(part 1 2 3 4 5 6 7 8)
    add_test(NAME app_random_edits_${part} COMMAND app_tests "[random${part}]")
    list(APPEND qt_tests app_random_edits_${part})
  endforeach()

  list(APPEND qt_tests app_smoke_test app_edit app_analog app_curves app_diodes app_transistors app_mixed app_devices app_boards app_modules app_storage app_network app_buses app_motors app_movement app_ui app_paint_scaled app_files app_polish app_simulation app_timing app_instruments app_round2 app_any_circuit)
  set_tests_properties(${qt_tests} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 120) # a dialog that nobody answers would wait forever
  # It opens and watches every example, which takes long in a Debug build.
  set_tests_properties(app_polish PROPERTIES TIMEOUT 400)
  set_tests_properties(app_paint_scaled PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.25")
  if(WIN32)
    set_tests_properties(${qt_tests} PROPERTIES ENVIRONMENT_MODIFICATION
      "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
  endif()
endif()
