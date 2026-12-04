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

# Recursively collect all .cpp source files from the src directory
# CONFIGURE_DEPENDS makes CMake reconfigure when source files are added or removed
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

# Create the executable named 'velox' using the collected source files
add_executable(velox ${SOURCES}
  src/utils/string_utils.cpp
  src/utils/time_utils.cpp
  src/utils/logger.hpp
  src/utils/logger.cpp
  src/server/server.hpp
  src/server/tcp_server.cpp
  src/store/store.hpp
  src/store/item.hpp
  src/store/store.cpp
  src/protocol/parser.cpp
  src/protocol/parser.hpp
  src/protocol/resp.cpp
  src/protocol/resp.hpp
  src/config/config.cpp
  src/config/config.hpp
  src/commands/registry.cpp
  src/commands/registry.hpp
  src/commands/command.hpp
  src/commands/get.cpp
  src/commands/del.cpp
  src/commands/command.hpp
  src/commands/set.cpp
  src/commands/expire.cpp
  src/commands/ttl.cpp
  src/persistence/aof.cpp
  src/persistence/aof.hpp
  src/persistence/replay.cpp
  src/persistence/replay.hpp)

# Add directories where the compiler should search for header files
# PRIVATE means these include directories are only needed by this target
target_include_directories(velox PRIVATE src third_party)

# Link the Threads library to enable multithreading functionality
target_link_libraries(velox PRIVATE Threads::Threads)

# Enable compiler warnings and optimization
# -Wall : Enable most common compiler warnings
# -Wextra: Enable additional compiler warnings
# -O2   : Enable optimization for better runtime performance
target_compile_options(velox PRIVATE -Wall -Wextra -O2)
