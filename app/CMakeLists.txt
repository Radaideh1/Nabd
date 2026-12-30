find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)

configure_file(src/app_info.h.in generated/app_info.h @ONLY)

# The UI is a library so that tests can link it without the main() function.
add_library(app_ui STATIC
  src/analog_symbols.cpp
  src/board_panel.cpp src/board_panel.h src/stored_data.cpp src/stored_data.h
  src/board_symbols.cpp
  src/chip_symbols.cpp
  src/curve_log.cpp src/curve_log.h
  src/curves.cpp src/curves.h src/power_dialog.cpp src/power_dialog.h src/bode_dialog.cpp src/bode_dialog.h
  src/data_dialog.cpp src/data_dialog.h
  src/device_symbols.cpp
  src/display_symbols.cpp
  src/edit.cpp src/edit.h
  src/editor.cpp src/editor.h
  src/editor_scene.cpp src/editor_scene.h
  src/editor_view.cpp src/editor_view.h
  src/examples.cpp src/examples.h
  src/items.cpp src/items.h
  src/main_window.cpp src/main_window.h
  src/module_symbols.cpp src/motor_symbols.cpp src/movement_symbols.cpp src/network_symbols.cpp
  src/network_dialog.cpp src/network_dialog.h
  src/network_panel.cpp src/network_panel.h src/phone_panel.cpp src/phone_panel.h src/web_page.cpp src/web_page.h
  src/palette.cpp src/palette.h
  src/program_files.cpp src/program_files.h
  src/signal_log.cpp src/signal_log.h
  src/simulation.cpp src/simulation.h
  src/symbol_drawing.cpp src/symbol_drawing.h
  src/symbols.cpp src/symbols.h
  src/theme.cpp src/theme.h
  src/timing_diagram.cpp src/timing_diagram.h
  src/value_dialog.cpp src/value_dialog.h
  src/value_legend.cpp src/value_legend.h
  src/value_style.cpp src/value_style.h)
set_target_properties(app_ui PROPERTIES AUTOMOC ON)
target_include_directories(app_ui PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(app_ui PUBLIC analog core io Qt6::Widgets)
enable_warnings(app_ui)

add_executable(app WIN32 src/main.cpp)
set_target_properties(app PROPERTIES OUTPUT_NAME "${APP_DISPLAY_NAME}")
target_link_libraries(app PRIVATE app_ui)
enable_warnings(app)

# Put the Qt DLLs next to the executable so it can be started by double-click.
if(WIN32 AND TARGET Qt6::windeployqt)
  add_custom_command(TARGET app POST_BUILD
    COMMAND Qt6::windeployqt --no-translations --no-compiler-runtime
            --verbose 0 "$<TARGET_FILE:app>"
    VERBATIM)
endif()
