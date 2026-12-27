cmake_minimum_required(VERSION 3.24)
project(amq_playground LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENABLE_SANITIZERS "Enable Address and Undefined sanitizers" OFF)
option(ENABLE_NATIVE_ARCH "Enable -march=native for local benchmarking" OFF)
option(ENABLE_LIBPFM "Enable libpfm hardware performance counters in Google Benchmark" OFF)

set(COMMON_COMPILE_OPTIONS -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
if (ENABLE_NATIVE_ARCH AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  list(APPEND COMMON_COMPILE_OPTIONS -march=native)
endif()

if (ENABLE_SANITIZERS)
  list(APPEND COMMON_COMPILE_OPTIONS -fsanitize=address,undefined
         -fno-omit-frame-pointer -g)
endif()

# Header-only core library
add_library(amq_core INTERFACE)
target_include_directories(amq_core INTERFACE
                           ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(amq_core INTERFACE ${COMMON_COMPILE_OPTIONS})
if (ENABLE_SANITIZERS)
  target_link_options(amq_core INTERFACE -fsanitize=address,undefined)
endif()

# 1. Verification tests (Correctness + Empirical FPR via CTest)
enable_testing()

function(add_amq_test target_name source_file)
  add_executable(${target_name} ${source_file})
  target_link_libraries(${target_name} PRIVATE amq_core)
  add_test(NAME ${target_name} COMMAND ${target_name})
endfunction()

add_amq_test(test_standard tests/test_standard.cpp)
add_amq_test(test_blocked  tests/test_blocked.cpp)
add_amq_test(test_counting tests/test_counting.cpp)
add_amq_test(test_scalable tests/test_scalable.cpp)
add_amq_test(test_dynamic  tests/test_dynamic.cpp)

# 2. Benchmarking executable (Google Benchmark via FetchContent)
include(FetchContent)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_LIBPFM ${ENABLE_LIBPFM} CACHE BOOL "" FORCE)

FetchContent_Declare(
    google_benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG        v1.10.0
)
FetchContent_MakeAvailable(google_benchmark)

add_executable(bench_amq
    bench/bench_common.cpp
    bench/bench_standard.cpp
    bench/bench_blocked.cpp
    bench/bench_counting.cpp
    bench/bench_scalable.cpp
    bench/bench_dynamic.cpp
)
target_link_libraries(bench_amq PRIVATE amq_core benchmark::benchmark
                      benchmark::benchmark_main)

# 3. Accuracy, memory, and growth/overflow stats collector (CSV output)
add_executable(bench_stats bench/bench_stats.cpp)
target_link_libraries(bench_stats PRIVATE amq_core)
