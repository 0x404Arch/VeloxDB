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
- Single-threaded, non-blocking event loop — one shared store, no cross-thread locking
- Platform I/O layer: `epoll` on Linux, `kqueue` on macOS
- Per-connection input/output buffers with pipelined command parsing and partial-write handling
- Lazy TTL expiry on key access
- Environment-based configuration for `PORT`, `SHARDS`, AOF, and RDB settings
- AOF persistence with `always`, `everysec`, and `no` fsync modes
- Human-readable, one-command-per-line AOF with automatic legacy RESP migration
- Crash recovery by replaying the AOF at startup

## Architecture

```mermaid
flowchart TB
    CLIENT["redis-cli / Redis clients"]

    subgraph LOOP["Single-threaded event loop"]
        POLLER["Poller<br/>epoll (Linux) / kqueue (macOS)"]
        ACCEPT["accept()<br/>register client socket"]
        READ["recv()<br/>append to connection.inbuf"]
        PARSE["Incremental RESP parser<br/>one or more commands per read"]
        DISPATCH["Command registry<br/>GET / SET / DEL / EXPIRE / TTL / INFO"]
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
    DISPATCH -->|"successful write commands"| AOF["AOF append<br/>synchronous write()"]
    AOF -->|"always: fsync before reply"| DISK[("appendonly.aof")]
    AOF -->|"everysec: fsync at most once per second"| DISK
    AOF -->|"no: leave flushing to the OS"| DISK

    subgraph STARTUP["Startup"]
        MAIN["main()"]
        NEW["new_store()"]
        REPLAY["aof_replay()<br/>replay existing commands"]
        INIT["aof_init()<br/>open/create + legacy migration"]
        SERVE["tcp_server()"]
        MAIN --> NEW --> REPLAY --> INIT --> SERVE
    end

    REPLAY -.->|"rebuilds state"| MAP
    INIT -.->|"opens"| DISK
    SERVE --> POLLER

    classDef io fill:#dbeafe,stroke:#2563eb,color:#1e3a8a
    classDef store fill:#dcfce7,stroke:#16a34a,color:#14532d
    classDef persist fill:#fef3c7,stroke:#d97706,color:#78350f
    classDef startup fill:#f3e8ff,stroke:#9333ea,color:#581c87

    class POLLER,ACCEPT,READ,PARSE,DISPATCH,WRITE io
    class MAP,EXP store
    class AOF,DISK persist
    class MAIN,NEW,REPLAY,INIT,SERVE startup
```

> **Design note:** the current implementation is a single-threaded event loop over one shared `unordered_map`. There is no sharding, per-shard actor thread, AOF writer thread, RDB snapshotter, or background scheduler yet. Those are roadmap items.

### Request lifecycle

```mermaid
sequenceDiagram
    participant C as Client
    participant P as Poller / event loop
    participant R as RESP parser
    participant H as Command registry
    participant S as Store
    participant A as AOF

    C->>P: TCP request bytes
    P->>P: append to connection.inbuf
    P->>R: parse buffered bytes
    R-->>P: command, or "need more bytes"
    P->>H: handle_command()
    H->>S: GET / SET / DEL / EXPIRE / TTL / INFO
    S-->>H: result
    alt successful write command
        H->>A: aof_append()
        A-->>H: fsync (always mode only)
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
| `INFO` | `INFO [section]` | Bulk string of metrics; sections: `server`, `clients`, `memory`, `stats`, `commandstats`, `keyspace` |

Notes:

- Command names are case-insensitive.
- `SET` has no options (`EX`, `PX`, `NX`, `XX`, etc. are not implemented).
- `DEL` and `GET` accept exactly one key.
- `EXPIRE` takes whole seconds; a negative value sets an expiry in the past, so the key is removed on its next access.
- `TTL` returns at least `1` for a key that still exists with sub-second time remaining.
- `INFO` with no argument (or `INFO all`) returns every section. Section names are case-insensitive; an unknown section returns an empty bulk string.

### Metrics and `INFO`

Runtime counters are stored in `src/metrics/metrics.hpp` as `std::atomic` values. They
are updated by the command dispatcher, store, and event loop, then rendered by
`INFO` as a Redis-style bulk string:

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

Counters are atomic so future worker threads or background tasks can update
them safely. `keyspace_hits`/`keyspace_misses` are recorded by `GET`;
`expired_keys` is incremented whenever lazy expiry removes a key.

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

The test suite is a zero-dependency C++17 harness (`tests/test_framework.hpp`)
registered with CTest. It covers RESP encoding/parsing, the store, every command
handler including `INFO`, metrics, config, AOF persistence/replay, the
epoll/kqueue poller, utilities, and an end-to-end server test that forks a real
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

All settings are read from the process environment at startup (normally
populated from `.env`). Missing or invalid values fall back to the defaults
below and log a warning.

| Variable | Default | Description |
|----------|---------|-------------|
| `PORT` | `6379` | TCP port to bind (`1`–`65535`) |
| `SHARDS` | `1` | Number of shards (`1`–`1024`); reserved until sharding lands |
| `AOF_SYNC` | `everysec` | `always`, `everysec`, or `no` |
| `AOF_PATH` | `data/appendonly.aof` | Append-only file location |
| `RDB_PATH` | `data/dump.json` | Snapshot file location; reserved until RDB snapshots land |
| `RDB_INTERVAL` | `60` | Seconds between snapshots; reserved until RDB snapshots land |

`SHARDS`, `RDB_PATH`, and `RDB_INTERVAL` are parsed and available in the
configuration struct, but sharding and RDB snapshotting are still roadmap
items. VeloxDB logs the loaded values at startup.

**AOF sync modes**

| Mode | Behavior | Durability | Speed |
|------|----------|------------|-------|
| `always` | `fsync` inline before the reply is queued | No acknowledged write is lost | Slowest |
| `everysec` | `fsync` inline at most once per second, on the next write | Up to ~1 second of writes lost on crash | Balanced |
| `no` | Leave flushing to the OS | OS-dependent | Fastest |

### AOF format

The append-only file stores one human-readable command per line:

```text
# VeloxDB AOF v2
SET user:1 alice
DEL temp
EXPIRE user:1 1000
```

Arguments containing spaces, quotes, backslashes, or control characters are
double-quoted and escaped (`\"`, `\\`, `\n`, `\r`, `\t`, `\xNN`). Legacy
RESP-encoded AOF files are converted automatically on startup. You can also
format one manually:

```bash
just format-aof data/appendonly.aof
```

### Recovery

On startup VeloxDB:

1. Creates an empty store (`new_store()`).
2. Replays `AOF_PATH` into it, suppressing re-appends while replaying.
3. Opens the AOF for appending, creating it with a header if needed.
4. Starts the TCP event loop.

## Benchmarks

> Numbers are placeholders — fill them in after running the commands below on your hardware.

|      Workload              | Redis (ops/sec) | VeloxDB (ops/sec) |
|----------------------------|-----------------|-------------------|
| SET, no pipeline (`-P 1`)  | TBD             | TBD               |
| GET, no pipeline (`-P 1`)  | TBD             | TBD               |
| SET, pipelined (`-P 16`)   | TBD             | TBD               |
| GET, pipelined (`-P 16`)   | TBD             | TBD               |

VeloxDB binds `:6379` by default, so run Redis on a different port for comparison (the provided script assumes VeloxDB on `:6379` and Redis on `:6380`):

```bash
# VeloxDB on :6379, Redis on :6380
redis-benchmark -p 6379 -t set,get -n 100000 -c 50 -P 1
redis-benchmark -p 6380 -t set,get -n 100000 -c 50 -P 1
redis-benchmark -p 6379 -t set,get -n 100000 -c 50 -P 16
redis-benchmark -p 6380 -t set,get -n 100000 -c 50 -P 16
```

Or run the wrapper:

```bash
./scripts/benchmark.sh
```

## Project Structure

```text
VeloxDB/
├── CMakeLists.txt
├── justfile
├── .env.example
├── src/
│   ├── main.cpp              # Load config → create store → replay AOF → open AOF → serve
│   ├── commands/             # Registry + GET/SET/DEL/EXPIRE/TTL/INFO handlers
│   ├── config/               # Environment-based configuration (PORT, SHARDS, AOF, RDB)
│   ├── metrics/              # Atomic runtime counters exposed by INFO
│   ├── persistence/          # AOF append/init and startup replay
│   ├── protocol/             # Incremental RESP parser, RESP encoder, and command struct
│   ├── server/               # TCP event loop + epoll/kqueue poller
│   ├── store/                # unordered_map store, item + expiry metadata
│   └── utils/                # Logger, time, string helpers
├── web/                      # Landing page
├── tests/                    # Unit + end-to-end test suite (CTest)
├── bench/                    # Empty — benchmarking lives in scripts/
├── scripts/                  # run.sh, benchmark.sh, format_aof.py
├── data/                     # Runtime output (gitignored)
├── docs/                     # Notes and standards documentation
└── third_party/              # Vendored json.hpp (not currently used)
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
- [ ] Benchmarking vs Redis

### Phase 3 — Reliability
- [ ] Active TTL expiry — background scanner per shard
- [ ] Queue-based AOF writer — dedicated thread, three sync modes
- [ ] RDB snapshotting — atomic JSON dump, configurable interval
- [ ] Sharding — consistent hashing, reshard without restart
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