cmake_minimum_required(VERSION 3.25)
project(calculator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # read by cppcheck

# For example -DSANITIZE=address,undefined or -DSANITIZE=thread
set(SANITIZE "" CACHE STRING "Sanitizers to build with")

find_package(Threads REQUIRED)
find_package(GTest REQUIRED)

add_library(project_options INTERFACE)
target_compile_options(project_options INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
if(SANITIZE)
    target_compile_options(project_options INTERFACE
        -fsanitize=${SANITIZE} -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(project_options INTERFACE -fsanitize=${SANITIZE})
else()
    target_compile_options(project_options INTERFACE -fstack-protector-strong)
    # Lets the program run in an image without a C++ runtime.
    target_link_options(project_options INTERFACE -static-libstdc++ -static-libgcc)
endif()

add_library(calc STATIC
    src/calculator.cpp src/config.cpp src/result_cache.cpp src/server.cpp)
target_include_directories(calc PUBLIC src)
target_link_libraries(calc PUBLIC project_options Threads::Threads)

add_executable(calc-server src/main.cpp)
target_link_libraries(calc-server PRIVATE calc)

add_executable(calc_load tests/load.cpp)
target_link_libraries(calc_load PRIVATE calc)

add_executable(calc_tests
    tests/calculator_test.cpp tests/config_test.cpp
    tests/result_cache_test.cpp tests/server_test.cpp)
target_link_libraries(calc_tests PRIVATE calc GTest::gtest_main)

enable_testing()
include(GoogleTest)
gtest_discover_tests(calc_tests PROPERTIES TIMEOUT 60)
