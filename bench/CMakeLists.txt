add_executable(engine_bench engine_bench.cpp)
target_link_libraries(engine_bench PRIVATE core)
enable_warnings(engine_bench)

# A short run in CI checks "no allocation while running", not the speed.
add_test(NAME engine_bench_short COMMAND engine_bench 0.1)

add_executable(analog_bench analog_bench.cpp)
target_link_libraries(analog_bench PRIVATE analog)
enable_warnings(analog_bench)
add_test(NAME analog_bench COMMAND analog_bench)

add_executable(mixed_bench mixed_bench.cpp)
target_link_libraries(mixed_bench PRIVATE io)
enable_warnings(mixed_bench)
add_test(NAME mixed_bench COMMAND mixed_bench)

add_executable(board_bench board_bench.cpp)
target_link_libraries(board_bench PRIVATE io)
enable_warnings(board_bench)
add_test(NAME board_bench COMMAND board_bench)
