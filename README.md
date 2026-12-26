<div align="center">

<img src="web/assets/logo-2.png" width="120" alt="VeloxDB logo" />

# VeloxDB

A Redis-compatible key-value store built from scratch in C++17 with zero external dependencies, using only C++17 and POSIX.

---

</div>

## Features

- Redis-compatible TCP server with RESP request parsing (arrays of bulk strings)
- Centralized RESP encoder for all replies (simple strings, errors, integers, bulk strings, arrays)
- Commands: `GET`, `SET`, `DEL`, `EXPIRE`, `TTL`, `INFO`
- Atomic runtime metrics exposed by `INFO` (`server`, `clients`, `memory`, `stats`, `commandstats`, `keyspace`)
- Single-threaded, non-blocking event loop over a Redis-style hash-slot-sharded store with per-shard locking
- 16,384 hash slots (`CRC16(key) % 16384`, with `{hash-tag}` support), live slot migration, and resharding without restart
- Platform I/O layer: `epoll` on Linux, `kqueue` on macOS
- Per-connection input/output buffers with pipelined command parsing and partial-write handling
- Lazy TTL expiry on key access plus active expiry via a background scanner thread per shard
- Environment-based configuration for `PORT`, `SHARDS`, AOF, and RDB settings
- Queue-based AOF persistence with a dedicated writer thread and `always`, `everysec`, and `no` fsync modes
- Human-readable, one-command-per-line AOF with automatic legacy RESP migration
- Crash recovery by loading the latest snapshot and replaying the AOF at startup
- Atomic JSON RDB snapshots on a configurable interval, written via temp file + fsync + rename

## Architecture

```mermaid
flowchart TB
    CLIENT["redis-cli / Redis clients"]

    subgraph LOOP["Single-threaded event loop"]
        POLLER["Poller<br/>epoll (Linux) / kqueue (macOS)"]
        ACCEPT["accept()<br/>register client socket"]
        READ["recv()<br/>append to connection.inbuf"]
        PARSE["Incremental RESP parser<br/>one or more commands per read"]
        DISPATCH["Command registry<br/>GET / SET / DEL / EXPIRE / TTL / INFO / CLUSTER"]
        WRITE["Append reply to connection.outbuf<br/>non-blocking send() until drained"]

        POLLER --> ACCEPT
        POLLER --> READ
        READ --> PARSE
        PARSE --> DISPATCH
        DISPATCH --> WRITE
        WRITE --> POLLER
    end

    CLIENT <-->|"TCP :6379"| POLLER

    subgraph STORE["In-memory store"]
        MAP["unordered_map&lt;string, item&gt;<br/>owned by the event-loop thread"]
        EXP["Lazy expiry<br/>item.expiry_at vs now"]
        MAP --- EXP
    end

    DISPATCH <-->|"read / write"| MAP
    DISPATCH -->|"successful write commands"| QUEUE["AOF queue<br/>encoded command lines"]
    QUEUE -->|"dedicated writer thread"| AOF["AOF writer<br/>batched write()"]
    AOF -->|"always: fsync before waiter resumes"| DISK[("appendonly.aof")]
    AOF -->|"everysec: background fsync about once per second"| DISK
    AOF -->|"no: leave flushing to the OS"| DISK

    subgraph STARTUP["Startup"]
        MAIN["main()"]
        NEW["new_store()"]
        RDB["rdb_load()<br/>load latest JSON snapshot"]
        REPLAY["aof_replay()<br/>replay existing commands"]
        INIT["aof_init()<br/>open/create + legacy migration<br/>start writer thread"]
        SERVE["tcp_server()"]
        MAIN --> NEW --> RDB --> REPLAY --> INIT --> SERVE
    end

    RDB -.->|"replaces keyspace"| MAP
    REPLAY -.->|"rebuilds state"| MAP
    INIT -.->|"opens"| DISK
    SERVE --> POLLER

    classDef io fill:#dbeafe,stroke:#2563eb,color:#1e3a8a
    classDef store fill:#dcfce7,stroke:#16a34a,color:#14532d
    classDef persist fill:#fef3c7,stroke:#d97706,color:#78350f
    classDef startup fill:#f3e8ff,stroke:#9333ea,color:#581c87

    class POLLER,ACCEPT,READ,PARSE,DISPATCH,WRITE io
    class MAP,EXP store
    class QUEUE,AOF,DISK persist
    class MAIN,NEW,REPLAY,INIT,SERVE startup
```

> **Design note:** the event loop is single-threaded, and the keyspace is partitioned into internal shards with one mutex and one background TTL scanner thread per shard. Keys are assigned to one of 16,384 Redis Cluster-style hash slots using `CRC16(key) % 16384` (keys with `{tag}` hash only the tag); a routing table maps each slot to its owning shard. Slots can be migrated live with `CLUSTER SETSLOT ... NODE` / `move_slot()`, and the whole keyspace can be rebalanced onto a new shard count with `CLUSTER RESHARD` / `reshard()` without restarting the server. Successful write commands are encoded on the event-loop thread and handed to a dedicated AOF writer thread through a queue. A background RDB snapshot thread periodically captures the keyspace and writes an atomic JSON dump.

### Request lifecycle

```mermaid
sequenceDiagram
    participant C as Client
    participant P as Poller / event loop
    participant R as RESP parser
    participant H as Command registry
    participant S as Store
    participant A as AOF queue
    participant W as AOF writer thread

    C->>P: TCP request bytes
    P->>P: append to connection.inbuf
    P->>R: parse buffered bytes
    R-->>P: command, or "need more bytes"
    P->>H: handle_command()
    H->>S: GET / SET / DEL / EXPIRE / TTL / INFO / CLUSTER
    S-->>H: result
    alt successful write command
        H->>A: aof_append()
        A->>W: enqueue encoded line
        alt always mode
            W->>W: batch write + fsync
            W-->>A: synced
            A-->>H: return after fsync
        else everysec / no mode
            A-->>H: return after enqueue
        end
    end
    H-->>P: RESP reply
    P->>P: append to connection.outbuf
    P-->>C: non-blocking send()
```

A partial command stays in `connection.inbuf` until the rest arrives. Pipelined commands are parsed and executed one after another from the same read, and replies accumulate in `connection.outbuf` until the socket is writable.

### Command reference

| Command | Syntax | Reply |
|---------|--------|-------|
| `GET` | `GET key` | Bulk string, or null bulk string (`$-1`) when missing |
| `SET` | `SET key value` | `+OK` |
| `DEL` | `DEL key` | Integer `1` if deleted, `0` otherwise |
| `EXPIRE` | `EXPIRE key seconds` | Integer `1` if the key exists, `0` otherwise |
| `TTL` | `TTL key` | `-2` missing key, `-1` no expiry, otherwise seconds |
| `INFO` | `INFO [section]` | Bulk string of metrics; sections: `server`, `clients`, `memory`, `stats`, `commandstats`, `cluster`, `keyspace` |
| `CLUSTER KEYSLOT` | `CLUSTER KEYSLOT key` | Integer hash slot in `0..16383` |
| `CLUSTER INFO` | `CLUSTER INFO` | Bulk string of cluster/sharding status |
| `CLUSTER SLOTS` | `CLUSTER SLOTS` | Array of slot ranges and owning shard nodes |
| `CLUSTER SHARDS` | `CLUSTER SHARDS` | Array of shard maps (Redis 7 format) |
| `CLUSTER NODES` | `CLUSTER NODES` | Bulk string Redis-style nodes listing |
| `CLUSTER MYID` | `CLUSTER MYID` | Synthetic 40-character node id |
| `CLUSTER COUNTKEYSINSLOT` | `CLUSTER COUNTKEYSINSLOT slot` | Integer key count in the slot |
| `CLUSTER GETKEYSINSLOT` | `CLUSTER GETKEYSINSLOT slot count` | Array of keys in the slot |
| `CLUSTER SETSLOT` | `CLUSTER SETSLOT slot NODE shard` | `+OK`; migrates the slot and its keys to the target shard |
| `CLUSTER RESHARD` | `CLUSTER RESHARD [shards]` | `+OK`; rebalances all 16,384 slots across the given (or current) shard count |
| `CLUSTER ADDSLOTS` | `CLUSTER ADDSLOTS slot [slot ...]` | Reports that the slot is already owned by the internal shard topology |
| `CLUSTER HELP` | `CLUSTER HELP` | Array of cluster subcommand help lines |

Notes:

- Command names are case-insensitive.
- `SET` has no options (`EX`, `PX`, `NX`, `XX`, etc. are not implemented).
- `DEL` and `GET` accept exactly one key.
- `EXPIRE` takes whole seconds; a negative value sets an expiry in the past, so the key is removed on its next access.
- `TTL` returns at least `1` for a key that still exists with sub-second time remaining.
- `INFO` with no argument (or `INFO all`) returns every section. Section names are case-insensitive; an unknown section returns an empty bulk string.
- `CLUSTER KEYSLOT` uses CRC16-CCITT (XMODEM) modulo 16,384, matching Redis Cluster. `{tag}` hash tags hash only the substring between the first `{` and the next `}`, so related keys land in the same slot.
- `CLUSTER SETSLOT slot NODE shard` accepts a decimal shard index, `node-<index>`, or the synthetic node id returned by `CLUSTER SLOTS`/`NODES`/`SHARDS`. `CLUSTER REBALANCE` is an alias for `CLUSTER RESHARD`.

### Metrics and `INFO`

Runtime counters are stored in `src/metrics/metrics.hpp` as `std::atomic` values. They are updated by the command dispatcher, store, and event loop, then rendered by `INFO` as a Redis-style bulk string:

```text
# Server
redis_version:7.0.0
velox_version:1.0.0
process_id:4242
tcp_port:6379
uptime_in_seconds:12
uptime_in_days:0
hz:10
arch_bits:64

# Clients
connected_clients:1
total_connections_received:3
rejected_connections:0

# Memory
used_memory:128
used_memory_human:128.00B

# Stats
total_commands_processed:8
instantaneous_ops_per_sec:0
total_net_input_bytes:176
total_net_output_bytes:120
keyspace_hits:2
keyspace_misses:1
expired_keys:0
evicted_keys:0
total_errors:1
aof_commands_written:2

# Commandstats
cmdstat_get:calls=2,usec=18,usec_per_call=9.00,errors=0
cmdstat_set:calls=2,usec=22,usec_per_call=11.00,errors=0

# Keyspace
db0:keys=2,expires=1,avg_ttl=99000
```

Counters are atomic so the background scanner threads can update them safely. `keyspace_hits`/`keyspace_misses` are recorded by `GET`; `expired_keys` is incremented whenever either lazy expiry or a shard's active expiry scanner removes a key.

### Active TTL expiry

Each shard has a dedicated background scanner thread. Every `TTL_SCAN_INTERVAL_MS` (default `1000` ms) it sweeps that shard's keyspace in bounded chunks, removing entries whose `expiry_at` has passed. Chunks release the shard mutex between batches so command handlers are not blocked for a full keyspace scan. Keys are still checked lazily on access, so an expired key is never observable even before the scanner reaches it, and `expired_keys` counts each removal once. Scanner threads stop and are joined when the store is destroyed; a live reshard pauses them, swaps the shard topology, and restarts one scanner per new shard.

### Sharding and live resharding

Every key maps to one of 16,384 fixed hash slots:

```text
slot = CRC16(key) % 16384
```

The store keeps a routing table (`slot_owners[16384]`) mapping each slot to a shard. Reads and writes take a shared routing lock, resolve the key's slot to its owner shard, and then lock only that shard. At startup the slots are split into contiguous balanced ranges across `SHARDS` shards (for example, 4 shards get 4,096 slots each).

There are two ways to reshard without restarting the server:

- **Move a slot or range:** `move_slot(s, slot, target)` / `move_slot_range(s, first, last, target)` (or `CLUSTER SETSLOT slot NODE target`) takes the routing lock exclusively, locks the source and destination shards in index order, migrates every key in the slot range, and updates the routing table atomically. In-flight operations therefore never see a partially moved slot.
- **Rebalance/resize the whole store:** `reshard(s, new_shard_count)` (or `CLUSTER RESHARD new_shard_count`) stops the expiry scanners, takes the routing lock exclusively, locks all old shards, redistributes entries into a freshly built shard set with a balanced slot assignment, swaps the topology, and restarts the scanners. The server stays up and all existing keys and TTLs remain accessible.

The routing table is also held stable during RDB snapshots/loads and `INFO` keyspace scans. Each migration bumps `cluster_epoch`, exposed by `CLUSTER INFO` and `INFO cluster`.

### RESP wire format

Requests are RESP arrays of bulk strings. For example, `SET foo bar` is:

```text
*3\r\n$3\r\nSET\r\n$3\r\nfoo\r\n$3\r\nbar\r\n
```

- `*3` → an array of 3 elements follows
- `$3` → the next bulk string is 3 bytes long
- `SET` → the command name (3 bytes)
- `$3` / `foo` → the key (3 bytes)
- `$3` / `bar` → the value (3 bytes)
- `\r\n` → delimiter marking the end of each part

`DEL foo` is the same shape with two elements:

```text
*2\r\n$3\r\nDEL\r\n$3\r\nfoo\r\n
```

Inline commands (plain `GET foo\r\n` without the RESP array header) are **not** supported.

## Getting Started

### Prerequisites

- A C++17 compiler
- CMake 3.16 or newer
- POSIX sockets
- Linux or macOS
- `redis-cli` is optional and used in the examples

### Build

From the repository root:

```bash
cmake -S . -B build
cmake --build build -j
```

Or use the provided `justfile`:

```bash
just build   # configure + build
just run     # build + start the server
just serve   # start without rebuilding
```

### Test

The test suite is a zero-dependency C++17 harness (`tests/test_framework.hpp`) registered with CTest. It covers RESP encoding/parsing, the store, every command handler including `INFO`, metrics, config, AOF persistence/replay, the epoll/kqueue poller, utilities, and an end-to-end server test that forks a real
`tcp_server` and talks to it over a socket.

```bash
just test

# or directly:
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Tests are built by default. Disable them with `-DVELOX_BUILD_TESTS=OFF`.

### Run

```bash
cp .env.example .env   # optional
set -a; source .env; set +a
./build/velox
```

> VeloxDB listens on `0.0.0.0:6379` by default. Set `PORT` to override it; the example `.env` uses `6380` so VeloxDB can run beside a local Redis instance.

The supplied run script performs a configure/build cycle and starts the server:

```bash
./scripts/run.sh
```

Connect with `redis-cli` (use `-p 6380` when running with the example `.env`):

```bash
redis-cli -p 6379
```

Or send a request directly:

```bash
printf '*3\r\n$3\r\nSET\r\n$4\r\nname\r\n$5\r\nVelox\r\n' | nc 127.0.0.1 6379
```

## Configuration

All settings are read from the process environment at startup (normally populated from `.env`). Missing or invalid values fall back to the defaults below and log a warning.

| Variable | Default | Description |
|----------|---------|-------------|
| `PORT` | `6379` | TCP port to bind (`1`–`65535`) |
| `SHARDS` | `1` | Initial number of keyspace shards (`1`–`1024`); live resharding can change it without restart |
| `TTL_SCAN_INTERVAL_MS` | `1000` | Milliseconds between active TTL scanner sweeps per shard (`1`–`86400000`) |
| `AOF_SYNC` | `everysec` | `always`, `everysec`, or `no` |
| `AOF_PATH` | `data/appendonly.aof` | Append-only file location |
| `RDB_PATH` | `data/dump.json` | JSON snapshot file location |
| `RDB_INTERVAL` | `60` | Seconds between background RDB snapshots (`1`–`INT_MAX`) |

`SHARDS` sets the initial number of store partitions and their background expiry scanners. Hash slots are distributed evenly across them, and `CLUSTER RESHARD <n>` / `reshard()` can change the shard count at runtime without restarting or losing keys. `RDB_INTERVAL` must be at least 1 second; invalid or out-of-range values log a warning and fall back to the default. VeloxDB logs the loaded values at startup.

**AOF sync modes**

Successful write commands are encoded on the event-loop thread and enqueued for a dedicated AOF writer thread, which drains the queue in batches. `aof_append` returns after enqueueing in `everysec` and `no` modes, and blocks until the writer reports a completed `fsync` in `always` mode. `aof_flush()` inserts a barrier and does not return until all earlier queued writes are written and fsynced; shutdown drains the queue before closing the file.

| Mode | Behavior | Durability | Speed |
|------|----------|------------|-------|
| `always` | Writer writes and `fsync`s each batch; caller waits before the reply | No acknowledged write is lost | Slowest |
| `everysec` | Writer writes immediately and `fsync`s in the background at most once per second | Up to ~1 second of writes lost on crash | Balanced |
| `no` | Writer writes; flushing is left to the OS | OS-dependent | Fastest |

### AOF format

The append-only file stores one human-readable command per line:

```text
# VeloxDB AOF v2
SET user:1 alice
DEL temp
EXPIRE user:1 1000
```

Arguments containing spaces, quotes, backslashes, or control characters are double-quoted and escaped (`\"`, `\\`, `\n`, `\r`, `\t`, `\xNN`). Legacy RESP-encoded AOF files are converted automatically on startup. You can also format one manually:

```bash
just format-aof data/appendonly.aof
```

### RDB snapshots

Every `RDB_INTERVAL` seconds a background thread snapshots the live keyspace to `RDB_PATH` as JSON:

```json
{
  "version": 1,
  "saved_at_ms": 1765870000000,
  "entries": [
    {
      "key": "user:1",
      "value": "alice",
      "expiry_at": 0
    }
  ]
}
```

Keys and values are stored as UTF-8 JSON strings when possible. Arbitrary binary keys or values are hex-encoded and marked with `"key_encoding": "hex"` / `"value_encoding": "hex"`. Expired entries are skipped during both save and load.

Snapshots are atomic: the JSON is written to a unique temporary file in the same directory, `fsync`ed, and then `rename`d over `RDB_PATH` (followed by a best-effort directory `fsync`). A crash or concurrent reader therefore sees either the previous complete snapshot or the new complete snapshot, never a partial file. On save failure the temporary file is removed and the previous snapshot is left intact.

### Recovery

On startup VeloxDB:

1. Creates an empty sharded store (`new_store(cfg.shards, cfg.ttl_scan_interval_ms)`).
2. Loads `RDB_PATH` if present, replacing the keyspace; malformed snapshots are ignored without touching the store.
3. Replays `AOF_PATH` into it, suppressing re-appends while replaying, so writes made after the snapshot are applied on top.
4. Opens the AOF, creating it with a header if needed, and starts the dedicated writer thread.
5. Starts the periodic RDB snapshot thread and the TCP event loop. On shutdown the snapshot thread is joined and the AOF writer thread drains queued writes, fsyncs, and is closed.

## Benchmarks

Historical benchmark measured with `redis-benchmark` on an Apple M2 (macOS 15, arm64), Redis 8.0.3, and VeloxDB `bc61a03`. Workload: 100,000 requests per test, 50 clients, 100-byte values, 1,000,000-key keyspace, median of 3 runs. Redis persistence was disabled; VeloxDB ran once with its AOF pointed at `/dev/null` (no fsync) and once with a real AOF in `everysec` mode.

| Workload | Redis ops/sec | VeloxDB ops/sec | Redis p99 (ms) | VeloxDB p99 (ms) |
|---|---:|---:|---:|---:|
| SET, no pipeline (`-P 1`) | 141,844 | 76,687 | 1.05 | 1.87 |
| GET, no pipeline (`-P 1`) | 164,204 | 142,045 | 0.74 | 0.97 |
| SET, pipelined (`-P 16`) | 869,565 | 276,243 | 1.19 | 7.39 |
| GET, pipelined (`-P 16`) | 1,190,476 | 689,655 | 0.84 | 2.10 |

**Persistence cost** — the same VeloxDB build with `AOF_SYNC=everysec`:

| Workload | No fsync (ops/sec) | AOF everysec (ops/sec) |
|---|---:|---:|
| SET, `-P 1` | 76,687 | 80,064 |
| GET, `-P 1` | 142,045 | 146,628 |
| SET, `-P 16` | 276,243 | 222,717 |
| GET, `-P 16` | 689,655 | 689,655 |

The "no fsync" pass still appends AOF lines to `/dev/null`, so it isolates the fsync/disk cost rather than the formatting cost. GET is unaffected because reads are not written to the AOF.

### Running the benchmark

The script starts both servers, waits for readiness, warms them up, runs the same workload against each, and writes raw CSV plus a Markdown summary to `bench/results/<timestamp>/`:

```bash
just bench
# or
./scripts/benchmark.sh
```

It uses VeloxDB on `:6379` and Redis on `:6380`, and refuses to start if either port is busy. Useful overrides:

```bash
BENCH_N=500000 \
BENCH_RUNS=5 \
BENCH_PIPELINES="1 16 64" \
BENCH_THREADS=2 \
./scripts/benchmark.sh

# Skip the AOF persistence pass
BENCH_PERSISTENCE=0 ./scripts/benchmark.sh
```

Other knobs: `BENCH_CLIENTS`, `BENCH_DATASIZE`, `BENCH_KEYSPACE`, `VELOX_PORT`, `REDIS_PORT`, `VELOX_BIN`, and `BENCH_RESULTS_DIR`. See [`docs/BENCHMARKING.md`](docs/BENCHMARKING.md) for the full methodology and fairness checklist.

### Fairness notes

- Both servers run on the same machine over loopback with identical `redis-benchmark` flags; only the server under test changes.
- VeloxDB's event loop is single-threaded (store shards plus per-shard TTL scanners are internal partitions, not worker threads), so this is a single-core comparison, not a cluster comparison.
- VeloxDB always appends to the AOF. Use the "no fsync" pass for engine-level comparisons and the `everysec` pass for realistic persistence cost.
- If `redis-benchmark` itself saturates a core, raise `BENCH_THREADS` and rerun both servers with the same setting.
- VeloxDB does not implement `PING` or `CONFIG`; the script uses `SET` for its readiness probe and filters `redis-benchmark`'s harmless `CONFIG` warning.

## Project Structure

```text
VeloxDB/
├── CMakeLists.txt
├── justfile
├── .env.example
├── src/
│   ├── main.cpp              # Load config → create store → load RDB → replay/open AOF → start snapshots → serve
│   ├── commands/             # Registry + GET/SET/DEL/EXPIRE/TTL/INFO/CLUSTER handlers
│   ├── config/               # Environment-based configuration (PORT, SHARDS, AOF, RDB)
│   ├── metrics/              # Atomic runtime counters exposed by INFO
│   ├── persistence/          # AOF append/init, startup replay, and atomic JSON RDB snapshots
│   ├── protocol/             # Incremental RESP parser, RESP encoder, and command struct
│   ├── server/               # TCP event loop + epoll/kqueue poller
│   ├── store/                # hash-slot sharded maps, CRC16 slots, live migration/reshard, TTL scanners
│   └── utils/                # Logger, time, string helpers
├── web/                      # Landing page
├── tests/                    # Unit + end-to-end test suite (CTest)
├── bench/                    # Generated benchmark results (gitignored)
├── scripts/                  # run.sh, benchmark.sh, benchmark_summary.py, format_aof.py
├── data/                     # Runtime output (gitignored)
├── docs/                     # Notes and standards documentation
└── third_party/              # Vendored json.hpp (used for RDB snapshots)
```

## Roadmap

### Phase 1 — Core
- [x] TCP server + RESP protocol
- [x] GET, SET, DEL, EXPIRE, TTL
- [x] Lazy TTL expiry
- [x] AOF persistence + crash recovery
- [x] Pipelined parsing + buffered non-blocking writes
- [x] epoll/kqueue I/O abstraction

### Phase 2 — Performance
- [x] RESP encoder — centralized response formatting
- [x] Environment-based config (`PORT`, `SHARDS`, RDB settings)
- [x] Pipeline-aware buffered writer
- [x] Atomic metrics + INFO command
- [x] Benchmarking vs Redis

### Phase 3 — Reliability
- [x] Active TTL expiry — background scanner per shard
- [x] Queue-based AOF writer — dedicated thread, three sync modes
- [x] RDB snapshotting — atomic JSON dump, configurable interval
- [x] Sharding — Redis-style 16,384 hash slots (CRC16), live slot migration, reshard without restart
- [ ] Replication — primary-replica model
- [ ] Cluster mode

### Phase 4 — Features
- [ ] More commands — INCR, DECR, EXISTS, MGET, MSET
- [ ] LRU/LFU eviction
- [ ] Transactions (MULTI/EXEC)
- [ ] Pub/Sub

## License

Licensed under the Apache License 2.0. See [`LICENSE`](LICENSE).

---