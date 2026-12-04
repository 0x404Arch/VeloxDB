# VeloxDB — build, run, and maintenance recipes
set shell := ["bash", "-c"]

build_dir := "build"
binary := build_dir / "velox"

# List the available recipes
default:
    @just --list

# Configure and build the C++ server
build:
    cmake -S . -B {{build_dir}} -DCMAKE_BUILD_TYPE=Release
    cmake --build {{build_dir}} --parallel

# Build, then start the server (loads .env when it exists)
run: build
    @set -a; [ -f .env ] && . ./.env; set +a; exec ./{{binary}}

# Start the server without rebuilding
serve:
    @set -a; [ -f .env ] && . ./.env; set +a; exec ./{{binary}}

# Remove build artifacts
clean:
    rm -rf {{build_dir}}

# Rebuild from scratch
rebuild: clean build

# Convert/format an AOF file (default: data/appendonly.aof)
format-aof aof="data/appendonly.aof":
    python3 scripts/format_aof.py {{aof}}

# Build and run the test suite
test: build
    ctest --test-dir {{build_dir}} --output-on-failure

# Benchmark VeloxDB against a local Redis (starts both servers)
bench: build
    ./scripts/benchmark.sh

alias b := build
alias r := run
alias t := test
