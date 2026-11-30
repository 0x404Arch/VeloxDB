#!/usr/bin/env bash

set -e

# Move to the project root directory
cd "$(dirname "$0")/.."

# Load environment variables from .env
set -a
[ -f .env ] && source .env
set +a

# Configure CMake
cmake -S . -B build

# Build the project
cmake --build build -j

# Run the application
./build/velox
