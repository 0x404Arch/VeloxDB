#!/usr/bin/env bash
#
# Benchmark VeloxDB against a local Redis using redis-benchmark.
#
# The script starts both servers itself, waits for them to become ready,
# warms them up, runs the same workload against each, and writes raw CSV
# plus a Markdown summary under bench/results/<timestamp>/.
#
# Every knob can be overridden through the environment, for example:
#
#   BENCH_N=500000 BENCH_RUNS=5 BENCH_PIPELINES="1 16 64" ./scripts/benchmark.sh
#
# Ports 6379 (VeloxDB) and 6380 (Redis) are used by default. Both must be
# free before the script starts; it refuses to run otherwise.
#

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

VELOX_BIN="${VELOX_BIN:-$ROOT_DIR/build/velox}"
VELOX_PORT="${VELOX_PORT:-6379}"
REDIS_PORT="${REDIS_PORT:-6380}"

BENCH_N="${BENCH_N:-100000}"
BENCH_CLIENTS="${BENCH_CLIENTS:-50}"
BENCH_DATASIZE="${BENCH_DATASIZE:-100}"
BENCH_KEYSPACE="${BENCH_KEYSPACE:-1000000}"
BENCH_RUNS="${BENCH_RUNS:-3}"
BENCH_PIPELINES="${BENCH_PIPELINES:-1 16}"
BENCH_WARMUP_N="${BENCH_WARMUP_N:-10000}"
BENCH_THREADS="${BENCH_THREADS:-}"

# Also measure VeloxDB with its real AOF enabled (everysec). Set to 0 to skip.
BENCH_PERSISTENCE="${BENCH_PERSISTENCE:-1}"

BENCH_RESULTS_DIR="${BENCH_RESULTS_DIR:-$ROOT_DIR/bench/results}"

STAMP="$(date +%Y%m%d-%H%M%S)"
RUN_DIR="$BENCH_RESULTS_DIR/$STAMP"

VELOX_PID=""
REDIS_STARTED=0

cleanup() {
    if [[ -n "$VELOX_PID" ]] && kill -0 "$VELOX_PID" 2>/dev/null; then
        kill "$VELOX_PID" 2>/dev/null || true
        wait "$VELOX_PID" 2>/dev/null || true
    fi

    if [[ "$REDIS_STARTED" == "1" ]]; then
        redis-cli -h 127.0.0.1 -p "$REDIS_PORT" shutdown nosave >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT INT TERM

die() {
    echo "error: $*" >&2
    exit 1
}

require_command() {
    command -v "$1" >/dev/null 2>&1 || die "'$1' is required but was not found in PATH"
}

port_in_use() {
    local port="$1"

    if command -v lsof >/dev/null 2>&1; then
        lsof -nP -iTCP:"$port" -sTCP:LISTEN >/dev/null 2>&1
    else
        (exec 3<>"/dev/tcp/127.0.0.1/$port") >/dev/null 2>&1
    fi
}

wait_for_redis() {
    local i
    for i in $(seq 1 100); do
        if redis-cli -h 127.0.0.1 -p "$REDIS_PORT" ping >/dev/null 2>&1; then
            return 0
        fi
        sleep 0.1
    done

    die "Redis did not become ready on 127.0.0.1:$REDIS_PORT (see $RUN_DIR/redis.log)"
}

wait_for_velox() {
    local i
    for i in $(seq 1 100); do
        # VeloxDB has no PING command yet, so use SET as the readiness probe.
        if redis-cli -h 127.0.0.1 -p "$VELOX_PORT" SET __bench_ready__ 1 >/dev/null 2>&1; then
            return 0
        fi
        sleep 0.1
    done

    die "VeloxDB did not become ready on 127.0.0.1:$VELOX_PORT (see $RUN_DIR/velox.log)"
}

start_redis() {
    redis-server \
        --bind 127.0.0.1 \
        --port "$REDIS_PORT" \
        --save "" \
        --appendonly no \
        --daemonize yes \
        --pidfile "$RUN_DIR/redis.pid" \
        --logfile "$RUN_DIR/redis.log"

    REDIS_STARTED=1
    wait_for_redis
}

start_velox() {
    local aof_path="$1"
    local aof_sync="$2"
    local log_file="$3"

    PORT="$VELOX_PORT" \
        AOF_PATH="$aof_path" \
        AOF_SYNC="$aof_sync" \
        "$VELOX_BIN" >"$log_file" 2>&1 &

    VELOX_PID=$!
    wait_for_velox
}

stop_velox() {
    if [[ -n "$VELOX_PID" ]] && kill -0 "$VELOX_PID" 2>/dev/null; then
        kill "$VELOX_PID" 2>/dev/null || true
        wait "$VELOX_PID" 2>/dev/null || true
    fi

    VELOX_PID=""
}

benchmark_args=(
    -h 127.0.0.1
    -t set,get
    -c "$BENCH_CLIENTS"
    -d "$BENCH_DATASIZE"
    -r "$BENCH_KEYSPACE"
    -q
    --csv
)

if [[ -n "$BENCH_THREADS" ]]; then
    benchmark_args+=(--threads "$BENCH_THREADS")
fi

run_benchmark() {
    local port="$1"
    local pipeline="$2"
    local requests="$3"
    local output="$4"

    # VeloxDB does not implement CONFIG, so redis-benchmark warns about it.
    # The warning is harmless; keep it out of the benchmark output.
    redis-benchmark "${benchmark_args[@]}" \
        -p "$port" \
        -P "$pipeline" \
        -n "$requests" >"$output" \
        2> >(grep -v "Could not fetch server CONFIG" >&2)
}

bench_server() {
    local label="$1"
    local port="$2"
    local pipeline
    local run
    local output

    for pipeline in $BENCH_PIPELINES; do
        # Discard a short warmup run so the first measured run is not cold.
        run_benchmark "$port" "$pipeline" "$BENCH_WARMUP_N" \
            "$RUN_DIR/warmup-$label-P$pipeline.csv"

        for run in $(seq 1 "$BENCH_RUNS"); do
            output="$RUN_DIR/$label-P$pipeline-run$run.csv"
            echo "  $label  -P $pipeline  run $run/$BENCH_RUNS"
            run_benchmark "$port" "$pipeline" "$BENCH_N" "$output"
        done
    done
}

capture_environment() {
    local cpu="unknown"

    if command -v lscpu >/dev/null 2>&1; then
        cpu="$(lscpu | awk -F: '/Model name/ {gsub(/^ +/, "", $2); print $2; exit}')"
    elif command -v sysctl >/dev/null 2>&1; then
        cpu="$(sysctl -n machdep.cpu.brand_string 2>/dev/null || echo unknown)"
    fi

    {
        echo "date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
        echo "host: $(uname -srm)"
        echo "cpu: $cpu"
        echo "redis-server: $(redis-server --version)"
        echo "redis-benchmark: $(redis-benchmark --version)"
        echo "velox-commit: $(git rev-parse --short HEAD 2>/dev/null || echo unknown)"
        echo "requests: $BENCH_N"
        echo "clients: $BENCH_CLIENTS"
        echo "pipeline: $BENCH_PIPELINES"
        echo "datasize: $BENCH_DATASIZE"
        echo "keyspace: $BENCH_KEYSPACE"
        echo "runs: $BENCH_RUNS"
        echo "threads: ${BENCH_THREADS:-default}"
    } >"$RUN_DIR/environment.txt"
}

require_command redis-server
require_command redis-cli
require_command redis-benchmark
require_command python3

[[ -x "$VELOX_BIN" ]] || die "VeloxDB binary not found at $VELOX_BIN (run 'just build' first)"
[[ "$BENCH_RUNS" -ge 1 ]] || die "BENCH_RUNS must be at least 1"

if port_in_use "$VELOX_PORT"; then
    die "port $VELOX_PORT is already in use; stop the process there or set VELOX_PORT"
fi

if port_in_use "$REDIS_PORT"; then
    die "port $REDIS_PORT is already in use; stop the process there or set REDIS_PORT"
fi

mkdir -p "$RUN_DIR"
capture_environment

echo "VeloxDB vs Redis benchmark"
echo "  results: $RUN_DIR"
echo "  VeloxDB: 127.0.0.1:$VELOX_PORT"
echo "  Redis:   127.0.0.1:$REDIS_PORT"
echo "  requests: $BENCH_N, clients: $BENCH_CLIENTS, runs: $BENCH_RUNS"
echo "  pipeline depths: $BENCH_PIPELINES"
echo

start_redis
echo "Redis is ready"

echo "Benchmarking Redis (persistence disabled)..."
bench_server redis "$REDIS_PORT"

echo
echo "Benchmarking VeloxDB (AOF to /dev/null, no fsync)..."
start_velox /dev/null no "$RUN_DIR/velox.log"
bench_server velox "$VELOX_PORT"
stop_velox

if [[ "$BENCH_PERSISTENCE" == "1" ]]; then
    echo
    echo "Benchmarking VeloxDB (AOF enabled, everysec)..."
    rm -f "$RUN_DIR/velox.aof"
    start_velox "$RUN_DIR/velox.aof" everysec "$RUN_DIR/velox-aof.log"
    bench_server velox-aof "$VELOX_PORT"
    stop_velox
fi

echo
echo "Summary"
echo "======="
python3 "$ROOT_DIR/scripts/benchmark_summary.py" "$RUN_DIR" \
    --runs "$BENCH_RUNS" \
    --pipelines $BENCH_PIPELINES | tee "$RUN_DIR/summary.md"

echo
echo "Raw CSV and logs: $RUN_DIR"
