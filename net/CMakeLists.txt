# The network inside of the simulator: routers, addresses, connections and the
# servers on them. Standard library only: no Qt, it knows no other library, and
# nothing of it ever leaves the computer. io connects it with the boards.
add_library(net STATIC src/air.cpp src/bluetooth.cpp src/mqtt.cpp src/network.cpp src/web.cpp)
target_include_directories(net PUBLIC include)
target_compile_features(net PUBLIC cxx_std_20)
enable_warnings(net)
