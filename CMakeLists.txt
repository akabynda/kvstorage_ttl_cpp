cmake_minimum_required(VERSION 3.16)
project(kvstorage_ttl_cpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_compile_options(-Wall -Wextra -Wpedantic -Werror)

add_library(kvstorage INTERFACE)
target_include_directories(kvstorage INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()
add_executable(kvstorage_tests
  tests/kvstorage_tests.cpp
)
target_link_libraries(kvstorage_tests PRIVATE kvstorage GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(kvstorage_tests)
