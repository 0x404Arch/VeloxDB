# Benchmarking VeloxDB against Redis

VeloxDB speaks RESP and implements `SET`, `GET`, `DEL`, `EXPIRE`, `TTL`, and
`INFO`, so `redis-benchmark` can drive both servers with identical workloads.

The repository ships a self-contained script:

```bash
just bench
# or
./scripts/benchmark.sh
```

It builds nothing on its own — run `just build` first, or use `just bench`
which depends on the build recipe.

## What the script does

1. Refuses to start if `:6379` (VeloxDB) or `:6380` (Redis) is already in use.
2. Starts Redis with RDB and AOF disabled.
3. Starts VeloxDB with its AOF pointed at `/dev/null` and `AOF_SYNC=no`.
4. Waits for both servers (VeloxDB has no `PING`, so it probes with `SET`).
5. Discards a short warmup run for every workload.
6. Runs `redis-benchmark -t set,get` for each pipeline depth, `BENCH_RUNS` times.
7. Repeats the VeloxDB pass with a real AOF in `everysec` mode.
8. Writes raw CSV, server logs, environment details, and `summary.md` under
   `bench/results/<timestamp>/`.

Only the median of the measured runs is reported. The warmup and all raw runs
stay on disk so a result can be audited or re-summarized:

```bash
python3 scripts/benchmark_summary.py bench/results/<timestamp> \
  --runs 3 --pipelines 1 16
```

## Fair comparison checklist

- **Same machine, same flags.** Keep `-n`, `-c`, `-P`, `-d`, `-r`, and
  `--threads` identical between servers.
- **Disable Redis persistence.** Use `--save "" --appendonly no`, as the script
  does. Otherwise Redis is paying for RDB/AOF work VeloxDB is not.
- **Separate the VeloxDB persistence cost.** VeloxDB always appends to its AOF;
  there is no "off" switch. The `/dev/null` pass removes fsync and disk I/O but
  still pays for formatting each command. Report both passes.
- **Watch the client.** If `redis-benchmark` pegs a core, set `BENCH_THREADS=2`
  (or more) and rerun both servers. A client-bound benchmark measures the
  client, not the server.
- **Use a realistic keyspace.** The default `-r 1000000` avoids measuring a
  single hot key. A smaller keyspace increases GET hit rate; keep it identical
  on both sides.
- **Report latency, not just throughput.** A server can win on ops/sec and lose
  on p99.
- **Repeat and report the median.** One run is not a result. The script defaults
  to three measured runs after warmup.

## Reading the results

`redis-benchmark --csv` emits one row per test:

```text
"test","rps","avg_latency_ms","min_latency_ms","p50_latency_ms","p95_latency_ms","p99_latency_ms","max_latency_ms"
```

The summary script uses `rps` and `p99_latency_ms`, taking the median across
runs. For a full latency profile, rerun a single workload without `--csv`:

```bash
redis-benchmark -p 6379 -t get -n 200000 -c 50 -P 1
```

## Current caveats

- VeloxDB is single-threaded; `SHARDS` is parsed but not implemented, so this is
  not a Redis Cluster comparison.
- VeloxDB does not implement `PING` or `CONFIG`. The readiness probe uses `SET`,
  and the script filters `redis-benchmark`'s `Could not fetch server CONFIG`
  warning.
- macOS uses `kqueue` and Linux uses `epoll`; do not compare numbers collected on
  different operating systems or CPU classes.
- AOF commands are queued from the event-loop thread and drained by a dedicated
  writer thread. In `always` mode the caller still waits for `fsync`, so
  write-heavy results remain sensitive to the configured `AOF_SYNC` policy.

## Knobs

| Variable | Default | Meaning |
|---|---:|---|
| `BENCH_N` | `100000` | Requests per test |
| `BENCH_CLIENTS` | `50` | Concurrent connections |
| `BENCH_PIPELINES` | `1 16` | Pipeline depths to test |
| `BENCH_RUNS` | `3` | Measured runs per workload |
| `BENCH_WARMUP_N` | `10000` | Requests in the discarded warmup |
| `BENCH_DATASIZE` | `100` | Value size in bytes |
| `BENCH_KEYSPACE` | `1000000` | Random-key range (`-r`) |
| `BENCH_THREADS` | unset | `redis-benchmark --threads` |
| `BENCH_PERSISTENCE` | `1` | Also run VeloxDB with a real AOF |
| `VELOX_PORT` | `6379` | VeloxDB port |
| `REDIS_PORT` | `6380` | Redis port |
| `VELOX_BIN` | `build/velox` | VeloxDB binary |
| `BENCH_RESULTS_DIR` | `bench/results` | Output root |


---