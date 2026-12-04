# Set the minimum required CMake version
cmake_minimum_required(VERSION 3.16)

# Define the project name and specify C++ as the programming language
project(VeloxDB LANGUAGES CXX)

# Set the C++ standard to C++17
set(CMAKE_CXX_STANDARD 17)

# Ensure that the compiler supports the required C++ standard
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Set the default build type to Release if none is specified
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Find the system Threads package for multithreading support
find_package(Threads REQUIRED)

# Recursively collect all .cpp source files from the src directory.
# CONFIGURE_DEPENDS makes CMake reconfigure when source files are added/removed.
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

# main.cpp is only used by the executable; everything else is a reusable core
# library so tests can link against the same code the server runs.
list(REMOVE_ITEM SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)

add_library(velox_core STATIC ${SOURCES})

target_include_directories(velox_core PUBLIC src third_party)
target_link_libraries(velox_core PUBLIC Threads::Threads)
target_compile_options(velox_core PRIVATE -Wall -Wextra -O2)

# Create the executable named 'velox'
add_executable(velox src/main.cpp)
target_link_libraries(velox PRIVATE velox_core)
target_compile_options(velox PRIVATE -Wall -Wextra -O2)

# Tests are built by default but can be disabled with -DVELOX_BUILD_TESTS=OFF
option(VELOX_BUILD_TESTS "Build VeloxDB tests" ON)

if(VELOX_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
