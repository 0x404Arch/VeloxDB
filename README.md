# VeloxDB

A high-performance, Redis-compatible key-value store written from scratch in C++17.

Keys are partitioned across shards, each owned by a single thread (actor model), so the hot path stays lock-free. Clients speak RESP, so `redis-cli` and standard Redis clients work unchanged.

> Zero external dependencies — C++17 and POSIX only.

## Features

- Redis-compatible TCP server (RESP protocol)
- Commands: `GET`, `SET`, `DEL`, `EXPIRE`, `TTL`, `INFO`
- FNV-1a sharding across N shards
- Single-threaded actor per shard — no locks on shard data
- Thread-per-connection handling with pipelined, buffered writes
- AOF persistence with `always`, `everysec`, and `no` fsync modes
- RDB snapshots (JSON) for fast restarts
- Lazy and active TTL expiry
- Atomic metrics exposed through `INFO`
- Environment-based configuration with sensible defaults

## Architecture

```mermaid
flowchart TB
    CLIENT["redis-cli / Redis clients"]

    subgraph NET["Network"]
        ACCEPTOR["Acceptor thread<br/>accept() and spawn"]
        CONN["Connection thread — one per client<br/>recv → RESP parse → route<br/>collect replies → buffered send"]
    end

    CLIENT --> ACCEPTOR
    ACCEPTOR -->|"socket"| CONN

    subgraph STORE["Sharded store — one actor per shard"]
        Q["Per-shard task queue"]
        SHARD["Shard thread<br/>owns its hash map<br/>single-threaded, no locks"]
        Q --> SHARD
    end

    CONN -->|"fnv1a(key) % SHARDS"| Q
    SHARD -->|"reply"| CONN

    subgraph PERSIST["Persistence"]
        AOF["AOF writer thread<br/>always / everysec / no"]
        AOF_FILE[("appendonly.aof")]
        SNAP["Snapshot coordinator<br/>temp file → atomic rename"]
        RDB_FILE[("dump.json")]
        AOF --> AOF_FILE
        SNAP --> RDB_FILE
    end

    SHARD -->|"write commands"| AOF
    AOF -.->|"fsync ack (always)"| SHARD
    SHARD -->|"serialize own map"| SNAP

    BG["Background scheduler<br/>1s expiry tick<br/>RDB interval"]
    BG -->|"tick / snapshot task"| Q

    RDB_FILE -.->|"load at startup"| SHARD
    AOF_FILE -.->|"replay at startup"| SHARD

    classDef net fill:#dbeafe,stroke:#2563eb,color:#1e3a8a
    classDef shard fill:#dcfce7,stroke:#16a34a,color:#14532d
    classDef persist fill:#fef3c7,stroke:#d97706,color:#78350f
    classDef bg fill:#f3e8ff,stroke:#9333ea,color:#581c87

    class ACCEPTOR,CONN net
    class Q,SHARD shard
    class AOF,AOF_FILE,SNAP,RDB_FILE persist
    class BG bg
```

### RESP -  Redis serialization protocol
RESP is a formatting protocol - completely plain text based (no encryption at all). It is an agreed-upon way to structure data so both sides know where one value ends and the next begins.

Think of it like this — if I just sent:

```bash
SETfoobar
```
How would you know if the key is `f` and value is `oobar`? Or key is `foo` and value is `bar`? You wouldn't — there's no structure.

RESP solves this with type prefixes and lengths. Let's decode again:

```bash
*3\r\n$3\r\nSET\r\n$3\r\nfoo\r\n$3\r\nbar\r\n
```

- `*3` → "an array of 3 elements is coming"
- `$3` → "next string is 3 bytes long"
- `SET` → the actual value (3 bytes, as promised)
- `\r\n` → delimiter, marks end of each part
- `$3` → "next string is 3 bytes long"
- `foo` → the actual value
- `$3` → "next string is 3 bytes long"
- `bar` → the actual value

So `*` means array, `$` means a string with a known length.

**Request lifecycle**

1. The acceptor accepts a socket and starts a dedicated connection thread.
2. The connection thread parses every complete RESP command in its read buffer; partial data stays buffered.
3. Each command is routed by `fnv1a(key) % SHARDS` to the owning shard's queue.
4. The shard thread applies it to its private map (checking lazy expiry first) and returns the reply.
5. Write commands are forwarded to the AOF writer. In `always` mode, the reply waits for the fsync ack.
6. The connection thread batches replies and calls `send` once per batch.

**Background work**

- **Active expiry:** every second, each shard receives a tick task and deletes its expired keys.
- **RDB snapshot:** on an interval, each shard serializes its own map; the coordinator writes a temp file and atomically renames it to `dump.json`.
- **Startup:** load the RDB snapshot, then replay the AOF on top without re-appending.

## Getting Started

### Prerequisites

- C++17 compiler (Clang or GCC)
- CMake 3.16+
- Optional: `redis-cli` and `redis-benchmark`

### Build

```bash
cmake -S . -B build
cmake --build build -j
```

### Run

```bash
cp .env.example .env   # optional
set -a; source .env; set +a
./build/velox
```

Or use `./scripts/run.sh`, which loads `.env`, builds, and starts the server.

### Try it

```bash
redis-cli -p 6380 SET user:1 "john doe"
redis-cli -p 6380 GET user:1
redis-cli -p 6380 EXPIRE user:1 60
redis-cli -p 6380 TTL user:1
redis-cli -p 6380 INFO
```

## Configuration

All settings are optional environment variables.

| Variable | Default | Description |
|----------|---------|-------------|
| `PORT` | `6380` | TCP port (avoids clashing with a local Redis on 6379) |
| `SHARDS` | `4` | Number of shards; each runs on its own thread |
| `AOF_SYNC` | `everysec` | `always`, `everysec`, or `no` |
| `AOF_PATH` | `data/appendonly.aof` | Append-only file location |
| `RDB_PATH` | `data/dump.json` | Snapshot file location |
| `RDB_INTERVAL` | `60` | Seconds between snapshots (`0` disables) |

**AOF sync modes**

| Mode | Behavior | Durability | Speed |
|------|----------|------------|-------|
| `always` | `fsync` before replying | No acknowledged write is lost | Slowest |
| `everysec` | `fsync` once per second | Up to ~1 second of writes lost on crash | Balanced |
| `no` | Leave flushing to the OS | OS-dependent | Fastest |

## Benchmarks

> Numbers are placeholders — fill them in after running the commands below on your hardware.

| Workload | Redis (ops/sec) | VeloxDB (ops/sec) |
|----------|-----------------|-------------------|
| SET, no pipeline (`-P 1`) | TBD | TBD |
| GET, no pipeline (`-P 1`) | TBD | TBD |
| SET, pipelined (`-P 16`) | TBD | TBD |
| GET, pipelined (`-P 16`) | TBD | TBD |

```bash
# VeloxDB on :6380, Redis on :6379
redis-benchmark -p 6380 -t set,get -n 500000 -c 50 -P 1
redis-benchmark -p 6380 -t set,get -n 500000 -c 50 -P 16
redis-benchmark -p 6379 -t set,get -n 500000 -c 50 -P 1
redis-benchmark -p 6379 -t set,get -n 500000 -c 50 -P 16
```

## Project Structure

```text
VeloxDB/
├── CMakeLists.txt
├── src/
│   ├── main.cpp              # Load config → recover → start server
│   ├── config/               # Environment-based config
│   ├── server/               # Acceptor, connections, buffered writer
│   ├── protocol/             # RESP parser and encoder
│   ├── commands/             # Command registry and handlers
│   ├── store/                # FNV hash, shards, task queues
│   ├── expiry/               # Active expiry
│   ├── persistence/          # AOF and RDB
│   ├── metrics/              # Atomic counters
│   └── utils/                # Logger, time, string helpers
├── web/                      # Landing page
├── tests/                    # Unit and integration tests
├── scripts/                  # run.sh, benchmark.sh
├── data/                     # Runtime output (gitignored)
└── third_party/              # Vendored JSON header
```

## Roadmap

### Phase 1 — Core
- [ ] TCP server + RESP protocol
- [ ] GET, SET, DEL, EXPIRE, TTL
- [ ] Sharded actor model
- [ ] AOF persistence + crash recovery

### Phase 2 — Performance
- [ ] RESP encoder — centralized response formatting
- [ ] Environment-based config
- [ ] Pipeline-aware buffered writer
- [ ] Atomic metrics + INFO command
- [ ] Benchmarking vs Redis

### Phase 3 — Reliability
- [ ] Active TTL expiry — background scanner per shard
- [ ] Queue-based AOF writer — dedicated thread, three sync modes
- [ ] RDB snapshotting — atomic JSON dump, configurable interval
- [ ] Consistent hashing — reshard without restart
- [ ] Replication — primary-replica model
- [ ] Cluster mode

### Phase 4 — Features
- [ ] More commands — INCR, DECR, EXISTS, MGET, MSET
- [ ] LRU/LFU eviction
- [ ] Transactions (MULTI/EXEC)
- [ ] Pub/Sub

## License

Apache License 2.0. See [LICENSE](LICENSE) for details.

---