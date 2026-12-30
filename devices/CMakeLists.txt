# Sensors and chips that talk to a program: what they answer, and when. Standard
# library only: no Qt, and it knows neither core, analog nor mcu. io connects
# them with the circuit.
add_library(devices STATIC src/air.cpp src/bme680.cpp src/climate.cpp src/clocks.cpp src/converters.cpp src/dht.cpp src/displays.cpp src/colours.cpp src/lamps.cpp src/device.cpp src/drivers.cpp src/expanders.cpp src/field_buses.cpp src/files.cpp src/gases.cpp src/hx711.cpp src/laser.cpp src/light.cpp src/light_and_motion.cpp src/lora.cpp src/meters.cpp src/motors.cpp src/one_wire.cpp src/pca9685.cpp src/position.cpp src/pulses.cpp src/readers.cpp src/storage.cpp src/ultrasonic.cpp)
target_include_directories(devices PUBLIC include)
target_compile_features(devices PUBLIC cxx_std_20)
enable_warnings(devices)
