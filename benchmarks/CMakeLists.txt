cmake_minimum_required(VERSION 3.14)
include(FetchContent)

# Host (x86_64/arm64) benchmarks for the firmware's platform-independent logic.
# They compile the same sources and mocks as the PlatformIO `native` test environment
# (see `[common_native]` in platformio.ini) and run them with CodSpeed's google_benchmark.
project(achaemenid_benchmarks LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE)
  # Release optimizations with debug symbols, so CodSpeed flame graphs show function names.
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(BENCHMARK_DOWNLOAD_DEPENDENCIES ON)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  google_benchmark
  GIT_REPOSITORY https://github.com/CodSpeedHQ/codspeed-cpp
  GIT_TAG v3.0.1
  SOURCE_SUBDIR google_benchmark)

# Same ArduinoJson major version as `lib_deps` of the native test environment.
FetchContent_Declare(
  ArduinoJson
  GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson
  GIT_TAG v6.21.6)

FetchContent_MakeAvailable(google_benchmark ArduinoJson)

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

# Every library that the native test environment builds. AchaemenidNetwork and
# AchaemenidBLE are excluded there too (`lib_ignore` / no native mocks).
file(GLOB_RECURSE FIRMWARE_LIB_SOURCES CONFIGURE_DEPENDS
  "${REPO_ROOT}/lib/AchaemenidBootManager/*.cpp"
  "${REPO_ROOT}/lib/AchaemenidConfigProtocol/*.cpp"
  "${REPO_ROOT}/lib/AchaemenidMQTT/*.cpp"
  "${REPO_ROOT}/lib/AchaemenidRuleEngine/*.cpp"
  "${REPO_ROOT}/lib/AchaemenidWebSocket/*.cpp"
  "${REPO_ROOT}/lib/AuxNodeManager/*.cpp"
  "${REPO_ROOT}/lib/ConfigApplier/*.cpp"
  "${REPO_ROOT}/lib/GpioAdc/*.cpp"
  "${REPO_ROOT}/lib/GpioPwm/*.cpp"
  "${REPO_ROOT}/lib/GpioSwitch/*.cpp"
  "${REPO_ROOT}/lib/HwModuleManager/*.cpp"
  "${REPO_ROOT}/lib/PinManager/*.cpp"
  "${REPO_ROOT}/firmware/src/Optimization/*.cpp")

add_executable(firmware_benchmarks
  bench_config_protocol.cpp
  bench_pin_manager.cpp
  bench_rule_engine.cpp
  ${FIRMWARE_LIB_SOURCES})

target_compile_features(firmware_benchmarks PRIVATE cxx_std_14)
# test/mocks/Arduino.h defines strlcpy, which clashes with glibc's fortified inline strlcpy
# that recent distro compilers enable by default at -O2.
target_compile_options(firmware_benchmarks PRIVATE -U_FORTIFY_SOURCE)
set_target_properties(firmware_benchmarks PROPERTIES CXX_EXTENSIONS ON)

target_compile_definitions(firmware_benchmarks PRIVATE
  UNIUNO_NATIVE_TEST
  UNIUNO_TEST_ESP32_LEDC
  UNIUNO_TEST_ESP32_ADC
  # Keep INFO/DEBUG logging out of the measured hot paths, like a production build.
  LOG_LEVEL=999)

target_include_directories(firmware_benchmarks PRIVATE
  ${REPO_ROOT}/firmware/src
  ${REPO_ROOT}/lib/AchaemenidRuleEngine/src
  ${REPO_ROOT}/lib/AchaemenidMQTT/src
  ${REPO_ROOT}/lib/AchaemenidBootManager/src
  ${REPO_ROOT}/lib/AchaemenidWebSocket/src
  ${REPO_ROOT}/lib/ConfigApplier
  ${REPO_ROOT}/lib/PinManager/src
  ${REPO_ROOT}/lib/HwModuleManager/src
  ${REPO_ROOT}/lib/AuxNodeManager/src
  ${REPO_ROOT}/lib/GpioAdc
  ${REPO_ROOT}/lib/GpioPwm
  ${REPO_ROOT}/lib/GpioSwitch
  ${REPO_ROOT}/lib/AppEvents
  ${REPO_ROOT}/lib/AchaemenidConfigProtocol
  ${REPO_ROOT}/include
  ${REPO_ROOT}/include/Core
  ${REPO_ROOT}/include/Core/Async
  ${REPO_ROOT}/include/Core/Error
  ${REPO_ROOT}/include/Timer
  ${REPO_ROOT}/include/Utilities
  ${REPO_ROOT}/include/Events
  ${REPO_ROOT}/include/Optimization
  ${REPO_ROOT}/test/mocks)

target_link_libraries(firmware_benchmarks PRIVATE benchmark::benchmark_main ArduinoJson)
