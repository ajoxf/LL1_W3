cmake_minimum_required(VERSION 3.26)
project(okx_hft LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Global C++ settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(OKX_BUILD_TESTS "Build unit tests" ON)
option(OKX_BUILD_BENCHMARKS "Build benchmarks" ON)
option(OKX_ENABLE_NATIVE "Enable -march=native (off for portable CI)" ON)
option(OKX_SANITIZER "Sanitizer: none|address|thread|undefined" "none")

# Production-grade optimization flags applied to hot-path targets.
set(OKX_PROD_FLAGS -O3 -funroll-loops -Wall -Wextra -Wpedantic)
if(OKX_ENABLE_NATIVE)
  list(APPEND OKX_PROD_FLAGS -march=native)
endif()

# Sanitizer wiring (tests/benchmarks; keep exceptions enabled there).
set(OKX_SAN_FLAGS "")
if(OKX_SANITIZER STREQUAL "address")
  set(OKX_SAN_FLAGS -fsanitize=address -fno-omit-frame-pointer)
elseif(OKX_SANITIZER STREQUAL "thread")
  set(OKX_SAN_FLAGS -fsanitize=thread -fno-omit-frame-pointer)
elseif(OKX_SANITIZER STREQUAL "undefined")
  set(OKX_SAN_FLAGS -fsanitize=undefined -fno-omit-frame-pointer)
endif()

# ---------------------------------------------------------------------------
# common: header-only interface library for the Milestone 1 foundation.
# ---------------------------------------------------------------------------
add_library(okx_common INTERFACE)
target_include_directories(okx_common INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(okx_common INTERFACE cxx_std_20)
find_package(Threads REQUIRED)
target_link_libraries(okx_common INTERFACE Threads::Threads)

# ---------------------------------------------------------------------------
# Dependencies via FetchContent
# ---------------------------------------------------------------------------
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

if(OKX_BUILD_TESTS)
  enable_testing()
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
    GIT_SHALLOW TRUE)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
  add_subdirectory(tests)
endif()

if(OKX_BUILD_BENCHMARKS)
  FetchContent_Declare(
    benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG v1.9.0
    GIT_SHALLOW TRUE)
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(benchmark)
  add_subdirectory(benchmarks)
endif()
