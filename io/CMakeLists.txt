# Document model and project files. Depends on core, analog, mcu, devices and net: never link Qt here.
include(FetchContent)
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  DOWNLOAD_EXTRACT_TIMESTAMP OFF
  SYSTEM)
FetchContent_MakeAvailable(nlohmann_json)

add_library(io STATIC src/boards.cpp src/bridge.cpp src/circuit.cpp src/power.cpp src/project_file.cpp src/wireless.cpp)
target_include_directories(io PUBLIC include)
target_link_libraries(io PUBLIC analog core devices mcu net PRIVATE nlohmann_json::nlohmann_json)
enable_warnings(io)
