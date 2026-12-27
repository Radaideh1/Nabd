add_executable(engine_bench engine_bench.cpp)
target_link_libraries(engine_bench PRIVATE core)
enable_warnings(engine_bench)

# A short run in CI checks "no allocation while running", not the speed.
add_test(NAME engine_bench_short COMMAND engine_bench 0.1)
