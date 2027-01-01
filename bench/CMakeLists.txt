add_executable(engine_bench engine_bench.cpp)
target_link_libraries(engine_bench PRIVATE core)
enable_warnings(engine_bench)

# A short run in CI checks "no allocation while running", not the speed.
add_test(NAME engine_bench_short COMMAND engine_bench 0.1)

add_executable(analog_bench analog_bench.cpp)
target_link_libraries(analog_bench PRIVATE analog)
enable_warnings(analog_bench)
foreach(share RANGE 3)
  add_test(NAME analog_bench_${share} COMMAND analog_bench ${share} 4)
endforeach()

add_executable(mixed_bench mixed_bench.cpp)
target_link_libraries(mixed_bench PRIVATE io)
enable_warnings(mixed_bench)
add_test(NAME mixed_bench COMMAND mixed_bench)

add_executable(board_bench board_bench.cpp)
target_link_libraries(board_bench PRIVATE io)
enable_warnings(board_bench)
foreach(share RANGE 7) # side by side, because a Debug build needs minutes for all
  add_test(NAME board_bench_${share} COMMAND board_bench ${share} 8)
  set_tests_properties(board_bench_${share} PROPERTIES TIMEOUT 300) # one case alone needs 80 s there
endforeach()

if(BUILD_APP) # by hand, see docs/performance.md
  add_executable(window_bench window_bench.cpp)
  target_link_libraries(window_bench PRIVATE app_ui)
  enable_warnings(window_bench)
endif()
